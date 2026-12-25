#include "ferry_provider.h"
#include "../net.h"
#include "transit.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>

namespace {
struct Terminal {
  int id;
  const char *abbrev;
  const char *name;
};
// WSF terminal ids (from the Schedule API's /terminals operation).
const Terminal TERMINALS[] = {
  {1, "ANA", "Anacortes"},     {3, "BAI", "Bainbridge Island"}, {4, "BRE", "Bremerton"},
  {5, "CLI", "Clinton"},       {8, "EDM", "Edmonds"},           {9, "FAU", "Fauntleroy"},
  {10, "FRI", "Friday Harbor"}, {11, "COU", "Coupeville"},       {12, "KIN", "Kingston"},
  {13, "LOP", "Lopez Island"}, {14, "MUK", "Mukilteo"},         {15, "ORC", "Orcas Island"},
  {16, "PTD", "Point Defiance"}, {17, "POT", "Port Townsend"},  {18, "SHA", "Shaw Island"},
  {20, "SOU", "Southworth"},   {21, "TAH", "Tahlequah"},        {22, "VAS", "Vashon Island"},
  {7, "SEA", "Seattle"},
};
}  // namespace

const char *ferryTerminalAbbrev(int id) {
  for (const Terminal &t : TERMINALS)
    if (t.id == id) return t.abbrev;
  return nullptr;
}

long long parseMsDate(const char *s) {
  const char *p = s ? strstr(s, "Date(") : nullptr;
  if (!p) return 0;
  long long ms = atoll(p + 5);  // the offset suffix doesn't change the instant
  return ms / 1000;
}

static const ProviderField FIELDS[] = {
  {"routes", "Routes",
   "Departing and arriving terminal, e.g. <b>7-3</b> for Seattle to Bainbridge. Several: "
   "<b>7-3, 3-7</b>. Pick from the list below.", ""},
  {"key", "WSDOT API access code",
   "Free: <a href='https://wsdot.wa.gov/traffic/api/' style='color:#7af'>register your email</a> "
   "and it's emailed to you.", "", true},
};

const ProviderField *FerryProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

void FerryProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, configured_ ? "NONE LEFT TODAY" : "SEE SETTINGS PAGE", n);
}

String FerryProvider::settingsExtraHtml() const {
  // Common routes, each way. Picking one adds "from-to" to the routes field.
  static const struct { int a, b; } ROUTES[] = {
    {7, 3}, {7, 4}, {9, 22}, {9, 20}, {22, 20}, {8, 12}, {14, 5}, {17, 11}, {16, 21}, {1, 10}, {1, 15}, {1, 13},
  };
  String h = "<div class=hint style='margin-top:8px'>Add a route: <select id=wsfr style='margin:6px 0'>";
  for (const auto &r : ROUTES)
    for (int dir = 0; dir < 2; dir++) {
      int from = dir ? r.b : r.a, to = dir ? r.a : r.b;
      const char *fn = "", *tn = "";
      for (const Terminal &t : TERMINALS) {
        if (t.id == from) fn = t.name;
        if (t.id == to) tn = t.name;
      }
      h += "<option value=" + String(from) + "-" + String(to) + ">" + fn + " &rarr; " + tn + "</option>";
    }
  h += "</select> <button type=button class=inline onclick=\"const f=document.querySelector('[name=wsf_routes]');"
       "const s=f.value.split(',').map(x=>x.trim()).filter(x=>x);if(!s.includes(wsfr.value))s.push(wsfr.value);"
       "f.value=s.join(',')\">Add</button></div>";
  return h;
}

namespace {

struct Sailing {
  long long at;
  char vessel[16];
};

void formatClock(char *buf, size_t n, long long when) {
  time_t t = (time_t)when;
  struct tm lt;
  localtime_r(&t, &lt);
  int h12 = lt.tm_hour % 12 ? lt.tm_hour % 12 : 12;
  snprintf(buf, n, "%d:%02d%c", h12, lt.tm_min, lt.tm_hour < 12 ? 'A' : 'P');
}

// Next few sailings for one route.
bool fetchRoute(int from, int to, const String &key, Sailing *out, int cap, int &n) {
  n = 0;
  char url[200];
  snprintf(url, sizeof(url),
           "https://www.wsdot.wa.gov/ferries/api/schedule/rest/scheduletoday/%d/%d/true?apiaccesscode=%s", from, to,
           key.c_str());
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  http.addHeader("Accept", "application/json");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    feedError("Ferries: HTTP %d for %d-%d", code, from, to);
    http.end();
    return false;
  }
  JsonDocument filter;
  JsonObject t = filter["TerminalCombos"][0]["Times"].add<JsonObject>();
  t["DepartingTime"] = true;
  t["VesselName"] = true;
  JsonDocument doc(psram());
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    feedError("Ferries: bad response (%s)", err.c_str());
    return false;
  }
  for (JsonObject s : doc["TerminalCombos"][0]["Times"].as<JsonArray>()) {
    if (n == cap) break;
    out[n].at = parseMsDate(s["DepartingTime"] | "");
    copyClean(out[n].vessel, sizeof(out[n].vessel), s["VesselName"] | "");
    if (out[n].at) n++;
  }
  return true;
}

}  // namespace

bool FerryProvider::fetch(CardList &out) {
  String routes = providerSetting(FERRY_ID, "routes");
  String key = providerSetting(FERRY_ID, "key");
  routes.trim();
  key.trim();
  configured_ = routes.length() > 0 && key.length() > 0;
  if (!configured_) {
    out.clear();
    out.ok = true;
    return true;
  }
  long long now = (long long)time(nullptr);
  if (now < 1700000000) {
    feedError("Ferries: waiting for the clock to be set");
    return false;
  }
  if (WiFi.status() != WL_CONNECTED) return false;

  out.clear();
  bool anyOk = false;
  forEachItem(routes, [&](const String &r) {
    int dash = r.indexOf('-');
    if (dash < 0 || out.count >= MAX_CARDS) return;
    int from = r.substring(0, dash).toInt(), to = r.substring(dash + 1).toInt();
    Sailing s[4];
    int n = 0;
    if (!fetchRoute(from, to, key, s, 4, n)) return;
    anyOk = true;
    if (!n) return;

    Card &c = out.items[out.count++];
    c = Card();
    c.accentR = 60;
    c.accentG = 200;
    c.accentB = 120;  // WSF green, brightened for LEDs
    c.hasAccent = true;
    const char *fa = ferryTerminalAbbrev(from), *ta = ferryTerminalAbbrev(to);
    snprintf(c.title, sizeof(c.title), "%s>%s", fa ? fa : "?", ta ? ta : "?");
    long mins = (long)((s[0].at - now) / 60);
    if (mins <= 0) strlcpy(c.subtitle, "NOW", sizeof(c.subtitle));
    else if (mins < 100) snprintf(c.subtitle, sizeof(c.subtitle), "%ld MIN", mins);
    else formatClock(c.subtitle, sizeof(c.subtitle), s[0].at);
    copyClean(c.infoLeft, sizeof(c.infoLeft), s[0].vessel);
    for (char *p = c.infoLeft; *p; p++) *p = toupper((unsigned char)*p);
    if (n > 1) formatClock(c.infoRight, sizeof(c.infoRight), s[1].at);
    if (n > 2) {
      char t2[8], t3[8] = "";
      formatClock(t2, sizeof(t2), s[2].at);
      if (n > 3) formatClock(t3, sizeof(t3), s[3].at);
      snprintf(c.footer, sizeof(c.footer), "THEN %s %s", t2, t3);
    }
  });
  if (!anyOk) return false;
  out.total = out.count;
  out.ok = true;
  return true;
}

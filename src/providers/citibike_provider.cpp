#include "citibike_provider.h"
#include "json_stream.h"
#include "transit.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

static const char STATUS_URL[] = "https://gbfs.lyft.com/gbfs/1.1/bkn/en/station_status.json";
static const char INFO_URL[] = "https://gbfs.lyft.com/gbfs/1.1/bkn/en/station_information.json";

static const ProviderField FIELDS[] = {
  {"stations", "Stations", "Citi Bike station IDs, comma-separated, up to 5. Use the finder below.", ""},
};

const ProviderField *CitiBikeProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

void CitiBikeProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, configured_ ? "CHECK STATION IDS" : "SEE SETTINGS PAGE", n);
}

String CitiBikeProvider::settingsExtraHtml() const {
  // The finder runs in the phone's browser: it downloads the station list from
  // Citi Bike directly, so the board doesn't have to.
  return String(F("<div class=hint style='margin-top:8px'>Find a station: "
                  "<input id=cbq placeholder='Street, e.g. W 52 St' style='margin:6px 0'>"
                  "<button type=button class=inline onclick=cbFind(cbq.value)>Search</button> "
                  "<button type=button class=inline onclick=\"cbFind('')\">Near my location</button>"
                  "<div id=cbres></div></div>"
                  "<script>async function cbFind(q){cbres.textContent='Loading stations...';try{"
                  "const j=await(await fetch('")) +
         INFO_URL +
         F("')).json();const lat=+document.querySelector('[name=lat]').value,lon=+document.querySelector('[name=lon]').value;"
           "let s=j.data.stations.map(x=>({id:x.station_id,n:x.name,d:Math.hypot(x.lat-lat,(x.lon-lon)*0.76)*111}));"
           "if(q){q=q.toLowerCase();s=s.filter(x=>x.n.toLowerCase().includes(q));}s.sort((a,b)=>a.d-b.d);"
           "cbres.innerHTML=s.slice(0,8).map(x=>`<div style='margin:4px 0'>${x.n} <span style=color:#777>${x.d.toFixed(1)} km</span> "
           "<a href=# style=color:#7af onclick=\"cbAdd('${x.id}');return false\">add</a></div>`).join('')||'No match';"
           "}catch(e){cbres.textContent='Could not load the station list.';}}"
           "function cbAdd(id){const f=document.querySelector('[name=citibike_stations]');"
           "const s=f.value.split(',').map(x=>x.trim()).filter(x=>x);if(!s.includes(id))s.push(id);f.value=s.join(',');}"
           "</script>");
}

namespace {

constexpr int MAX_STATIONS = 5;
struct Station {
  char id[40];
  char name[32];
  int bikes, ebikes, docks;
  bool renting, found;
};
Station stations[MAX_STATIONS];
int nstations = 0;
String namesFor;  // the station list the cached names belong to

bool openFeed(HTTPClient &http, WiFiClientSecure &client, const char *url) {
  client.setInsecure();
  http.useHTTP10(true);
  http.setTimeout(15000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    feedError("Citi Bike: HTTP %d", code);
    http.end();
    return false;
  }
  return true;
}

Station *findStation(const char *id) {
  for (int i = 0; i < nstations; i++)
    if (!strcmp(stations[i].id, id)) return &stations[i];
  return nullptr;
}

// Station names come from a separate (large) feed: read once per station list.
void loadNames() {
  WiFiClientSecure client;
  HTTPClient http;
  if (!openFeed(http, client, INFO_URL)) return;
  BufferedStream s(*http.getStreamPtr());
  JsonDocument filter, doc;
  filter["station_id"] = true;
  filter["name"] = true;
  int found = 0;
  if (seekArray(s, "stations")) {
    while (found < nstations && nextElement(s, doc, filter)) {
      Station *st = findStation(doc["station_id"] | "");
      if (st && !st->name[0]) {
        copyClean(st->name, sizeof(st->name), doc["name"] | "");
        found++;
      }
    }
  }
  http.end();
}

}  // namespace

bool CitiBikeProvider::fetch(CardList &out) {
  String list = providerSetting(CITIBIKE_ID, "stations");
  list.trim();
  configured_ = list.length() > 0;
  if (!configured_) {
    out.clear();
    out.ok = true;
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) return false;

  if (list != namesFor) {
    nstations = 0;
    forEachItem(list, [&](const String &id) {
      if (nstations < MAX_STATIONS) {
        Station &st = stations[nstations++];
        memset(&st, 0, sizeof(st));
        strlcpy(st.id, id.c_str(), sizeof(st.id));
      }
    });
    loadNames();
    namesFor = list;
  }
  for (int i = 0; i < nstations; i++) stations[i].found = false;

  WiFiClientSecure client;
  HTTPClient http;
  if (!openFeed(http, client, STATUS_URL)) return false;
  BufferedStream s(*http.getStreamPtr());
  JsonDocument filter, doc;
  for (const char *k : {"station_id", "num_bikes_available", "num_ebikes_available", "num_docks_available", "is_renting"})
    filter[k] = true;
  int found = 0;
  bool sawArray = seekArray(s, "stations");
  while (sawArray && found < nstations && nextElement(s, doc, filter)) {
    Station *st = findStation(doc["station_id"] | "");
    if (!st) continue;
    st->ebikes = doc["num_ebikes_available"] | 0;
    st->bikes = doc["num_bikes_available"] | 0;
    st->docks = doc["num_docks_available"] | 0;
    st->renting = (doc["is_renting"] | 1) != 0;
    st->found = true;
    found++;
  }
  http.end();
  if (!sawArray) {
    feedError("Citi Bike: unexpected response");
    return false;
  }

  out.clear();
  for (int i = 0; i < nstations && out.count < MAX_CARDS; i++) {
    const Station &st = stations[i];
    if (!st.found) continue;
    Card &c = out.items[out.count++];
    c = Card();
    c.accentR = 0;
    c.accentG = 150;
    c.accentB = 255;
    c.hasAccent = true;
    char name[16];
    fitWords(name, sizeof(name), st.name[0] ? st.name : st.id, 10);
    copyClean(c.title, sizeof(c.title), name);
    for (char *p = c.title; *p; p++) *p = toupper((unsigned char)*p);
    snprintf(c.subtitle, sizeof(c.subtitle), "%d BIKE%s", st.bikes, st.bikes == 1 ? "" : "S");
    snprintf(c.infoLeft, sizeof(c.infoLeft), "%d EBIKE%s", st.ebikes, st.ebikes == 1 ? "" : "S");
    snprintf(c.infoRight, sizeof(c.infoRight), "%d DOCKS", st.docks);
    strlcpy(c.footer, st.renting ? "CITI BIKE" : "NOT RENTING", sizeof(c.footer));
  }
  out.total = out.count;
  out.ok = true;
  if (found < nstations) feedError("Citi Bike: %d of %d stations not in the feed", nstations - found, nstations);
  return true;
}

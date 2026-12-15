#include "web.h"
#include "settings.h"
#include "display.h"
#include "registry.h"
#include "providers/nyc_subway_provider.h"
#include "config.h"
#include "feed.h"
#include <esp_system.h>
#include <time.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <LittleFS.h>
#include <WiFiManager.h>
#include <ArduinoJson.h>

volatile bool settingsChanged = false;
extern uint32_t loopStackFree;  // main.cpp

static FeedSnapshot snap;  // a copy of what's on screen, for the pages below

static WebServer server(80);

// Firmware + filesystem (logos) upload page. Replaces the core's HTTPUpdateServer,
// whose filesystem upload sizes itself from SPIFFS and fails on LittleFS
// ("Bad Size Given").
static const char UPDATE_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Overhead update</title>
<style>body{font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:480px;margin:0 auto;padding:16px}
label{display:block;margin:18px 0 6px;color:#aaa}button{margin-top:10px;padding:10px 14px;border:0;border-radius:8px;background:#2a7fff;color:#fff}
.hint{color:#777;font-size:.85em}</style></head><body>
<h1>Update</h1>
<form method=post enctype=multipart/form-data>
<label>Firmware <span class=hint>(.pio/build/esp32s3/firmware.bin)</span></label>
<input type=file accept=.bin name=firmware><br><button>Update firmware</button></form>
<form method=post enctype=multipart/form-data>
<label>Logos / filesystem <span class=hint>(.pio/build/esp32s3/littlefs.bin)</span></label>
<input type=file accept=.bin name=filesystem><br><button>Update filesystem</button></form>
<p class=hint>The board reboots when done. <a href="/" style="color:#7af">Back</a></p>
</body></html>)HTML";

static void handleUpdateDone() {
  bool ok = !Update.hasError();
  // On success, come back to the settings page once the board is up again.
  // (An error status also makes `curl --fail` uploads from PlatformIO fail.)
  server.send(ok ? 200 : 500, "text/html",
              String(ok ? "<meta http-equiv=refresh content=\"15;url=/\">" : "") +
                  "<body style='font-family:sans-serif;background:#111;color:#eee'>" +
                  (ok ? "Update done. Rebooting... this page goes back to settings in a few seconds."
                      : String("Update error: ") + Update.errorString()) +
                  "</body>");
  if (ok) {
    delay(500);
    ESP.restart();
  }
}

static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    // The browser form names the field; uploads from PlatformIO are told apart by
    // file name (littlefs.bin vs firmware.bin), so an image can't land in the wrong place.
    bool fs = up.name == "filesystem" || up.filename.indexOf("littlefs") >= 0;
    Serial.printf("[update] %s: %s\n", fs ? "filesystem" : "firmware", up.filename.c_str());
    if (fs) LittleFS.end();
    // UPDATE_SIZE_UNKNOWN = use the whole target partition.
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, fs ? U_SPIFFS : U_FLASH)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (!Update.end(true)) Update.printError(Serial);
    else Serial.printf("[update] wrote %u bytes\n", up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
  }
}

static const char PAGE_HEAD[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Overhead</title>
<style>
body{font-family:system-ui,sans-serif;background:#111;color:#eee;max-width:480px;margin:0 auto;padding:16px}
h1{font-size:1.4em;margin:.2em 0 .8em}
label{display:block;margin:14px 0 4px;color:#aaa;font-size:.9em}
input,select{width:100%;box-sizing:border-box;padding:10px;font-size:1em;background:#222;color:#eee;border:1px solid #444;border-radius:8px}
input[type=range]{padding:0}
.row{display:flex;gap:10px}.row>div{flex:1}
button{margin-top:20px;width:100%;padding:12px;font-size:1em;border:0;border-radius:8px;background:#2a7fff;color:#fff}
.inline{margin:0;width:auto;padding:10px 14px}
.sec{background:#333}.danger{background:#7a2020}
.hint{color:#777;font-size:.8em;margin-top:4px}
.ok{background:#1d4d2b;padding:10px;border-radius:8px}
table{width:100%;border-collapse:collapse;font-size:.85em;margin-top:8px}td{padding:4px;border-bottom:1px solid #222}
</style>
<script>
// Address -> coordinates via OpenStreetMap, run in the phone's browser (not on the board).
async function findPlace(){
  const q=document.getElementById('q').value.trim(), r=document.getElementById('res');
  if(!q)return;
  r.textContent='Searching...';
  try{
    const res=await fetch('https://nominatim.openstreetmap.org/search?format=json&limit=1&q='+encodeURIComponent(q));
    const j=await res.json();
    if(!j.length){r.textContent='Not found. Try a fuller address.';return;}
    document.querySelector('[name=lat]').value=(+j[0].lat).toFixed(5);
    document.querySelector('[name=lon]').value=(+j[0].lon).toFixed(5);
    r.textContent='Found: '+j[0].display_name+'. Press Save.';
  }catch(e){r.textContent='Search failed. Enter coordinates manually.';}
}
</script>
</head><body><h1>&#9992; Overhead</h1>
)HTML";

static String esc(const String &s) {
  String o;
  for (char c : s) {
    if (c == '"') o += "&quot;";
    else if (c == '<') o += "&lt;";
    else if (c == '&') o += "&amp;";
    else o += c;
  }
  return o;
}

static String opt(const String &value, const String &current, const char *label) {
  return "<option value=\"" + esc(value) + "\"" + (value == current ? " selected" : "") +
         ">" + label + "</option>";
}

// True if `id` is one of the comma-separated items in `list`.
static bool inList(const String &list, const char *id) {
  int start = 0;
  while (start <= (int)list.length()) {
    int end = list.indexOf(',', start);
    if (end < 0) end = list.length();
    String item = list.substring(start, end);
    item.trim();
    if (item == id) return true;
    start = end + 1;
  }
  return false;
}

static bool createProviderExists(const String &id) {
  Provider *p = createProvider(id.c_str());
  delete p;
  return p != nullptr;
}

static const char *resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restart";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout (power dipped)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    default: return "other";
  }
}

static String ago(uint32_t at) {
  if (!at) return "never";
  uint32_t s = (millis() - at) / 1000;
  if (s < 90) return String(s) + " s ago";
  if (s < 5400) return String(s / 60) + " min ago";
  return String(s / 3600) + " h ago";
}

static String diagnosticsHtml() {
  uint32_t up = millis() / 1000;
  String h = "<details style=\"margin-top:16px\"><summary class=hint>Diagnostics</summary><table>";
  auto row = [&](const String &k, const String &v) { h += "<tr><td>" + k + "</td><td>" + v + "</td></tr>"; };
  row("Firmware", String(FW_VERSION) + " (" __DATE__ ")");
  row("Up for", String(up / 86400) + "d " + String(up / 3600 % 24) + "h " + String(up / 60 % 60) + "m");
  row("Last restart", resetReasonText());
  row("Free memory", String(ESP.getFreeHeap() / 1024) + " KB (lowest " + String(ESP.getMinFreeHeap() / 1024) + " KB)");
  row("Wi-Fi signal", String(WiFi.RSSI()) + " dBm");
  row("Stack left", "fetch " + String(snap.stackFree) + " B, loop " + String(loopStackFree) + " B");
  for (const FeedSlotStats &s : snap.stats) {
    if (!s.provider[0]) continue;
    String id = esc(s.provider);
    row(id, String(s.fetches) + " fetches, " + String(s.failures) + " failed");
    row(id + " last", String(s.lastOk ? "ok" : "failed") + ", " + ago(s.lastFetchAt) + ", " +
                          String(s.lastDurationMs) + " ms");
    if (s.lastErrorAt) row(id + " error", esc(s.lastError) + " (" + ago(s.lastErrorAt) + ")");
  }
  h += "</table><div class=hint>Also as JSON at <a href=/status.json style=color:#7af>/status.json</a>.</div></details>";
  return h;
}

static void handleRoot() {
  String h = FPSTR(PAGE_HEAD);
  if (server.hasArg("saved")) h += "<div class=ok>Saved.</div>";

  // What's on screen right now
  feedRead(snap);
  h += "<label>On screen now (" + String(snap.cards.total) + " matched)</label><table>";
  if (snap.cards.count == 0) h += "<tr><td>Nothing</td></tr>";
  for (int i = 0; i < snap.cards.count; i++) {
    const Card &c = snap.cards.items[i];
    h += "<tr><td>" + esc(c.title) + "</td><td>" + esc(c.subtitle) + "</td><td>" +
         esc(c.infoLeft) + "</td><td>" + esc(c.footer) + "</td><td>" + esc(c.infoRight) +
         "</td></tr>";
  }
  h += "</table>";

  h += "<form method=post action=/save>";

  // Which provider is active
  int n;
  const ProviderBinding *b = providerBindings(n);
  h += "<label>Show</label><select name=provider id=prov onchange=showProv()>";
  for (int i = 0; i < n; i++) h += opt(b[i].id, settings.provider, b[i].label);
  h += "</select>";
  // The playlist: more sources whose cards take turns with the first one's.
  h += "<label>Also show (up to 3)</label><input type=hidden name=alsoForm value=1>";
  for (int i = 0; i < n; i++) {
    bool on = inList(settings.provider2, b[i].id);
    h += String("<label style=\"display:flex;gap:8px;align-items:center;margin:6px 0;color:#eee\">"
                "<input type=checkbox class=also style=\"width:auto\" onchange=showProv() name=\"also_") +
         b[i].id + "\" data-id=\"" + b[i].id + "\"" + (on ? " checked" : "") + "> " + b[i].label + "</label>";
  }
  h += "<div class=hint>Their cards take turns with the first one's.</div>";

  // Each provider's own settings; only the selected provider's section is visible.
  for (int i = 0; i < n; i++) {
    Provider *p = b[i].create();
    int nf = 0;
    const ProviderField *f = p->fields(nf);
    String extra = p->settingsExtraHtml();
    delete p;
    if (!nf && !extra.length()) continue;
    h += String("<div class=pf id=\"pf_") + b[i].id + "\">";
    for (int k = 0; k < nf; k++) {
      String name = String(b[i].id) + "_" + f[k].key;
      if (f[k].secret) {
        // Never send a saved secret back to the browser; blank = keep the saved one.
        bool saved = providerSetting(b[i].id, f[k].key, "").length() > 0;
        String ph = "Not set";
        if (saved) ph = "Saved. Leave blank to keep it";
        else if (f[k].def[0]) ph = String("Not set (using ") + f[k].def + ")";
        h += String("<label>") + f[k].label + "</label><input type=password autocomplete=off name=\"" +
             name + "\" placeholder=\"" + ph + "\">";
      } else {
        h += String("<label>") + f[k].label + "</label><input name=\"" + name + "\" value=\"" +
             esc(providerSetting(b[i].id, f[k].key, f[k].def)) + "\">";
      }
      if (f[k].hint && f[k].hint[0]) h += String("<div class=hint>") + f[k].hint + "</div>";
    }
    h += extra + "</div>";
  }

  // Location
  h += "<label>Location</label><div class=row><div><input id=q placeholder=\"Address or place\" "
       "onkeydown=\"if(event.key==='Enter'){event.preventDefault();findPlace();}\"></div>"
       "<div style=\"flex:0\"><button type=button class=inline onclick=findPlace()>Find</button></div></div>"
       "<div id=res class=hint></div>";
  h += "<div class=row><div><label>Latitude</label><input name=lat inputmode=decimal value=\"" +
       String(settings.lat, 5) + "\"></div>";
  h += "<div><label>Longitude</label><input name=lon inputmode=decimal value=\"" +
       String(settings.lon, 5) + "\"></div></div>";

  h += "<div class=pf id=pf_flights>";
  h += String("<div class=row><div><label>Radius (") + distUnit() +
       ")</label><input name=radius type=number min=1 max=250 value=\"" +
       String((long)lround(kmToUser(settings.radiusKm))) + "\"></div>";
  h += "<div><label>Max altitude (ft)</label><input name=maxalt type=number min=0 step=1000 value=\"" +
       String(settings.maxAltFt) + "\"></div></div>";
  h += "<div class=hint>Max altitude 0 = show everything. ~15000 hides high cruising jets.</div>";
  h += "<label>Which flights</label><select name=filter>";
  h += opt(String(FILTER_ALL), String(settings.flightFilter), "All, including private planes");
  h += opt(String(FILTER_AIRLINES), String(settings.flightFilter), "Airlines only (hide private planes)");
  h += opt(String(FILTER_WITH_ROUTE), String(settings.flightFilter), "Airlines with a known route only");
  h += "</select>";
  h += "<label>Flight data source</label><select name=api>";
  h += opt("https://opendata.adsb.fi/api/v2", settings.apiBase, "adsb.fi");
  h += opt("https://api.adsb.lol/v2", settings.apiBase, "adsb.lol");
  h += "</select></div>";


  h += "<div class=row><div><label>Units</label><select name=units>";
  h += opt(String(UNITS_IMPERIAL), String(settings.units), "ft / mph / mi");
  h += opt(String(UNITS_AVIATION), String(settings.units), "ft / kt / nm");
  h += opt(String(UNITS_METRIC), String(settings.units), "m / km/h / km");
  h += "</select></div><div><label>Seconds per item</label><input name=rotate type=number min=2 max=60 value=\"" +
       String(settings.rotateSec) + "\"></div></div>";

  h += "<button type=submit>Save</button></form>";
  h += "<script>function showProv(){const on=new Set([prov.value]);document.querySelectorAll('.also').forEach(c=>{"
       "if(c.checked)on.add(c.dataset.id)});document.querySelectorAll('.pf').forEach(d=>"
       "d.style.display=on.has(d.id.slice(3))?'':'none')}showProv()</script>";

  h += "<form method=post action=/wifi-reset onsubmit=\"return confirm('Forget Wi-Fi and reboot into setup mode?')\">"
       "<button class=danger>Change Wi-Fi network</button></form>";
  h += "<form method=get action=/display><button class=sec>Display: brightness &amp; colors</button></form>";
  h += "<form method=get action=/update><button class=sec>Firmware update</button></form>";
  h += "<form method=get action=/backup><button class=sec>Back up or restore settings</button></form>";
  h += diagnosticsHtml();
  h += "<div class=hint>IP " + WiFi.localIP().toString() + " &middot; also http://" HOSTNAME ".local</div>";
  // Attribution required by the data providers' terms.
  h += "<div class=hint style=\"margin-top:10px\">Aircraft data: <a href=\"https://adsb.fi\" style=\"color:#7af\">adsb.fi</a> "
       "or <a href=\"https://adsb.lol\" style=\"color:#7af\">adsb.lol</a> (ODbL). Routes: "
       "<a href=\"https://www.adsbdb.com\" style=\"color:#7af\">adsbdb</a>. Transit: "
       "<a href=\"https://onebusaway.org\" style=\"color:#7af\">OneBusAway</a> (Puget Sound), "
       "<a href=\"https://www.mta.info/developers\" style=\"color:#7af\">MTA</a>, Citi Bike, WSDOT. Weather: "
       "<a href=\"https://open-meteo.com\" style=\"color:#7af\">Open-Meteo</a> (CC BY 4.0). Orbits: CelesTrak.</div>";
  h += "</body></html>";

  server.send(200, "text/html", h);
}

static void handleSave() {
  // Radius was shown in the current units, so convert it before units can change.
  if (server.hasArg("radius"))
    settings.radiusKm = constrain((long)lround(userToKm(server.arg("radius").toDouble())), 1L, 400L);
  if (server.hasArg("lat")) settings.lat = constrain(server.arg("lat").toDouble(), -90.0, 90.0);
  if (server.hasArg("lon")) settings.lon = constrain(server.arg("lon").toDouble(), -180.0, 180.0);
  if (server.hasArg("maxalt")) settings.maxAltFt = constrain(server.arg("maxalt").toInt(), 0, 60000);
  if (server.hasArg("units")) settings.units = constrain(server.arg("units").toInt(), 0, 2);
  if (server.hasArg("filter")) settings.flightFilter = constrain(server.arg("filter").toInt(), 0, 2);
  if (server.hasArg("rotate")) settings.rotateSec = constrain(server.arg("rotate").toInt(), 2, 60);
  if (server.hasArg("api")) {
    String api = server.arg("api");
    if (api.startsWith("https://")) settings.apiBase = api;
  }
  // Each provider's own fields, named "<providerId>_<key>".
  int nb;
  const ProviderBinding *bind = providerBindings(nb);
  for (int i = 0; i < nb; i++) {
    Provider *p = bind[i].create();
    int nf = 0;
    const ProviderField *f = p->fields(nf);
    for (int k = 0; k < nf; k++) {
      String name = String(bind[i].id) + "_" + f[k].key;
      if (server.hasArg(name)) {
        String v = server.arg(name);
        v.trim();
        if (f[k].secret && !v.length()) continue;  // blank secret = keep the saved one
        setProviderSetting(bind[i].id, f[k].key, v);
      }
    }
    delete p;
  }
  if (server.hasArg("alsoForm")) {  // unchecked boxes aren't sent, so rebuild the list
    String also;
    for (int i = 0, picked = 0; i < nb && picked < 3; i++) {
      if (!server.hasArg(String("also_") + bind[i].id)) continue;
      if (also.length()) also += ",";
      also += bind[i].id;
      picked++;
    }
    settings.provider2 = also;
  }
  if (server.hasArg("provider")) {
    String id = server.arg("provider");
    Provider *probe = createProvider(id.c_str());  // only accept known ids
    if (probe) { settings.provider = id; delete probe; }
  }
  settingsSave();
  displaySetBrightness(settings.brightness);
  settingsChanged = true;

  server.sendHeader("Location", "/?saved=1");
  server.send(303);
}

static void handleWifiReset() {
  server.send(200, "text/html",
              "<body style='font-family:sans-serif;background:#111;color:#eee'>"
              "Rebooting. Join the <b>" SETUP_AP_NAME "</b> Wi-Fi to set it up again.</body>");
  delay(500);
  WiFiManager wm;
  wm.resetSettings();
  ESP.restart();
}

static void handleStatus() {
  feedRead(snap);
  JsonDocument doc;
  doc["provider"] = settings.provider;
  doc["provider2"] = settings.provider2;
  doc["ok"] = snap.cards.ok;
  doc["total"] = snap.cards.total;
  JsonObject d = doc["diag"].to<JsonObject>();
  d["version"] = FW_VERSION;
  d["built"] = __DATE__ " " __TIME__;
  d["uptimeS"] = millis() / 1000;
  d["resetReason"] = resetReasonText();
  d["heapFree"] = ESP.getFreeHeap();
  d["heapMin"] = ESP.getMinFreeHeap();
  d["psramFree"] = ESP.getFreePsram();
  d["rssi"] = WiFi.RSSI();
  d["fetchStackFree"] = snap.stackFree;
  d["loopStackFree"] = loopStackFree;
  JsonArray sl = d["providers"].to<JsonArray>();
  for (const FeedSlotStats &s : snap.stats) {
    if (!s.provider[0]) continue;
    JsonObject o = sl.add<JsonObject>();
    o["id"] = s.provider;
    o["fetches"] = s.fetches;
    o["failures"] = s.failures;
    o["lastOk"] = s.lastOk;
    o["lastFetchAgoS"] = s.lastFetchAt ? (long)((millis() - s.lastFetchAt) / 1000) : -1L;
    o["lastDurationMs"] = s.lastDurationMs;
    o["lastError"] = s.lastError;
    o["lastErrorAgoS"] = s.lastErrorAt ? (long)((millis() - s.lastErrorAt) / 1000) : -1L;  // -1 = never
  }
  JsonArray arr = doc["cards"].to<JsonArray>();
  for (int i = 0; i < snap.cards.count; i++) {
    const Card &c = snap.cards.items[i];
    JsonObject o = arr.add<JsonObject>();
    o["logo"] = c.logo;
    o["title"] = c.title;
    o["subtitle"] = c.subtitle;
    o["infoLeft"] = c.infoLeft;
    o["infoRight"] = c.infoRight;
    o["footer"] = c.footer;
    o["trend"] = c.trend;
    if (c.badge[0]) o["badge"] = c.badge;
    if (c.alert[0]) o["alert"] = c.alert;
  }
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

// ---------------------------------------------------------------------------
// Display page: brightness (live), contrast, colors
// ---------------------------------------------------------------------------

static String hexColor(uint32_t c) {
  char buf[8];
  snprintf(buf, sizeof(buf), "#%06lX", (unsigned long)(c & 0xFFFFFF));
  return buf;
}

static uint32_t parseColor(const String &s, uint32_t fallback) {
  if (s.length() != 7 || s[0] != '#') return fallback;
  return strtoul(s.c_str() + 1, nullptr, 16) & 0xFFFFFF;
}

static String colorRow(const char *name, const char *label, uint32_t value) {
  return String("<div class=crow><label>") + label + "</label><input type=color name=" + name +
         " value=\"" + hexColor(value) + "\"></div>";
}

struct TimeZone {
  const char *label;
  const char *tz;  // POSIX TZ string
};
static const TimeZone TIME_ZONES[] = {
  {"US Pacific", "PST8PDT,M3.2.0,M11.1.0"},
  {"US Mountain", "MST7MDT,M3.2.0,M11.1.0"},
  {"US Arizona", "MST7"},
  {"US Central", "CST6CDT,M3.2.0,M11.1.0"},
  {"US Eastern", "EST5EDT,M3.2.0,M11.1.0"},
  {"UK", "GMT0BST,M3.5.0/1,M10.5.0"},
  {"Central Europe", "CET-1CEST,M3.5.0,M10.5.0/3"},
  {"India", "IST-5:30"},
  {"Korea / Japan", "KST-9"},
  {"UTC", "UTC0"},
};

static String hourLabel(int h) {
  int h12 = h % 12 == 0 ? 12 : h % 12;
  return String(h12) + (h < 12 ? " am" : " pm");
}

static void handleDisplayPage() {
  String h = FPSTR(PAGE_HEAD);
  h += "<style>.crow{display:flex;align-items:center;justify-content:space-between}"
       ".crow label{margin:10px 0}.crow input{width:70px;height:40px;padding:2px}</style>";
  if (server.hasArg("saved")) h += "<div class=ok>Saved.</div>";
  h += "<form method=post action=/display/save>";

  if (MAX_PANELS > 1) {
    h += "<label>Panels side by side</label><select name=panels>";
    for (int n = 1; n <= MAX_PANELS; n++)
      h += opt(String(n), String(settings.panelCount), n == 1 ? "1 panel (64x32)" : (String(n) + " panels, one flight each").c_str());
    h += "</select><div class=hint>Chain extra panels from the OUTPUT header of the previous one. "
         "Changing this restarts the display. Each panel needs power: a 4A supply covers about 2 panels.</div>";
  }

  h += "<label>Brightness <span id=bv>" + String(settings.brightness) + "</span></label>"
       "<input name=bright type=range min=1 max=255 value=\"" + String(settings.brightness) + "\" "
       "oninput=\"bv.textContent=this.value;clearTimeout(window.bt);"
       "window.bt=setTimeout(()=>fetch('/brightness?v='+this.value),80)\">";
  h += "<div class=hint>Changes the panel live while you drag. Save to keep it.</div>";

  h += "<label>Contrast <span id=cv>" + String(settings.contrast) + "</span></label>"
       "<input name=contrast type=range min=0 max=100 value=\"" + String(settings.contrast) + "\" "
       "oninput=\"cv.textContent=this.value\">";
  h += "<div class=hint>Dims the small lines (type, distance, altitude) so the callsign and route stand out.</div>";

  h += "<label style=\"display:flex;gap:8px;align-items:center\"><input type=checkbox name=airlinecol style=\"width:auto\"" +
       String(settings.airlineColors ? " checked" : "") + "> Color callsigns by airline</label>";

  h += colorRow("cTitle", "Callsign (no airline color)", settings.colTitle);
  h += colorRow("cRoute", "Route", settings.colRoute);
  h += colorRow("cInfo", "Aircraft type", settings.colInfo);
  h += colorRow("cDist", "Distance", settings.colDist);
  h += colorRow("cFooter", "Altitude &amp; speed", settings.colFooter);

  h += "<label style=\"display:flex;gap:8px;align-items:center\"><input type=checkbox name=tmap style=\"width:auto\"" +
       String(settings.transitMap ? " checked" : "") + "> Route map on train and bus cards</label>";
  h += "<label>Turn the route map (degrees clockwise)</label>"
       "<input name=maprot type=number min=0 max=359 value=\"" + String(settings.mapRotate) + "\">";
  h += "<div class=hint>0 = north up. Turn it to match the way your window faces.</div>";

  // Interrupts
  h += "<label style=\"margin-top:22px\">Let these take over the screen for a few seconds</label>";
  const struct { uint8_t bit; const char *name, *label; } kinds[] = {
    {INTERRUPT_OVERHEAD, "intOver", "A plane passing almost straight overhead"},
    {INTERRUPT_RARE, "intRare", "Emergencies and rare planes (747, A380, ...)"},
    {INTERRUPT_SATELLITE, "intSat", "A visible satellite pass about to start"},
    {INTERRUPT_LEAVE, "intLeave", "Time to leave for your train or bus (needs a walking time)"},
  };
  for (const auto &k : kinds)
    h += String("<label style=\"display:flex;gap:8px;align-items:center;margin:6px 0;color:#eee\"><input type=checkbox "
                "style=\"width:auto\" name=") + k.name + (settings.interrupts & k.bit ? " checked" : "") + "> " +
         k.label + "</label>";

  // Night mode
  h += "<label style=\"display:flex;gap:8px;align-items:center;margin-top:22px\"><input type=checkbox name=nightOn "
       "style=\"width:auto\"" + String(settings.nightOn ? " checked" : "") + "> Night mode</label>";
  h += "<div class=row><div><label>From</label><select name=nightStart>";
  for (int i = 0; i < 24; i++) h += opt(String(i), String(settings.nightStart), hourLabel(i).c_str());
  h += "</select></div><div><label>Until</label><select name=nightEnd>";
  for (int i = 0; i < 24; i++) h += opt(String(i), String(settings.nightEnd), hourLabel(i).c_str());
  h += "</select></div></div>";
  h += "<label>Night brightness</label><input name=nightBright type=number min=0 max=255 value=\"" +
       String(settings.nightBright) + "\"><div class=hint>0 turns the panel off.</div>";
  h += "<label>Time zone</label><select name=tz>";
  for (const auto &z : TIME_ZONES) h += opt(z.tz, settings.tz, z.label);
  bool known = false;
  for (const auto &z : TIME_ZONES) known |= settings.tz == z.tz;
  if (!known) h += opt(settings.tz, settings.tz, settings.tz.c_str());
  h += "</select>";
  time_t now = time(nullptr);
  if (now > 1700000000) {
    char buf[24];
    struct tm lt;
    localtime_r(&now, &lt);
    strftime(buf, sizeof(buf), "%a %H:%M", &lt);
    h += String("<div class=hint>The board's clock says ") + buf + ".</div>";
  } else {
    h += "<div class=hint>The board hasn't set its clock yet (needs internet).</div>";
  }

  h += "<button type=submit>Save</button></form>";
  h += "<form method=post action=/display/reset onsubmit=\"return confirm('Reset contrast and colors to defaults?')\">"
       "<button class=sec>Reset colors</button></form>";
  h += "<form method=get action=/><button class=sec>Back</button></form>";
  h += "</body></html>";
  server.send(200, "text/html", h);
}

static void handleBrightnessLive() {
  if (server.hasArg("v")) displaySetBrightness(constrain(server.arg("v").toInt(), 1, 255));
  server.send(204);
}

static void handleDisplaySave() {
  uint8_t oldPanels = settings.panelCount;
  if (server.hasArg("panels")) settings.panelCount = constrain(server.arg("panels").toInt(), 1, MAX_PANELS);
  if (server.hasArg("bright")) settings.brightness = constrain(server.arg("bright").toInt(), 1, 255);
  if (server.hasArg("contrast")) settings.contrast = constrain(server.arg("contrast").toInt(), 0, 100);
  settings.transitMap = server.hasArg("tmap");
  if (server.hasArg("maprot")) settings.mapRotate = ((server.arg("maprot").toInt() % 360) + 360) % 360;
  settings.nightOn = server.hasArg("nightOn");
  settings.interrupts = (server.hasArg("intOver") ? INTERRUPT_OVERHEAD : 0) | (server.hasArg("intRare") ? INTERRUPT_RARE : 0) |
                        (server.hasArg("intSat") ? INTERRUPT_SATELLITE : 0) | (server.hasArg("intLeave") ? INTERRUPT_LEAVE : 0);
  if (server.hasArg("nightStart")) settings.nightStart = constrain(server.arg("nightStart").toInt(), 0, 23);
  if (server.hasArg("nightEnd")) settings.nightEnd = constrain(server.arg("nightEnd").toInt(), 0, 23);
  if (server.hasArg("nightBright")) settings.nightBright = constrain(server.arg("nightBright").toInt(), 0, 255);
  if (server.hasArg("tz") && server.arg("tz").length() && server.arg("tz").length() < 48) settings.tz = server.arg("tz");
  settings.airlineColors = server.hasArg("airlinecol");  // unchecked boxes aren't sent
  settings.colTitle = parseColor(server.arg("cTitle"), settings.colTitle);
  settings.colRoute = parseColor(server.arg("cRoute"), settings.colRoute);
  settings.colInfo = parseColor(server.arg("cInfo"), settings.colInfo);
  settings.colDist = parseColor(server.arg("cDist"), settings.colDist);
  settings.colFooter = parseColor(server.arg("cFooter"), settings.colFooter);
  settingsSave();
  if (settings.panelCount != oldPanels) {
    // The panel driver is sized at boot, so a new panel count needs a restart.
    server.send(200, "text/html",
                "<meta http-equiv=refresh content=\"12;url=/display\">"
                "<body style='font-family:sans-serif;background:#111;color:#eee'>"
                "Restarting for the new panel count... this page reloads in a few seconds.</body>");
    delay(500);
    ESP.restart();
  }
  displaySetBrightness(settings.brightness);
  settingsChanged = true;
  server.sendHeader("Location", "/display?saved=1");
  server.send(303);
}

static void handleDisplayReset() {
  settingsResetColors();
  settingsSave();
  settingsChanged = true;
  server.sendHeader("Location", "/display?saved=1");
  server.send(303);
}

// ---------------------------------------------------------------------------
// Backup and restore: every setting, including each provider's, as one JSON file
// (handy for setting up a second board).
// ---------------------------------------------------------------------------

static void handleBackupPage() {
  String h = FPSTR(PAGE_HEAD);
  if (server.hasArg("restored")) h += "<div class=ok>Restored.</div>";
  h += "<label>Back up</label>"
       "<label style=\"display:flex;gap:8px;align-items:center\"><input type=checkbox id=keys style=\"width:auto\"> "
       "Include API keys</label><div class=hint>Leave this off before sharing the file.</div>"
       "<button type=button onclick=\"location='/config.json'+(keys.checked?'?keys=1':'')\">Download settings</button>";
  h += "<label style=\"margin-top:28px\">Restore</label><input type=file id=f accept=.json>"
       "<button type=button onclick=restore()>Restore from file</button><div id=msg class=hint></div>"
       "<div class=hint>Settings missing from the file are left as they are. A new panel count applies after a restart.</div>"
       "<script>async function restore(){const file=f.files[0];if(!file){msg.textContent='Pick a file first.';return;}"
       "const r=await fetch('/restore',{method:'POST',headers:{'Content-Type':'application/json'},body:await file.text()});"
       "if(r.ok)location='/backup?restored=1';else msg.textContent='Restore failed: '+await r.text();}</script>";
  h += "<form method=get action=/><button class=sec>Back</button></form></body></html>";
  server.send(200, "text/html", h);
}

static void handleConfigDownload() {
  bool keys = server.hasArg("keys");
  JsonDocument doc;
  doc["overhead"] = 1;  // file format version
  doc["firmware"] = FW_VERSION;
  settingsToJson(doc["settings"].to<JsonObject>());
  JsonObject provs = doc["providers"].to<JsonObject>();
  int nb;
  const ProviderBinding *bind = providerBindings(nb);
  for (int i = 0; i < nb; i++) {
    Provider *p = bind[i].create();
    int nf = 0;
    const ProviderField *f = p->fields(nf);
    JsonObject o = provs[bind[i].id].to<JsonObject>();
    for (int k = 0; k < nf; k++) {
      if (f[k].secret && !keys) continue;
      String v = providerSetting(bind[i].id, f[k].key, f[k].secret ? "" : f[k].def);
      if (f[k].secret && !v.length()) continue;
      o[f[k].key] = v;
    }
    delete p;
  }
  String out;
  serializeJsonPretty(doc, out);
  server.sendHeader("Content-Disposition", "attachment; filename=overhead-settings.json");
  server.send(200, "application/json", out);
}

static void handleRestore() {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["overhead"].is<int>()) {
    server.send(400, "text/plain", err ? err.c_str() : "not an Overhead settings file");
    return;
  }
  String oldProvider = settings.provider, oldProvider2 = settings.provider2;
  settingsFromJson(doc["settings"].as<JsonObjectConst>());
  if (!createProviderExists(settings.provider)) settings.provider = oldProvider;
  // Keep only sources this firmware knows.
  String also;
  int nk;
  const ProviderBinding *known = providerBindings(nk);
  for (int i = 0; i < nk; i++)
    if (inList(settings.provider2, known[i].id)) also += String(also.length() ? "," : "") + known[i].id;
  settings.provider2 = also;
  (void)oldProvider2;
  JsonObjectConst provs = doc["providers"];
  int nb;
  const ProviderBinding *bind = providerBindings(nb);
  for (int i = 0; i < nb; i++) {
    JsonObjectConst o = provs[bind[i].id];
    if (o.isNull()) continue;
    Provider *p = bind[i].create();
    int nf = 0;
    const ProviderField *f = p->fields(nf);
    for (int k = 0; k < nf; k++) {
      if (!o[f[k].key].is<const char *>()) continue;
      String v = o[f[k].key].as<const char *>();
      v.trim();
      if (f[k].secret && !v.length()) continue;
      setProviderSetting(bind[i].id, f[k].key, v);
    }
    delete p;
  }
  settingsSave();
  displaySetBrightness(settings.brightness);
  settingsChanged = true;
  server.send(200, "text/plain", "ok");
}

static void handleNycStations() {
  server.send(200, "text/plain", nycStationSearch(server.arg("q"), settings.lat, settings.lon, 8));
}

void webBegin() {
  server.on("/transit/nycsub/stations", HTTP_GET, handleNycStations);
  server.on("/display", HTTP_GET, handleDisplayPage);
  server.on("/display/save", HTTP_POST, handleDisplaySave);
  server.on("/display/reset", HTTP_POST, handleDisplayReset);
  server.on("/brightness", HTTP_GET, handleBrightnessLive);
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/wifi-reset", HTTP_POST, handleWifiReset);
  server.on("/status.json", HTTP_GET, handleStatus);
  server.on("/backup", HTTP_GET, handleBackupPage);
  server.on("/config.json", HTTP_GET, handleConfigDownload);
  server.on("/restore", HTTP_POST, handleRestore);
  server.on("/update", HTTP_GET, [] () { server.send(200, "text/html", FPSTR(UPDATE_PAGE)); });
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.begin();
}

void webLoop() { server.handleClient(); }

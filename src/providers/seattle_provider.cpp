#include "seattle_provider.h"
#include "../net.h"
#include "transit.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

static const ProviderField FIELDS[] = {
  {"stops", "Stop IDs",
   "Comma-separated OneBusAway stop IDs, e.g. <b>1_75403</b>. Find a stop on "
   "<a href='https://pugetsound.onebusaway.org' style='color:#7af'>pugetsound.onebusaway.org</a> "
   "or a bus stop sign (King County Metro stop #12345 = <b>1_12345</b>). "
   "Link stations have one ID per platform.", ""},
  {"lines", "Only these routes (optional)", "e.g. <b>E Line, C Line, 1 Line, 49</b>. Empty = all routes at the stops.", ""},
  {"key", "OneBusAway API key",
   "Free from Sound Transit: see "
   "<a href='https://www.soundtransit.org/help-contacts/business-information/open-transit-data-otd/otd-downloads' "
   "style='color:#7af'>Open Transit Data</a>. <b>TEST</b> works for trying it out.", "TEST", true},
    TRANSIT_WALK_FIELD,
};

const ProviderField *SeattleTransitProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

void SeattleTransitProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, configured_ ? "NONE IN 60 MIN" : "SEE SETTINGS PAGE", n);
}

// ---------------------------------------------------------------------------
// Route shapes (OneBusAway /shape), cached by shape id across fetches
// ---------------------------------------------------------------------------

namespace {
struct ShapeEntry {
  char id[28];
  RouteShape shape;
  bool tried;  // fetched (even if it failed), so it isn't retried every poll
};
constexpr int MAX_SHAPES = 8;
ShapeEntry shapes[MAX_SHAPES];
int nextShape = 0;

ShapeEntry *findShape(const char *id) {
  for (int i = 0; i < MAX_SHAPES; i++)
    if (shapes[i].id[0] && !strcmp(shapes[i].id, id)) return &shapes[i];
  return nullptr;
}

void fetchShape(const char *shapeId, const String &key) {
  ShapeEntry &e = shapes[nextShape];
  nextShape = (nextShape + 1) % MAX_SHAPES;
  strlcpy(e.id, shapeId, sizeof(e.id));
  e.shape.n = 0;
  e.tried = true;

  String url = String("https://api.pugetsound.onebusaway.org/api/where/shape/") + shapeId + ".json?key=" + key;
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return;
  int code = http.GET();
  if (code != 200) {
    Serial.printf("[sea] HTTP %d for shape %s\n", code, shapeId);
    http.end();
    return;
  }
  JsonDocument filter;
  filter["data"]["entry"]["points"] = true;
  JsonDocument doc(psram());
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  const char *pts = doc["data"]["entry"]["points"] | "";
  if (err || !*pts) {
    Serial.printf("[sea] shape %s: %s\n", shapeId, err.c_str());
    return;
  }
  // Long shapes have thousands of points; thin them before simplifying.
  constexpr int CAP = 400;
  static float lat[CAP], lon[CAP];
  int approx = strlen(pts) / 6 + 1;
  int n = decodePolyline(pts, approx / CAP + 1, lat, lon, CAP);
  simplifyShape(lat, lon, n, e.shape);
  Serial.printf("[sea] shape %s: %d points\n", shapeId, e.shape.n);
}
}  // namespace

// Service alerts ("situations") for the routes on screen, rebuilt every fetch.
namespace {
constexpr int MAX_ALERTS = 8;
char alertIds[MAX_ALERTS][40];
char alertText[MAX_ALERTS][120];
int nalerts = 0;

const char *alertFor(JsonArrayConst situationIds, JsonArrayConst situations) {
  for (const char *sid : situationIds) {
    if (!sid) continue;
    for (int i = 0; i < nalerts; i++)
      if (!strcmp(alertIds[i], sid)) return alertText[i];
    for (JsonObjectConst s : situations) {
      if (strcmp(s["id"] | "", sid) != 0) continue;
      const char *text = s["summary"]["value"] | "";
      if (!*text || nalerts == MAX_ALERTS) break;
      strlcpy(alertIds[nalerts], sid, sizeof(alertIds[0]));
      strlcpy(alertText[nalerts], text, sizeof(alertText[0]));
      return alertText[nalerts++];
    }
  }
  return nullptr;
}
}  // namespace

// One stop's arrivals -> list. Returns false on network/API error.
static bool fetchStop(const String &stopId, const String &key, ArrivalList &list, int &shapeBudget) {
  String url = "https://api.pugetsound.onebusaway.org/api/where/arrivals-and-departures-for-stop/" +
               stopId + ".json?key=" + key + "&minutesBefore=0&minutesAfter=60";

  WiFiClientSecure client;
  client.setInsecure();  // public data; avoids hard-coding CA certificates
  HTTPClient http;
  http.useHTTP10(true);  // no chunked encoding, so the JSON can be stream-parsed
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    feedError("Seattle: HTTP %d for stop %s", code, stopId.c_str());
    http.end();
    return false;
  }

  // The response includes large "references" sections; keep only what we use.
  JsonDocument filter;
  filter["currentTime"] = true;
  filter["code"] = true;
  JsonObject ad = filter["data"]["entry"]["arrivalsAndDepartures"].add<JsonObject>();
  for (const char *k : {"routeId", "routeShortName", "tripHeadsign", "predicted", "numberOfStopsAway",
                        "predictedDepartureTime", "scheduledDepartureTime", "stopId", "tripId"})
    ad[k] = true;
  ad["situationIds"] = true;
  ad["tripStatus"]["position"] = true;  // where the vehicle is now
  JsonObject si = filter["data"]["references"]["situations"].add<JsonObject>();
  si["id"] = true;
  si["summary"]["value"] = true;
  JsonObject rt = filter["data"]["references"]["routes"].add<JsonObject>();
  rt["id"] = true;
  rt["shortName"] = true;
  rt["color"] = true;
  JsonObject st = filter["data"]["references"]["stops"].add<JsonObject>();
  st["id"] = true;
  st["name"] = true;
  st["lat"] = true;
  st["lon"] = true;
  JsonObject tr = filter["data"]["references"]["trips"].add<JsonObject>();
  tr["id"] = true;
  tr["shapeId"] = true;

  JsonDocument doc(psram());
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err || (doc["code"] | 200) != 200) {
    feedError("Seattle: stop %s: %s (code %d)", stopId.c_str(), err.c_str(), (int)(doc["code"] | 0));
    return false;
  }

  int64_t now = doc["currentTime"] | (int64_t)0;  // ms
  JsonArray routes = doc["data"]["references"]["routes"];
  JsonArray stops = doc["data"]["references"]["stops"];
  JsonArray trips = doc["data"]["references"]["trips"];
  JsonArrayConst situations = doc["data"]["references"]["situations"];

  for (JsonObject a : doc["data"]["entry"]["arrivalsAndDepartures"].as<JsonArray>()) {
    int64_t predicted = a["predictedDepartureTime"] | (int64_t)0;
    int64_t scheduled = a["scheduledDepartureTime"] | (int64_t)0;
    int64_t t = predicted > 0 ? predicted : scheduled;
    if (!t || !now) continue;

    Arrival *arr = list.add();
    if (!arr) break;
    memset(arr, 0, sizeof(*arr));
    copyClean(arr->route, sizeof(arr->route), a["routeShortName"] | "?");
    copyClean(arr->dest, sizeof(arr->dest), a["tripHeadsign"] | "");
    arr->minutes = (int32_t)((t - now) / 60000);
    arr->realtime = predicted > 0;
    arr->stopsAway = a["numberOfStopsAway"].is<int>() ? max(0, a["numberOfStopsAway"].as<int>()) : -1;
    arr->alert = alertFor(a["situationIds"], situations);
    arr->vLat = a["tripStatus"]["position"]["lat"] | 0.0f;
    arr->vLon = a["tripStatus"]["position"]["lon"] | 0.0f;

    const char *routeId = a["routeId"] | "";
    for (JsonObject r : routes) {
      if (strcmp(r["id"] | "", routeId) == 0) {
        arr->hasColor = parseHexColor(r["color"] | "", arr->color);
        break;
      }
    }
    const char *sid = a["stopId"] | "";
    for (JsonObject s : stops) {
      if (strcmp(s["id"] | "", sid) == 0) {
        copyClean(arr->stop, sizeof(arr->stop), s["name"] | "");
        arr->hereLat = s["lat"] | 0.0f;
        arr->hereLon = s["lon"] | 0.0f;
        break;
      }
    }
    if (settings.transitMap) {
      const char *tid = a["tripId"] | "";
      for (JsonObject t : trips) {
        if (strcmp(t["id"] | "", tid) != 0) continue;
        const char *shapeId = t["shapeId"] | "";
        if (!*shapeId) break;
        ShapeEntry *e = findShape(shapeId);
        if (!e && shapeBudget > 0) {  // a couple of new shapes per poll, so a poll stays quick
          shapeBudget--;
          fetchShape(shapeId, key);
          e = findShape(shapeId);
        }
        if (e && e->shape.n >= 2) arr->shape = &e->shape;
        break;
      }
    }
  }
  return true;
}

bool SeattleTransitProvider::fetch(CardList &out) {
  String stops = providerSetting(SEATTLE_ID, "stops");
  String lines = providerSetting(SEATTLE_ID, "lines");
  String key = providerSetting(SEATTLE_ID, "key", "TEST");
  stops.trim();
  key.trim();
  configured_ = stops.length() > 0;
  if (!configured_) {
    out.clear();
    out.ok = true;
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) return false;

  static ArrivalList list;  // static: keeps it off the task stack
  list.count = 0;
  nalerts = 0;
  bool anyOk = false;
  int n = 0;
  int shapeBudget = 2;
  bool anyFailed = false;
  forEachItem(stops, [&](const String &id) {
    if (n++ >= 6) return;
    bool ok = fetchStop(id, key.length() ? key : String("TEST"), list, shapeBudget);
    anyOk |= ok;
    anyFailed |= !ok;
  });
  if (!anyOk) return false;
  buildTransitCards(list, lines, transitWalkMinutes(SEATTLE_ID), 60, out);
  // A stop that failed (the shared TEST key gets rate-limited) shouldn't blank
  // the board: if nothing is left, report a failure so the last good list stays.
  if (anyFailed && out.count == 0) return false;
  return true;
}

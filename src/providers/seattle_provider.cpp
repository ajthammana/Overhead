#include "seattle_provider.h"
#include "transit.h"
#include "../settings.h"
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
};

const ProviderField *SeattleTransitProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

void SeattleTransitProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, configured_ ? "NONE IN 60 MIN" : "SEE SETTINGS PAGE", n);
}

// One stop's arrivals -> list. Returns false on network/API error.
static bool fetchStop(const String &stopId, const String &key, ArrivalList &list) {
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
    Serial.printf("[sea] HTTP %d for stop %s\n", code, stopId.c_str());
    http.end();
    return false;
  }

  // The response includes large "references" sections; keep only what we use.
  JsonDocument filter;
  filter["currentTime"] = true;
  filter["code"] = true;
  JsonObject ad = filter["data"]["entry"]["arrivalsAndDepartures"].add<JsonObject>();
  for (const char *k : {"routeId", "routeShortName", "tripHeadsign", "predicted",
                        "predictedDepartureTime", "scheduledDepartureTime", "stopId"})
    ad[k] = true;
  JsonObject rt = filter["data"]["references"]["routes"].add<JsonObject>();
  rt["id"] = true;
  rt["shortName"] = true;
  rt["color"] = true;
  JsonObject st = filter["data"]["references"]["stops"].add<JsonObject>();
  st["id"] = true;
  st["name"] = true;

  JsonDocument doc;
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err || (doc["code"] | 200) != 200) {
    Serial.printf("[sea] stop %s: %s (code %d)\n", stopId.c_str(), err.c_str(), (int)(doc["code"] | 0));
    return false;
  }

  int64_t now = doc["currentTime"] | (int64_t)0;  // ms
  JsonArray routes = doc["data"]["references"]["routes"];
  JsonArray stops = doc["data"]["references"]["stops"];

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
    out = CardList();
    out.ok = true;
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) return false;

  static ArrivalList list;  // static: keeps it off the task stack
  list.count = 0;
  bool anyOk = false;
  int n = 0;
  forEachItem(stops, [&](const String &id) {
    if (n++ < 6) anyOk |= fetchStop(id, key.length() ? key : String("TEST"), list);
  });
  if (!anyOk) return false;
  buildTransitCards(list, lines, 60, out);
  return true;
}

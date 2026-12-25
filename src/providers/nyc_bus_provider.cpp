#include "nyc_bus_provider.h"
#include "../net.h"
#include "transit.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

static const ProviderField FIELDS[] = {
  {"stops", "Bus stop codes",
   "The 6-digit code on the bus stop sign (e.g. <b>308209</b>), comma-separated. "
   "Also shown on <a href='https://bustime.mta.info' style='color:#7af'>bustime.mta.info</a>.", ""},
  {"lines", "Only these routes (optional)", "e.g. <b>M15, M15-SBS, B63</b>. Empty = all routes at the stops.", ""},
  {"key", "MTA Bus Time API key",
   "Free, usually issued within half an hour: "
   "<a href='https://bt.mta.info/developers' style='color:#7af'>request one here</a>.", "", true},
    TRANSIT_WALK_FIELD,
};

const ProviderField *NycBusProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

void NycBusProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, configured_ ? "NONE IN 60 MIN" : "SEE SETTINGS PAGE", n);
}

// SIRI v2 sends some values as arrays of strings, v1 as plain strings.
static const char *firstString(JsonVariant v) {
  if (v.is<JsonArray>()) return v[0] | "";
  return v | "";
}

static bool fetchStop(const String &stop, const String &key, ArrivalList &list) {
  String url = "https://bustime-classic.mta.info/api/siri/stop-monitoring.json?version=2&key=" + key +
               "&MonitoringRef=" + stop;

  WiFiClientSecure client;
  client.setInsecure();  // public data; avoids hard-coding CA certificates
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    feedError("NYC bus: HTTP %d for stop %s", code, stop.c_str());
    http.end();
    return false;
  }

  JsonDocument filter;
  JsonObject sd = filter["Siri"]["ServiceDelivery"].to<JsonObject>();
  sd["ResponseTimestamp"] = true;
  JsonObject mvj = sd["StopMonitoringDelivery"][0]["MonitoredStopVisit"][0]["MonitoredVehicleJourney"].to<JsonObject>();
  mvj["PublishedLineName"] = true;
  mvj["DestinationName"] = true;
  mvj["MonitoredCall"]["ExpectedArrivalTime"] = true;
  mvj["MonitoredCall"]["AimedArrivalTime"] = true;
  mvj["MonitoredCall"]["StopPointName"] = true;
  mvj["MonitoredCall"]["Extensions"]["Distances"]["StopsFromCall"] = true;

  JsonDocument doc(psram());
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter),
                      DeserializationOption::NestingLimit(20));  // SIRI nests 11+ deep
  http.end();
  if (err) {
    feedError("NYC bus: stop %s: %s", stop.c_str(), err.c_str());
    return false;
  }

  JsonObject delivery = doc["Siri"]["ServiceDelivery"];
  int64_t now = parseIso8601(delivery["ResponseTimestamp"] | "");
  if (!now) return false;  // usually a bad key or stop code

  for (JsonObject visit : delivery["StopMonitoringDelivery"][0]["MonitoredStopVisit"].as<JsonArray>()) {
    JsonObject j = visit["MonitoredVehicleJourney"];
    JsonObject call = j["MonitoredCall"];
    int64_t expected = parseIso8601(call["ExpectedArrivalTime"] | "");
    int64_t aimed = parseIso8601(call["AimedArrivalTime"] | "");
    int64_t t = expected ? expected : aimed;
    if (!t) continue;

    Arrival *a = list.add();
    if (!a) break;
    memset(a, 0, sizeof(*a));
    copyClean(a->route, sizeof(a->route), firstString(j["PublishedLineName"]));
    copyClean(a->dest, sizeof(a->dest), firstString(j["DestinationName"]));
    copyClean(a->stop, sizeof(a->stop), firstString(call["StopPointName"]));
    a->minutes = (int32_t)((t - now) / 60);
    a->realtime = expected != 0;
    JsonVariant stops = call["Extensions"]["Distances"]["StopsFromCall"];
    a->stopsAway = stops.is<int>() ? max(0, stops.as<int>()) : -1;
    a->color = 0x0039A6;  // MTA bus blue
    a->hasColor = true;
  }
  return true;
}

bool NycBusProvider::fetch(CardList &out) {
  String stops = providerSetting(NYC_BUS_ID, "stops");
  String lines = providerSetting(NYC_BUS_ID, "lines");
  String key = providerSetting(NYC_BUS_ID, "key");
  stops.trim();
  key.trim();
  configured_ = stops.length() > 0 && key.length() > 0;
  if (!configured_) {
    out.clear();
    out.ok = true;
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) return false;

  static ArrivalList list;
  list.count = 0;
  bool anyOk = false;
  int n = 0;
  forEachItem(stops, [&](const String &id) {
    if (n++ < 6) anyOk |= fetchStop(id, key, list);
  });
  if (!anyOk) return false;
  buildTransitCards(list, lines, transitWalkMinutes(NYC_BUS_ID), 60, out);
  return true;
}

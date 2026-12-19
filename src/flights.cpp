#include "flights.h"
#include "feed.h"
#include "settings.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <math.h>
#include "iata_codes.h"
#include "net.h"
#include <StreamUtils.h>

// Public, read-only flight data, so certificate pinning isn't worth the
// maintenance (CA certs rotate and would brick the gift unit).
// HTTP/1.1, since adsb.fi answers HTTP/1.0 requests with "426 Upgrade
// Required". A 1.1 reply may come chunked; body() undoes that so the JSON can
// still be parsed as it streams in.
static const char *TRANSFER_ENCODING[] = {"Transfer-Encoding"};

static bool httpGet(HTTPClient &http, WiFiClientSecure &client, const char *url) {
  client.setInsecure();
  http.useHTTP10(false);
  http.setReuse(false);  // "Connection: close": one request per connection
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return false;
  http.collectHeaders(TRANSFER_ENCODING, 1);
  return true;
}

static bool isChunked(HTTPClient &http) { return http.header("Transfer-Encoding").equalsIgnoreCase("chunked"); }

static float haversineKm(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371.0;
  double dLat = radians(lat2 - lat1);
  double dLon = radians(lon2 - lon1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(radians(lat1)) * cos(radians(lat2)) * sin(dLon / 2) * sin(dLon / 2);
  return (float)(R * 2 * atan2(sqrt(a), sqrt(1 - a)));
}

static void copyTrim(char *dst, size_t n, const char *src) {
  if (!src) { dst[0] = 0; return; }
  while (*src == ' ') src++;
  strlcpy(dst, src, n);
  size_t len = strlen(dst);
  while (len && dst[len - 1] == ' ') dst[--len] = 0;
}

// Keep `list` sorted by distance, at most MAX_FLIGHTS entries.
static void insertNearest(FlightList &list, const Flight &f) {
  int pos = list.count;
  while (pos > 0 && list.items[pos - 1].distKm > f.distKm) pos--;
  if (pos >= MAX_FLIGHTS) return;
  int last = min(list.count, MAX_FLIGHTS - 1);
  for (int i = last; i > pos; i--) list.items[i] = list.items[i - 1];
  list.items[pos] = f;
  if (list.count < MAX_FLIGHTS) list.count++;
}

int airlineIcao(const char *cs, char icao[4]) {
  size_t len = strlen(cs);
  // ICAO style: 3 letters + digit
  if (len >= 4 && isalpha((unsigned char)cs[0]) && isalpha((unsigned char)cs[1]) &&
      isalpha((unsigned char)cs[2]) && isdigit((unsigned char)cs[3])) {
    memcpy(icao, cs, 3);
    icao[3] = 0;
    return 3;
  }
  // IATA style: known 2-char code + digit
  if (len >= 3 && isdigit((unsigned char)cs[2])) {
    for (const auto &m : IATA_TO_ICAO) {
      if (cs[0] == m.iata[0] && cs[1] == m.iata[1]) {
        strlcpy(icao, m.icao, 4);
        return 2;
      }
    }
  }
  return 0;
}

bool fetchFlights(FlightList &out) {
  FlightList result;
  if (WiFi.status() != WL_CONNECTED) { out.ok = false; return false; }

  int nm = (int)ceil(settings.radiusKm / 1.852);
  nm = constrain(nm, 1, 250);

  char url[200];
  snprintf(url, sizeof(url), "%s/lat/%.4f/lon/%.4f/dist/%d",
           settings.apiBase.c_str(), settings.lat, settings.lon, nm);

  WiFiClientSecure client;
  HTTPClient http;
  Serial.printf("[flights] GET %s\n", url);
  if (!httpGet(http, client, url)) { out.ok = false; return false; }

  int code = http.GET();
  if (code != 200) {
    feedError("Flights: HTTP %d (%s)", code, http.errorToString(code).c_str());
    http.end();
    out.ok = false;
    return false;
  }

  // Only keep the fields we use; the raw response can be tens of KB.
  // adsb.lol calls the aircraft list "ac"; adsb.fi calls it "aircraft".
  JsonDocument filter;
  for (const char *listKey : {"ac", "aircraft"}) {
    JsonObject fa = filter[listKey].add<JsonObject>();
    for (const char *k : {"flight", "t", "r", "alt_baro", "gs", "track",
                          "baro_rate", "geom_rate", "lat", "lon", "squawk"}) {
      fa[k] = true;
    }
  }

  JsonDocument doc(psram());
  ChunkDecodingStream dechunked(http.getStream());
  Stream &body = isChunked(http) ? (Stream &)dechunked : http.getStream();
  DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    feedError("Flights: bad response (%s)", err.c_str());
    out.ok = false;
    return false;
  }

  JsonArray list = doc["ac"].isNull() ? doc["aircraft"].as<JsonArray>()
                                       : doc["ac"].as<JsonArray>();
  int raw = 0;
  for (JsonObject ac : list) {
    raw++;
    // alt_baro is the string "ground" for planes on the ground: skip those
    // and anything without a position.
    JsonVariant alt = ac["alt_baro"];
    if (alt.isNull() || alt.is<const char *>() || ac["lat"].isNull() || ac["lon"].isNull())
      continue;

    Flight f{};
    copyTrim(f.callsign, sizeof(f.callsign), ac["flight"] | "");
    if (!f.callsign[0]) continue;
    if (settings.flightFilter >= FILTER_AIRLINES && !isAirlineCallsign(f.callsign)) continue;

    f.altFt = ac["alt_baro"].as<int>();
    if (settings.maxAltFt && f.altFt > (int32_t)settings.maxAltFt) continue;

    f.distKm = haversineKm(settings.lat, settings.lon,
                           ac["lat"].as<double>(), ac["lon"].as<double>());
    if (f.distKm > settings.radiusKm) continue;

    copyTrim(f.type, sizeof(f.type), ac["t"] | "");
    copyTrim(f.reg, sizeof(f.reg), ac["r"] | "");
    copyTrim(f.squawk, sizeof(f.squawk), ac["squawk"] | "");
    f.gsKt = ac["gs"] | 0.0f;
    f.track = ac["track"] | 0.0f;
    f.vrateFpm = ac["baro_rate"].is<int>() ? ac["baro_rate"].as<int>()
                                           : (ac["geom_rate"] | 0);

    result.totalInRange++;
    insertNearest(result, f);
  }

  Serial.printf("[flights] %d aircraft in response, %d after filters\n", raw, result.totalInRange);
  result.ok = true;
  out = result;
  return true;
}

// ---------------------------------------------------------------------------
// Route lookup (callsign -> origin/destination) via adsbdb.com, cached.
// ---------------------------------------------------------------------------

struct RouteEntry {
  char     callsign[10];
  char     origin[5];
  char     dest[5];
  uint32_t at;
  bool     used;
};

static const uint32_t ROUTE_TTL_MS = 6UL * 60 * 60 * 1000;  // 6 hours
static RouteEntry cache[32];
static int cacheNext = 0;

static RouteEntry *findCached(const char *cs) {
  for (auto &e : cache) {
    if (e.used && strcmp(e.callsign, cs) == 0) {
      if (millis() - e.at < ROUTE_TTL_MS) return &e;
      e.used = false;
      return nullptr;
    }
  }
  return nullptr;
}

static bool isAlnum(const char *s) {
  for (; *s; s++) if (!isalnum((unsigned char)*s)) return false;
  return true;
}

static void pickCode(char *dst, size_t n, JsonObject airport) {
  const char *iata = airport["iata_code"] | "";
  const char *icao = airport["icao_code"] | "";
  strlcpy(dst, iata[0] ? iata : icao, n);
}

// Returns false on a network error (not cached, retried next time).
static bool lookupRoute(const char *cs, RouteEntry &e) {
  char url[96];
  snprintf(url, sizeof(url), "https://api.adsbdb.com/v0/callsign/%s", cs);

  WiFiClientSecure client;
  HTTPClient http;
  if (!httpGet(http, client, url)) return false;

  int code = http.GET();
  memset(&e, 0, sizeof(e));
  strlcpy(e.callsign, cs, sizeof(e.callsign));
  e.at = millis();
  e.used = true;

  if (code == 404) { http.end(); return true; }  // unknown callsign: cache as empty
  if (code != 200) { http.end(); return false; }

  JsonDocument filter;
  filter["response"]["flightroute"]["origin"]["iata_code"] = true;
  filter["response"]["flightroute"]["origin"]["icao_code"] = true;
  filter["response"]["flightroute"]["destination"]["iata_code"] = true;
  filter["response"]["flightroute"]["destination"]["icao_code"] = true;

  JsonDocument doc(psram());
  ChunkDecodingStream dechunked(http.getStream());
  Stream &body = isChunked(http) ? (Stream &)dechunked : http.getStream();
  DeserializationError err = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  http.end();
  if (err) return false;

  JsonObject route = doc["response"]["flightroute"];
  if (!route.isNull()) {
    pickCode(e.origin, sizeof(e.origin), route["origin"]);
    pickCode(e.dest, sizeof(e.dest), route["destination"]);
  }
  return true;
}

void resolveRoutes(FlightList &list, int maxLookups) {
  int lookups = 0;
  for (int i = 0; i < list.count; i++) {
    Flight &f = list.items[i];
    if (!isAlnum(f.callsign)) continue;

    // Look routes up by the ICAO-style callsign (AS7907 -> ASA7907).
    char key[12];
    char icao[4];
    int used = airlineIcao(f.callsign, icao);
    if (used == 2) snprintf(key, sizeof(key), "%s%s", icao, f.callsign + 2);
    else strlcpy(key, f.callsign, sizeof(key));

    RouteEntry *e = findCached(key);
    if (!e && lookups < maxLookups) {
      RouteEntry fresh;
      lookups++;
      if (lookupRoute(key, fresh)) {
        cache[cacheNext] = fresh;
        e = &cache[cacheNext];
        cacheNext = (cacheNext + 1) % (int)(sizeof(cache) / sizeof(cache[0]));
      }
    }
    if (e) {
      strlcpy(f.origin, e->origin, sizeof(f.origin));
      strlcpy(f.dest, e->dest, sizeof(f.dest));
    }
  }
}

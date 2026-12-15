// Tests for the newer screens: weather helpers, satellite helpers, ferries,
// flight interrupts, transit "time to leave", and the big-JSON stream walker.
#include "providers/weather_provider.h"
#include "providers/satellite_provider.h"
#include "providers/ferry_provider.h"
#include "providers/flight_provider.h"
#include "providers/json_stream.h"
#include "providers/transit.h"
#include "flights.h"
#include "settings.h"
#include <cstdio>
#include <ctime>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
      failures++;                                                      \
    }                                                                  \
  } while (0)
#define CHECK_STR(a, b)                                                                \
  do {                                                                                 \
    if (strcmp((a), (b)) != 0) {                                                       \
      printf("FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b));           \
      failures++;                                                                      \
    }                                                                                  \
  } while (0)

// A Client that serves a string, `chunk` bytes per read, like a slow socket.
struct StringClient : Client {
  std::string data;
  size_t pos = 0, chunk;
  StringClient(const std::string &d, size_t c) : data(d), chunk(c) {}
  int available() override { return (int)std::min(chunk, data.size() - pos); }
  int read(uint8_t *b, size_t n) override {
    size_t k = std::min(n, data.size() - pos);
    memcpy(b, data.data() + pos, k);
    pos += k;
    return (int)k;
  }
  int read() override { return pos < data.size() ? (uint8_t)data[pos++] : -1; }
  uint8_t connected() override { return pos < data.size(); }
};

static void testWeather() {
  CHECK(describeWeather(0, true).icon == ICON_SUN);
  CHECK(describeWeather(0, false).icon == ICON_MOON);
  CHECK_STR(describeWeather(63, true).text, "RAIN");
  CHECK(describeWeather(95, true).icon == ICON_STORM);
  CHECK(describeWeather(73, true).icon == ICON_SNOW);
  char buf[20];
  float dryThenRain[] = {0, 0, 0.3f, 0.5f};
  rainMessage(buf, sizeof(buf), dryThenRain, 4, false);
  CHECK_STR(buf, "RAIN IN 30 MIN");
  float rainThenDry[] = {0.4f, 0.2f, 0.2f, 0, 0};
  rainMessage(buf, sizeof(buf), rainThenDry, 5, true);
  CHECK_STR(buf, "DRY IN 45 MIN");
  float allDry[] = {0, 0, 0};
  rainMessage(buf, sizeof(buf), allDry, 3, false);
  CHECK_STR(buf, "");
  CHECK_STR(mountainMessage(10, true), "MOUNTAIN IS OUT");
  CHECK_STR(mountainMessage(90, true), "MOUNTAIN HIDING");
  CHECK_STR(mountainMessage(10, false), "");  // no point at night
}

static void testSky() {
  int x, y;
  bool behind;
  orbitPoint(47.6, -122.3, 47.6, -122.3, x, y, behind);  // right under the viewer: the middle
  CHECK(x == ORBIT_C && y == ORBIT_C && !behind);
  orbitPoint(0, 90, 0, 0, x, y, behind);  // a quarter of the way round, east: the right edge
  CHECK(x == ORBIT_C + ORBIT_R && y == ORBIT_C && !behind);
  orbitPoint(90, 0, 0, 0, x, y, behind);  // north pole from the equator: the top edge
  CHECK(x == ORBIT_C && y == ORBIT_C - ORBIT_R && !behind);
  orbitPoint(-47.6, 57.7, 47.6, -122.3, x, y, behind);  // the far side of the Earth: hidden
  CHECK(behind);
  orbitPoint(0, 120, 0, 0, x, y, behind);  // far side but out past the globe's edge: shown
  CHECK(!behind);
  CHECK_STR(compass(0), "N");
  CHECK_STR(compass(350), "N");
  CHECK_STR(compass(135), "SE");
  CHECK_STR(compass(290), "W");
  char buf[16];
  formatCountdown(buf, sizeof(buf), 10);
  CHECK_STR(buf, "NOW");
  formatCountdown(buf, sizeof(buf), 4 * 60 + 10);
  CHECK_STR(buf, "5 MIN");
  formatCountdown(buf, sizeof(buf), 42 * 60);
  CHECK_STR(buf, "42MIN");
  formatCountdown(buf, sizeof(buf), 3600 + 5 * 60);
  CHECK_STR(buf, "1H 05");
  formatCountdown(buf, sizeof(buf), 12 * 3600 + 40 * 60);
  CHECK_STR(buf, "12H40");
  formatCountdown(buf, sizeof(buf), 2 * 86400 + 3 * 3600 + 59);
  CHECK_STR(buf, "2D 3H");
  formatCountdown(buf, sizeof(buf), 12 * 86400);
  CHECK_STR(buf, "12D");

  // The ISS reaches well past Seattle; Hubble's orbit never gets 10 degrees up there.
  const char *iss = "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.49559475441234";
  const char *hubble = "2 20580  28.4699 288.8102 0002495 321.7771 171.5855 15.24308954 01234";
  double r = reachLatitude(iss, 10);
  CHECK(r > 60 && r < 70);
  r = reachLatitude(hubble, 10);
  CHECK(r > 40 && r < 46);
  CHECK(r < 47.6);
}

static void testFerries() {
  CHECK(parseMsDate("/Date(1702512000000-0800)/") == 1702512000LL);
  CHECK(parseMsDate("nope") == 0);
  CHECK_STR(ferryTerminalAbbrev(7), "SEA");
  CHECK_STR(ferryTerminalAbbrev(3), "BAI");
  CHECK(ferryTerminalAbbrev(999) == nullptr);
}

static void testFlightPriority() {
  settings.interrupts = INTERRUPT_OVERHEAD | INTERRUPT_RARE;
  Flight f{};
  strcpy(f.callsign, "ASA123");
  strcpy(f.type, "B39M");
  f.distKm = 10;
  f.altFt = 9000;
  char why[16];
  CHECK(flightPriority(f, why, sizeof(why)) == 0);
  f.distKm = 1.0f;  // right overhead
  CHECK(flightPriority(f, why, sizeof(why)) == 1);
  f.distKm = 10;
  strcpy(f.type, "B748");
  CHECK(flightPriority(f, why, sizeof(why)) == 2);
  strcpy(f.squawk, "7700");
  CHECK(flightPriority(f, why, sizeof(why)) == 3);
  CHECK_STR(why, "SQUAWK 7700");
  settings.interrupts = 0;  // all off
  CHECK(flightPriority(f, why, sizeof(why)) == 0);
}

static void testLeaveNow() {
  settings.interrupts = INTERRUPT_LEAVE;
  static ArrivalList l;
  l.count = 0;
  Arrival *a = l.add();
  memset(a, 0, sizeof(*a));
  strcpy(a->route, "A");
  strcpy(a->dest, "Inwood");
  strcpy(a->stop, "Times Sq");
  a->minutes = 6;
  a->stopsAway = -1;
  static CardList out;
  buildTransitCards(l, String(), 5, 60, out);  // 5-minute walk, train in 6: go now
  CHECK(out.count == 1 && out.items[0].priority == 1 && out.items[0].key[0]);
  l.items[0].minutes = 12;
  buildTransitCards(l, String(), 5, 60, out);
  CHECK(out.items[0].priority == 0);
}

static void testJsonStream() {
  std::string body = "{\"last_updated\":1,\"ttl\":5,\"data\":{\"note\":\"stations, not here\",\"stations\" : [";
  for (int i = 0; i < 2000; i++) {
    body += (i ? "," : "");
    body += "{\"station_id\":\"s" + std::to_string(i) + "\",\"num_bikes_available\":" + std::to_string(i % 17) +
            ",\"vehicle_types\":[{\"id\":1,\"count\":2}],\"name\":\"Some [long] name, with \\\"quotes\\\"\"}";
  }
  body += "\n]}}";
  StringClient client(body, 300);
  BufferedStream s(client);
  CHECK(seekArray(s, "stations"));
  JsonDocument filter, doc;
  filter["station_id"] = true;
  filter["num_bikes_available"] = true;
  int n = 0, bikes1999 = -1;
  while (nextElement(s, doc, filter)) {
    n++;
    if (!strcmp(doc["station_id"] | "", "s1999")) bikes1999 = doc["num_bikes_available"] | -1;
  }
  CHECK(n == 2000);
  CHECK(bikes1999 == 1999 % 17);

  StringClient none("{\"data\":{\"other\":[1,2]}}", 7);
  BufferedStream s2(none);
  CHECK(!seekArray(s2, "stations"));
}

int main() {
  settingsLoad();
  testWeather();
  testSky();
  testFerries();
  testFlightPriority();
  testLeaveNow();
  testJsonStream();
  if (failures) {
    printf("screens: %d failure(s)\n", failures);
    return 1;
  }
  printf("screens: ok\n");
  return 0;
}

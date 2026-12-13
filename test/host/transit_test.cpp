// Tests for the transit helpers: grouping arrivals into cards, the walking-time
// filter, alert cleanup, text fitting, polylines and shape simplification.
#include "providers/transit.h"
#include "settings.h"
#include <cstdio>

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

static Arrival *add(ArrivalList &l, const char *route, const char *dest, const char *stop, int minutes,
                    int stopsAway = -1, const char *alert = nullptr) {
  Arrival *a = l.add();
  memset(a, 0, sizeof(*a));
  strlcpy(a->route, route, sizeof(a->route));
  strlcpy(a->dest, dest, sizeof(a->dest));
  strlcpy(a->stop, stop, sizeof(a->stop));
  a->minutes = minutes;
  a->stopsAway = stopsAway;
  a->alert = alert;
  a->color = 0x0039A6;
  a->hasColor = true;
  return a;
}

static void testGrouping() {
  static ArrivalList l;
  l.count = 0;
  add(l, "A", "Inwood-207 St", "42 St-Port Authority", 9, 4);
  add(l, "A", "Inwood-207 St", "42 St-Port Authority", 3, 1);
  add(l, "C", "168 St", "42 St-Port Authority", 5, 2);
  add(l, "A", "Inwood-207 St", "42 St-Port Authority", 17, 9);
  add(l, "E Line", "Aurora Village", "3rd Ave & Pine St", 0);
  static CardList out;
  buildTransitCards(l, String(), 0, 60, out);
  CHECK(out.ok);
  CHECK(out.count == 3);
  CHECK(out.total == 5);
  // Soonest group first: the E Line arriving now.
  CHECK_STR(out.items[0].badge, "E");
  CHECK_STR(out.items[0].subtitle, "NOW");
  CHECK(out.items[0].stripApprox);  // no stop count reported: estimated
  // The A: next at 3, then 9 and 17.
  const Card &a = out.items[1];
  CHECK_STR(a.badge, "A");
  CHECK_STR(a.subtitle, "3 MIN");
  CHECK_STR(a.infoRight, "9,17 MIN");
  CHECK(a.strip[0] == 1 && a.strip[1] == 4 && a.strip[2] == 9);
  CHECK(!a.stripApprox);
  CHECK(a.hasAccent && a.accentB == 0xA6);
}

static void testLinesAndWalk() {
  static ArrivalList l;
  l.count = 0;
  add(l, "A", "Inwood", "Times Sq", 2);
  add(l, "A", "Inwood", "Times Sq", 6);
  add(l, "C", "168 St", "Times Sq", 4);
  static CardList out;
  buildTransitCards(l, String("a"), 0, 60, out);  // line filter is case-insensitive
  CHECK(out.count == 1);
  CHECK_STR(out.items[0].badge, "A");
  // A 5-minute walk hides the 2- and 4-minute trains.
  buildTransitCards(l, String(), 5, 60, out);
  CHECK(out.count == 1);
  CHECK_STR(out.items[0].subtitle, "6 MIN");
  CHECK(out.total == 1);
}

static void testWalkSetting() {
  CHECK(transitWalkMinutes("sea") == 0);
  setProviderSetting("sea", "walk", "7");
  CHECK(transitWalkMinutes("sea") == 7);
  setProviderSetting("sea", "walk", "500");
  CHECK(transitWalkMinutes("sea") == 60);  // clamped
}

static void testAlerts() {
  static ArrivalList l;
  l.count = 0;
  const char *alert = "  [A] trains are running with \xe2\x80\x9c" "delays\xe2\x80\x9d   while we fix a signal ";
  add(l, "A", "Inwood", "Times Sq", 5, -1, alert);
  add(l, "C", "168 St", "Times Sq", 7);
  static CardList out;
  buildTransitCards(l, String(), 0, 60, out);
  CHECK(out.count == 2);
  // Brackets dropped, non-ASCII replaced, spaces collapsed, upper case.
  CHECK_STR(out.items[0].alert, "A TRAINS ARE RUNNING WITH DELAYS WHILE WE FIX A SIGNAL");
  CHECK_STR(out.items[1].alert, "");
}

static void testFitWords() {
  char buf[16];
  fitWords(buf, sizeof(buf), "Astoria-Ditmars Blvd", 8);
  CHECK_STR(buf, "Astoria");
  fitWords(buf, sizeof(buf), "Flatbush Av", 8);
  CHECK_STR(buf, "Flatbush");
  fitWords(buf, sizeof(buf), "Wakefield-241 St", 7);
  CHECK_STR(buf, "Wakefie");  // no break close enough: hard cut
  fitWords(buf, sizeof(buf), "3rd Ave & Pine St", 9);
  CHECK_STR(buf, "3rd Ave");  // no dangling "&"
  char badge[5];
  badgeFromRoute(badge, sizeof(badge), "E Line");
  CHECK_STR(badge, "E");
  badgeFromRoute(badge, sizeof(badge), "M15-SBS");
  CHECK_STR(badge, "M15");
}

static void testPolylineAndSimplify() {
  // Google's reference example.
  float lat[8], lon[8];
  int n = decodePolyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@", 1, lat, lon, 8);
  CHECK(n == 3);
  CHECK(fabsf(lat[0] - 38.5f) < 1e-4f && fabsf(lon[0] + 120.2f) < 1e-4f);
  CHECK(fabsf(lat[2] - 43.252f) < 1e-4f && fabsf(lon[2] + 126.453f) < 1e-4f);
  n = decodePolyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@", 2, lat, lon, 8);
  CHECK(n == 2 && fabsf(lat[1] - 43.252f) < 1e-4f);  // the last point is always kept

  // A long zig-zag keeps its ends and stays within SHAPE_POINTS.
  static float la[500], lo[500];
  for (int i = 0; i < 500; i++) {
    la[i] = 40.0f + i * 0.001f;
    lo[i] = -73.9f + ((i / 50) % 2 ? 0.01f : 0.0f);
  }
  RouteShape s;
  simplifyShape(la, lo, 500, s);
  CHECK(s.n >= 18 && s.n <= SHAPE_POINTS);  // every corner, no collinear filler
  CHECK(s.lat[0] == la[0] && s.lat[s.n - 1] == la[499]);
}

static void testIso8601() {
  CHECK(parseIso8601("2026-12-10T17:30:00.000-05:00") == 1796941800);
  CHECK(parseIso8601("2026-12-10T22:30:00Z") == 1796941800);
  CHECK(parseIso8601("garbage") == 0);
}

int main() {
  settingsLoad();
  testGrouping();
  testLinesAndWalk();
  testWalkSetting();
  testAlerts();
  testFitWords();
  testPolylineAndSimplify();
  testIso8601();
  if (failures) {
    printf("transit: %d failure(s)\n", failures);
    return 1;
  }
  printf("transit: ok\n");
  return 0;
}

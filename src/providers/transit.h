#pragma once
// Shared pieces for transit providers (Seattle, NYC subway, NYC bus): each one
// collects Arrivals, and buildTransitCards() groups them into display cards,
// one per route + destination, with the next few times.
#include <Arduino.h>
#include "../card.h"

// A route's shape, cut down to a handful of points for a tiny map.
constexpr int SHAPE_POINTS = 24;
struct RouteShape {
  uint8_t n = 0;
  float lat[SHAPE_POINTS];
  float lon[SHAPE_POINTS];
};

// Cuts a polyline down to at most SHAPE_POINTS points, keeping its corners
// (Ramer-Douglas-Peucker). Points are lat/lon degrees.
void simplifyShape(const float *lat, const float *lon, int n, RouteShape &out);

// Google encoded polyline (as OneBusAway's /shape returns) -> points, keeping
// every `step`-th point plus the last. Returns how many were written (<= cap).
int decodePolyline(const char *s, int step, float *lat, float *lon, int cap);

// The point `km` back along the route from the shape point nearest your stop
// (toward the shape's start, or its end if `reversed`): roughly where a vehicle
// is when its position isn't reported. False if the shape is too short to say.
bool pointBefore(const RouteShape &s, float hereLat, float hereLon, float km, float &lat, float &lon,
                 bool reversed = false);

struct Arrival {
  char    route[10];     // "E Line", "A", "M15" (also used for grouping and line filters)
  char    badge[5];      // short name for the badge: "E", "A", "M15"
  char    dest[24];      // headsign / destination
  char    stop[24];      // stop or station name (where you'd board)
  int32_t minutes;       // minutes until arrival (can be <= 0: "NOW")
  bool    realtime;      // live prediction (vs. scheduled time)
  uint32_t color;        // 0xRRGGBB route color, or 0 for none
  bool    hasColor;
  int16_t stopsAway;     // stops before reaching yours (0 = yours is next), -1 = unknown
  const RouteShape *shape;  // the route's shape, or null; owned by the provider
  float   hereLat, hereLon; // your stop (both 0 = unknown)
  float   vLat, vLon;       // where the vehicle is now (both 0 = unknown)
  float   destLat, destLon; // where the trip ends (both 0 = unknown: the shape is
                            // taken to run the way the trip goes)
  const char *alert;        // service alert for this route, or null; owned by the provider
};

constexpr int MAX_ARRIVALS = 48;

struct ArrivalList {
  Arrival items[MAX_ARRIVALS];
  int count = 0;
  Arrival *add() { return count < MAX_ARRIVALS ? &items[count++] : nullptr; }
};

// Groups arrivals into cards, one per route + destination: badge, destination,
// next arrival, later arrivals, stop strip and route map. Arrivals sooner than
// minMinutes (you can't walk there in time) or more than maxMinutes away are
// dropped. `lines` (comma-separated, optional) keeps only those routes,
// case-insensitive ("E Line, C Line" or "A,C").
void buildTransitCards(ArrivalList &arrivals, const String &lines, int minMinutes, int maxMinutes,
                       CardList &out);

// The "Minutes to walk to the stop" field every transit provider offers.
#define TRANSIT_WALK_FIELD \
  {"walk", "Minutes to walk to the stop", \
   "Hides anything arriving sooner than you could get there. 0 = show everything.", "0", false}
int transitWalkMinutes(const char *providerId);

// True if `route` is in the comma-separated list (or the list is empty).
bool routeAllowed(const char *route, const String &lines);

// Badge text from a route name: "E Line" -> "E", "1 Line" -> "1", "M15-SBS" -> "M15".
// Copies src into dst keeping at most maxChars characters, cutting at a word
// or "-" boundary when one is close enough ("Astoria-Ditmars Blvd" -> "Astoria").
void fitWords(char *dst, size_t n, const char *src, int maxChars);
void badgeFromRoute(char *badge, size_t n, const char *route);

// Copies src into dst (size n), trimming spaces.
void copyClean(char *dst, size_t n, const char *src);

// "FF6319" / "#FF6319" -> 0xFF6319. Returns false if not a 6-digit hex color.
bool parseHexColor(const char *s, uint32_t &out);

// ISO 8601 "2026-12-10T05:01:02.123-05:00" -> unix seconds (UTC). 0 if invalid.
int64_t parseIso8601(const char *s);

// Splits a comma-separated list; calls fn for each trimmed, non-empty item.
template <typename F>
void forEachItem(const String &list, F fn) {
  int start = 0;
  while (start <= (int)list.length()) {
    int comma = list.indexOf(',', start);
    if (comma < 0) comma = list.length();
    String item = list.substring(start, comma);
    item.trim();
    if (item.length()) fn(item);
    start = comma + 1;
  }
}

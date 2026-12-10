#pragma once
// Shared pieces for transit providers (Seattle, NYC subway, NYC bus): each one
// collects Arrivals, and buildTransitCards() groups them into display cards,
// one per route + destination, with the next few times.
#include <Arduino.h>
#include "../card.h"

struct Arrival {
  char    route[10];     // "E Line", "A", "M15"
  char    dest[24];      // headsign / destination
  char    stop[24];      // stop or station name (where you'd board)
  int32_t minutes;       // minutes until arrival (can be <= 0: "NOW")
  bool    realtime;      // live prediction (vs. scheduled time)
  uint32_t color;        // 0xRRGGBB route color, or 0 for none
  bool    hasColor;
};

constexpr int MAX_ARRIVALS = 48;

struct ArrivalList {
  Arrival items[MAX_ARRIVALS];
  int count = 0;
  Arrival *add() { return count < MAX_ARRIVALS ? &items[count++] : nullptr; }
};

// Groups arrivals into cards: title = route, subtitle = destination,
// left = stop, right = next arrival, footer = the ones after. Arrivals more than
// maxMinutes away are dropped. `lines` (comma-separated, optional) keeps only
// those routes, case-insensitive ("E Line, C Line" or "A,C").
void buildTransitCards(ArrivalList &arrivals, const String &lines, int maxMinutes, CardList &out);

// True if `route` is in the comma-separated list (or the list is empty).
bool routeAllowed(const char *route, const String &lines);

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

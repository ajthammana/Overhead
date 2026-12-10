#include "transit.h"

void copyClean(char *dst, size_t n, const char *src) {
  if (!src) src = "";
  while (*src == ' ') src++;
  strlcpy(dst, src, n);
  size_t len = strlen(dst);
  while (len && dst[len - 1] == ' ') dst[--len] = 0;
}

bool routeAllowed(const char *route, const String &lines) {
  bool any = false, found = false;
  forEachItem(lines, [&](const String &item) {
    any = true;
    if (item.equalsIgnoreCase(route)) found = true;
  });
  return !any || found;
}

bool parseHexColor(const char *s, uint32_t &out) {
  if (!s) return false;
  if (*s == '#') s++;
  if (strlen(s) != 6) return false;
  for (int i = 0; i < 6; i++)
    if (!isxdigit((unsigned char)s[i])) return false;
  out = strtoul(s, nullptr, 16);
  return true;
}

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

int64_t parseIso8601(const char *s) {
  if (!s) return 0;
  int Y, M, D, h, m, sec;
  if (sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &Y, &M, &D, &h, &m, &sec) != 6) return 0;
  const char *p = s + 19;
  if (*p == '.') {
    p++;
    while (isdigit((unsigned char)*p)) p++;
  }
  int offset = 0;  // seconds east of UTC
  if (*p == '+' || *p == '-') {
    int oh = 0, om = 0;
    sscanf(p + 1, "%2d:%2d", &oh, &om);
    offset = (oh * 3600 + om * 60) * (*p == '-' ? -1 : 1);
  }
  return daysFromCivil(Y, M, D) * 86400 + h * 3600 + m * 60 + sec - offset;
}

static void upper(char *s) {
  for (; *s; s++) *s = toupper((unsigned char)*s);
}

void buildTransitCards(ArrivalList &arrivals, const String &lines, int maxMinutes, CardList &out) {
  out = CardList();

  // Sort soonest first (insertion sort; the list is small).
  for (int i = 1; i < arrivals.count; i++) {
    Arrival a = arrivals.items[i];
    int j = i - 1;
    while (j >= 0 && arrivals.items[j].minutes > a.minutes) {
      arrivals.items[j + 1] = arrivals.items[j];
      j--;
    }
    arrivals.items[j + 1] = a;
  }

  // Group by route + destination, in order of each group's soonest arrival.
  struct Group {
    int first;
    int mins[3];
    int n;
  };
  Group groups[MAX_CARDS];
  int ngroups = 0;
  int total = 0;

  for (int i = 0; i < arrivals.count; i++) {
    const Arrival &a = arrivals.items[i];
    if (a.minutes < -1 || a.minutes > maxMinutes) continue;  // already gone, or too far out
    if (!routeAllowed(a.route, lines)) continue;
    total++;
    int g = 0;
    for (; g < ngroups; g++) {
      const Arrival &f = arrivals.items[groups[g].first];
      if (strcmp(f.route, a.route) == 0 && strcmp(f.dest, a.dest) == 0) break;
    }
    if (g == ngroups) {
      if (ngroups == MAX_CARDS) continue;
      groups[ngroups] = {i, {0, 0, 0}, 0};
      ngroups++;
    }
    if (groups[g].n < 3) groups[g].mins[groups[g].n++] = a.minutes;
  }

  for (int g = 0; g < ngroups; g++) {
    const Arrival &a = arrivals.items[groups[g].first];
    Card &c = out.items[g];
    c = Card();

    strlcpy(c.title, a.route, sizeof(c.title));
    upper(c.title);
    strlcpy(c.subtitle, a.dest, 11);  // 10 characters fit across the panel in the big font
    if (a.hasColor) {
      c.accentR = (a.color >> 16) & 0xFF;
      c.accentG = (a.color >> 8) & 0xFF;
      c.accentB = a.color & 0xFF;
      // Very dark route colors are unreadable on LEDs; let the title color win.
      c.hasAccent = (c.accentR + c.accentG + c.accentB) > 120;
    }

    int m0 = groups[g].mins[0];
    if (m0 <= 0) strlcpy(c.infoRight, "NOW", sizeof(c.infoRight));
    else snprintf(c.infoRight, sizeof(c.infoRight), "%d MIN", (int)min(m0, 999));

    // Stop name, cut to fit beside the next-arrival time (small font: 4 px/char).
    int room = (64 - 4 * (int)strlen(c.infoRight) - 4) / 4;
    room = constrain(room, 0, (int)sizeof(c.infoLeft) - 1);
    strlcpy(c.infoLeft, a.stop, room + 1);
    upper(c.infoLeft);

    if (groups[g].n >= 3)
      snprintf(c.footer, sizeof(c.footer), "THEN %d, %d MIN", groups[g].mins[1], groups[g].mins[2]);
    else if (groups[g].n == 2)
      snprintf(c.footer, sizeof(c.footer), "THEN %d MIN", groups[g].mins[1]);
    else
      strlcpy(c.footer, a.realtime ? "LIVE" : "SCHEDULED", sizeof(c.footer));
    c.trend = TREND_NONE;
  }
  out.count = ngroups;
  out.total = total;
  out.ok = true;
}

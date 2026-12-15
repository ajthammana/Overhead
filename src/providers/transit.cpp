#include "transit.h"
#include "../settings.h"
#include <math.h>
#include <time.h>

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

void badgeFromRoute(char *badge, size_t n, const char *route) {
  char buf[16];
  copyClean(buf, sizeof(buf), route);
  // "E Line" / "1 Line" (RapidRide, Link): keep the part before " Line".
  char *sp = strstr(buf, " Line");
  if (!sp) sp = strstr(buf, " LINE");
  if (sp) *sp = 0;
  // "M15-SBS" -> "M15", "Bx12+" -> "Bx12": badges have room for ~4 characters.
  for (char *p = buf; *p; p++)
    if (*p == '-' || *p == '+' || *p == ' ') { *p = 0; break; }
  strlcpy(badge, buf, n);
}

void fitWords(char *dst, size_t n, const char *src, int maxChars) {
  if (maxChars < 0) maxChars = 0;
  if ((int)n - 1 < maxChars) maxChars = (int)n - 1;
  int len = strlen(src);
  if (len <= maxChars) { strlcpy(dst, src, n); return; }
  int cut = maxChars;
  for (int i = maxChars; i >= 3; i--)
    if (src[i] == ' ' || src[i] == '-' || src[i] == '/') { cut = i; break; }
  memcpy(dst, src, cut);
  dst[cut] = 0;
  while (cut > 0 && strchr(" -/&", dst[cut - 1])) dst[--cut] = 0;
}

static void upper(char *s) {
  for (; *s; s++) *s = toupper((unsigned char)*s);
}

// ---------------------------------------------------------------------------
// Route shapes
// ---------------------------------------------------------------------------

// Flat-earth projection around the shape's middle: fine at city scale.
struct XY { float x, y; };

static float segDist(XY p, XY a, XY b) {
  float dx = b.x - a.x, dy = b.y - a.y;
  float len2 = dx * dx + dy * dy;
  float t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0;
  t = constrain(t, 0.0f, 1.0f);
  float ex = a.x + t * dx - p.x, ey = a.y + t * dy - p.y;
  return sqrtf(ex * ex + ey * ey);
}

// Google encoded polyline -> points, keeping every `step`-th one (plus the last).
int decodePolyline(const char *s, int step, float *lat, float *lon, int cap) {
  int32_t la = 0, lo = 0;
  int n = 0, idx = 0;
  float lastLat = 0, lastLon = 0;
  while (*s) {
    int32_t v[2];
    for (int k = 0; k < 2; k++) {
      int32_t result = 0;
      int shift = 0, b;
      do {
        b = *s ? (*s++ - 63) : 0;
        result |= (int32_t)(b & 0x1f) << shift;
        shift += 5;
      } while (b >= 0x20 && *s);
      v[k] = (result & 1) ? ~(result >> 1) : (result >> 1);
    }
    la += v[0];
    lo += v[1];
    lastLat = la / 1e5f;
    lastLon = lo / 1e5f;
    if (idx++ % step == 0 && n < cap) { lat[n] = lastLat; lon[n] = lastLon; n++; }
  }
  if (n && n < cap && (lat[n - 1] != lastLat || lon[n - 1] != lastLon)) { lat[n] = lastLat; lon[n] = lastLon; n++; }
  return n;
}

void simplifyShape(const float *lat, const float *lon, int n, RouteShape &out) {
  out.n = 0;
  if (n <= 0) return;
  if (n <= SHAPE_POINTS) {
    for (int i = 0; i < n; i++) { out.lat[i] = lat[i]; out.lon[i] = lon[i]; }
    out.n = n;
    return;
  }
  float k = cosf(lat[n / 2] * 0.01745329f);
  auto xy = [&](int i) { return XY{lon[i] * k, lat[i]}; };

  // Greedy Douglas-Peucker: start with the two ends, then keep adding the point
  // furthest from the line drawn so far until SHAPE_POINTS are used.
  int keep[SHAPE_POINTS];
  int nk = 2;
  keep[0] = 0;
  keep[1] = n - 1;
  while (nk < SHAPE_POINTS) {
    float best = 0;
    int bestIdx = -1, bestSeg = -1;
    for (int s = 0; s + 1 < nk; s++) {
      XY a = xy(keep[s]), b = xy(keep[s + 1]);
      for (int i = keep[s] + 1; i < keep[s + 1]; i++) {
        float d = segDist(xy(i), a, b);
        if (d > best) { best = d; bestIdx = i; bestSeg = s; }
      }
    }
    if (bestIdx < 0) break;
    for (int j = nk; j > bestSeg + 1; j--) keep[j] = keep[j - 1];
    keep[bestSeg + 1] = bestIdx;
    nk++;
  }
  for (int i = 0; i < nk; i++) { out.lat[i] = lat[keep[i]]; out.lon[i] = lon[keep[i]]; }
  out.n = nk;
}

static float kmBetween(float la0, float lo0, float la1, float lo1) {
  float k = cosf((la0 + la1) * 0.5f * 0.01745329f);
  float dy = (la1 - la0) * 111.2f, dx = (lo1 - lo0) * 111.2f * k;
  return sqrtf(dx * dx + dy * dy);
}

bool pointBefore(const RouteShape &s, float hereLat, float hereLon, float km, float &lat, float &lon,
                 bool reversed) {
  if (s.n < 2) return false;
  // Nearest shape point to your stop, then walk back from there.
  int best = 0;
  float bd = 1e9f;
  for (int i = 0; i < s.n; i++) {
    float d = kmBetween(s.lat[i], s.lon[i], hereLat, hereLon);
    if (d < bd) { bd = d; best = i; }
  }
  int step = reversed ? 1 : -1;
  lat = s.lat[best];
  lon = s.lon[best];
  for (int i = best; i + step >= 0 && i + step < s.n && km > 0; i += step) {
    int j = i + step;
    float seg = kmBetween(s.lat[j], s.lon[j], s.lat[i], s.lon[i]);
    if (seg >= km) {
      float f = km / seg;
      lat = s.lat[i] + (s.lat[j] - s.lat[i]) * f;
      lon = s.lon[i] + (s.lon[j] - s.lon[i]) * f;
      return true;
    }
    km -= seg;
    lat = s.lat[j];
    lon = s.lon[j];
  }
  return true;  // ran off the end of the route: it's at the first stop
}

// Projects a shape, your stop and the next vehicles into the card's map,
// turned by the user's rotation and scaled into 0..63 keeping its proportions.
static void projectMap(const RouteShape &s, float hereLat, float hereLon, const Arrival *const *veh,
                       int nveh, Card &c) {
  c.mapN = 0;
  if (s.n < 2) return;
  float midLat = (s.lat[0] + s.lat[s.n - 1]) / 2;
  float k = cosf(midLat * 0.01745329f);
  float rot = settings.mapRotate * 0.01745329f;
  float cr = cosf(rot), sr = sinf(rot);
  auto proj = [&](float la, float lo) {
    float x = lo * k, y = -la;               // screen: x right = east, y down = south
    return XY{x * cr - y * sr, x * sr + y * cr};  // turn clockwise
  };
  XY pts[SHAPE_POINTS];
  float minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
  for (int i = 0; i < s.n; i++) {
    pts[i] = proj(s.lat[i], s.lon[i]);
    minX = min(minX, pts[i].x); maxX = max(maxX, pts[i].x);
    minY = min(minY, pts[i].y); maxY = max(maxY, pts[i].y);
  }
  float span = max(maxX - minX, maxY - minY);
  if (span <= 0) return;
  float scale = 63.0f / span;
  for (int i = 0; i < s.n; i++) {
    c.mapX[i] = (uint8_t)lroundf((pts[i].x - minX) * scale);
    c.mapY[i] = (uint8_t)lroundf((pts[i].y - minY) * scale);
  }
  c.mapW = (uint8_t)lroundf((maxX - minX) * scale);
  c.mapH = (uint8_t)lroundf((maxY - minY) * scale);
  c.mapN = s.n;
  // Which end is blue: the north end of a mostly north-south route, else the
  // east end. Decided on the map (not the trip), so both directions agree.
  float dLat = s.lat[s.n - 1] - s.lat[0], dLon = (s.lon[s.n - 1] - s.lon[0]) * k;
  c.mapLastIsBlue = fabsf(dLat) >= fabsf(dLon) ? dLat > 0 : dLon > 0;
  // Which way the vehicles go: toward whichever end is nearer the trip's last
  // stop, when that's known; otherwise the way the shape runs.
  c.vehToLast = true;
  if (nveh && (veh[0]->destLat != 0 || veh[0]->destLon != 0)) {
    float dl = veh[0]->destLat, dn = veh[0]->destLon;
    c.vehToLast = kmBetween(dl, dn, s.lat[s.n - 1], s.lon[s.n - 1]) <= kmBetween(dl, dn, s.lat[0], s.lon[0]);
  }
  // A point onto the map, or false if it's well off it.
  auto place = [&](float la, float lo, int8_t &px, int8_t &py) {
    XY h = proj(la, lo);
    float hx = (h.x - minX) * scale, hy = (h.y - minY) * scale;
    if (hx < -3 || hx > c.mapW + 3 || hy < -3 || hy > c.mapH + 3) return false;
    px = (int8_t)constrain(lroundf(hx), 0L, (long)c.mapW);
    py = (int8_t)constrain(lroundf(hy), 0L, (long)c.mapH);
    return true;
  };
  c.mapHereX = c.mapHereY = -1;
  bool haveHere = hereLat != 0 || hereLon != 0;
  if (haveHere) place(hereLat, hereLon, c.mapHereX, c.mapHereY);
  for (int v = 0; v < nveh && v < 3; v++) {
    const Arrival &a = *veh[v];
    float la = a.vLat, lo = a.vLon;
    if (la == 0 && lo == 0) {
      // No reported position: guess from the time, about 0.3 km a minute.
      if (!haveHere || !pointBefore(s, hereLat, hereLon, max(0, (int)a.minutes) * 0.3f, la, lo, !c.vehToLast))
        continue;
      c.vehApprox |= 1 << v;
    }
    if (!place(la, lo, c.vehX[v], c.vehY[v])) c.vehX[v] = c.vehY[v] = -1;
  }
}

int transitWalkMinutes(const char *providerId) {
  return constrain(providerSetting(providerId, "walk", "0").toInt(), 0L, 60L);
}

// Alerts come with HTML-ish markup and route bullets in brackets ("[A] trains...").
// Keep plain printable ASCII the panel font can draw, and collapse whitespace.
static void cleanAlert(char *dst, size_t n, const char *src) {
  size_t o = 0;
  bool space = true;
  for (const char *p = src; *p && o + 1 < n; p++) {
    unsigned char ch = (unsigned char)*p;
    if (ch == '[' || ch == ']') continue;
    if (ch < 32 || ch > 126) ch = ' ';
    if (ch == ' ') {
      if (space) continue;
      space = true;
    } else {
      space = false;
    }
    dst[o++] = (char)ch;
  }
  while (o && dst[o - 1] == ' ') o--;
  dst[o] = 0;
  upper(dst);
}

void buildTransitCards(ArrivalList &arrivals, const String &lines, int minMinutes, int maxMinutes,
                       CardList &out) {
  out.clear();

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
    int idx[3];  // up to three soonest arrivals in this group
    int n;
  };
  Group groups[MAX_CARDS];
  int ngroups = 0;
  int total = 0;

  for (int i = 0; i < arrivals.count; i++) {
    const Arrival &a = arrivals.items[i];
    if (a.minutes < -1 || a.minutes > maxMinutes) continue;  // already gone, or too far out
    if (minMinutes > 0 && a.minutes < minMinutes) continue;  // can't make it in time
    if (!routeAllowed(a.route, lines)) continue;
    total++;
    int g = 0;
    for (; g < ngroups; g++) {
      const Arrival &f = arrivals.items[groups[g].first];
      if (strcmp(f.route, a.route) == 0 && strcmp(f.dest, a.dest) == 0) break;
    }
    if (g == ngroups) {
      if (ngroups == MAX_CARDS) continue;
      groups[ngroups].first = i;
      groups[ngroups].n = 0;
      ngroups++;
    }
    if (groups[g].n < 3) groups[g].idx[groups[g].n++] = i;
  }

  for (int g = 0; g < ngroups; g++) {
    const Arrival &a = arrivals.items[groups[g].first];
    Card &c = out.items[g];
    c = Card();

    // Badge + destination + next arrival
    if (a.badge[0]) strlcpy(c.badge, a.badge, sizeof(c.badge));
    else badgeFromRoute(c.badge, sizeof(c.badge), a.route);
    strlcpy(c.title, a.dest, sizeof(c.title));
    if (a.hasColor) {
      c.accentR = (a.color >> 16) & 0xFF;
      c.accentG = (a.color >> 8) & 0xFF;
      c.accentB = a.color & 0xFF;
      c.hasAccent = true;
    }
    int m0 = arrivals.items[groups[g].idx[0]].minutes;
    if (m0 <= 0) strlcpy(c.subtitle, "NOW", sizeof(c.subtitle));
    else snprintf(c.subtitle, sizeof(c.subtitle), "%d MIN", (int)min(m0, 999));

    // Later arrivals on the right ("9,17 MIN"), stop name on the left in what's left.
    if (groups[g].n >= 3)
      snprintf(c.infoRight, sizeof(c.infoRight), "%d,%d MIN", arrivals.items[groups[g].idx[1]].minutes,
               arrivals.items[groups[g].idx[2]].minutes);
    else if (groups[g].n == 2)
      snprintf(c.infoRight, sizeof(c.infoRight), "%d MIN", arrivals.items[groups[g].idx[1]].minutes);
    int room = (64 - 4 * (int)strlen(c.infoRight) - 4) / 4;
    // If that would cut the stop's first word ("CAPITO"), show one later time instead of two.
    int firstWord = strcspn(a.stop, " -/");
    if (groups[g].n >= 3 && firstWord > room) {
      snprintf(c.infoRight, sizeof(c.infoRight), "%d MIN", arrivals.items[groups[g].idx[1]].minutes);
      room = (64 - 4 * (int)strlen(c.infoRight) - 4) / 4;
    }
    room = constrain(room, 0, (int)sizeof(c.infoLeft) - 1);
    fitWords(c.infoLeft, sizeof(c.infoLeft), a.stop, room);
    upper(c.infoLeft);

    // Strip: where the next vehicles are. Without a reported stop count, estimate
    // from the time (about two minutes between stops).
    for (int k = 0; k < groups[g].n; k++) {
      const Arrival &v = arrivals.items[groups[g].idx[k]];
      int stops = v.stopsAway;
      if (stops < 0) {
        stops = max(0, (int)v.minutes) / 2;
        c.stripApprox = true;
      }
      c.strip[k] = (int8_t)min(stops, 99);
    }
    if (settings.transitMap && a.shape) {
      const Arrival *veh[3];
      for (int k = 0; k < groups[g].n; k++) veh[k] = &arrivals.items[groups[g].idx[k]];
      projectMap(*a.shape, a.hereLat, a.hereLon, veh, groups[g].n, c);
      if (c.mapN >= 2) {
        c.layout = LAYOUT_ROUTE;
        fitWords(c.infoLeft, sizeof(c.infoLeft), a.stop, 9);  // the narrower text column
        upper(c.infoLeft);
        // Later times as bare numbers ("9 17"); the display labels them as room allows.
        if (groups[g].n >= 3)
          snprintf(c.infoRight, sizeof(c.infoRight), "%d %d", arrivals.items[groups[g].idx[1]].minutes,
                   arrivals.items[groups[g].idx[2]].minutes);
        else if (groups[g].n == 2)
          snprintf(c.infoRight, sizeof(c.infoRight), "%d", arrivals.items[groups[g].idx[1]].minutes);
        else
          c.infoRight[0] = 0;
      }
    }
    // Time to leave: the next one arrives just about when you'd get there on foot.
    if (minMinutes > 0 && (settings.interrupts & INTERRUPT_LEAVE) && m0 - minMinutes <= 1) {
      c.priority = 1;
      long when = (long)(time(nullptr) / 60) + m0;  // which departure, stable across polls
      snprintf(c.key, sizeof(c.key), "%.4s%.6s%ld", c.badge, a.dest, (when / 3) % 10000);
    }
    for (int k = 0; k < groups[g].n; k++) {
      const char *al = arrivals.items[groups[g].idx[k]].alert;
      if (al && *al) { cleanAlert(c.alert, sizeof(c.alert), al); break; }
    }
    c.trend = TREND_NONE;
  }
  out.count = ngroups;
  out.total = total;
  out.ok = true;
}

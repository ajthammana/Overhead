#include "satellite_provider.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <math.h>
#include <time.h>
// The library names an enum value `daylight`, which POSIX <time.h> also uses on
// some systems (glibc). Rename ours on the way in so both can coexist.
#define daylight sgp4_daylight
#include <Sgp4.h>
#undef daylight

static const ProviderField FIELDS[] = {
  {"ids", "Satellites",
   "NORAD catalog numbers, comma-separated, up to 3. <b>25544</b> = ISS, <b>48274</b> = Tiangong, "
   "<b>20580</b> = Hubble. Look others up on "
   "<a href='https://celestrak.org/satcat/search.php' style='color:#7af'>CelesTrak</a>.", "25544"},
  {"visible", "Only passes you can see",
   "<b>yes</b>: only passes when it's dark where you are and the satellite is in sunlight. "
   "<b>no</b>: every pass.", "yes"},
};

const ProviderField *SatelliteProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

void SatelliteProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, time(nullptr) > 1700000000 ? "NONE SOON" : "SETTING CLOCK", n);
}

const char *compass(double az) {
  static const char *names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int i = (int)floor(fmod(az + 22.5 + 360.0, 360.0) / 45.0);
  return names[i % 8];
}

void formatCountdown(char *buf, size_t n, long secs) {
  long mins = (secs + 59) / 60;
  if (secs <= 30) strlcpy(buf, "NOW", n);
  else if (mins < 10) snprintf(buf, n, "%ld MIN", mins);
  else if (mins < 60) snprintf(buf, n, "%ldMIN", mins);
  else if (secs < 10L * 3600) snprintf(buf, n, "%ldH %02ld", secs / 3600, secs % 3600 / 60);
  else if (secs < 24L * 3600) snprintf(buf, n, "%ldH%02ld", secs / 3600, secs % 3600 / 60);
  else if (secs < 10L * 86400) snprintf(buf, n, "%ldD %ldH", secs / 86400, secs % 86400 / 3600);
  else snprintf(buf, n, "%ldD", secs / 86400);
}

void viewVector(double lat, double lon, double viewLat, double viewLon, double &e, double &n,
                double &u) {
  const double d = M_PI / 180.0;
  double p0 = viewLat * d, l0 = viewLon * d, p = lat * d, l = lon * d;
  double vx = cos(p) * cos(l), vy = cos(p) * sin(l), vz = sin(p);
  e = -sin(l0) * vx + cos(l0) * vy;
  n = -sin(p0) * cos(l0) * vx - sin(p0) * sin(l0) * vy + cos(p0) * vz;
  u = cos(p0) * cos(l0) * vx + cos(p0) * sin(l0) * vy + sin(p0) * vz;
}

void orbitPoint(double lat, double lon, double viewLat, double viewLon, int &x, int &y,
                bool &behind) {
  double e, n, u;
  viewVector(lat, lon, viewLat, viewLon, e, n, u);
  x = (int)lround(ORBIT_C + ORBIT_R * e);
  y = (int)lround(ORBIT_C - ORBIT_R * n);
  behind = u < 0 && hypot(e, n) * ORBIT_R < ORBIT_GLOBE_R + 0.5;
}

double reachLatitude(const char *l2, double minEl) {
  // Line 2 columns (1-based): inclination 9-16, mean motion (rev/day) 53-63.
  if (strlen(l2) < 63) return 90;
  char buf[12];
  memcpy(buf, l2 + 8, 8);
  buf[8] = 0;
  double incl = atof(buf);
  memcpy(buf, l2 + 52, 11);
  buf[11] = 0;
  double revPerDay = atof(buf);
  if (revPerDay <= 0) return 90;
  const double MU = 398600.4418, RE = 6378.137;  // km^3/s^2, km
  double n = revPerDay * 2 * M_PI / 86400.0;      // rad/s
  double a = cbrt(MU / (n * n));                  // km
  double e = minEl * M_PI / 180.0;
  // Earth-centered angle between you and a satellite at height a - RE seen at elevation e.
  double lambda = acos(RE * cos(e) / a) - e;
  double i = incl > 90 ? 180 - incl : incl;
  return i + lambda * 180.0 / M_PI;
}

namespace {

constexpr int MAX_SATS = 3;
constexpr int ORBIT_POINTS = 24;
const uint32_t TLE_REFRESH_MS = 12UL * 3600 * 1000;  // CelesTrak updates a few times a day

struct SatState {
  long id = 0;
  char name[25] = "";
  char line1[80] = "", line2[80] = "";
  bool haveTle = false;
  uint32_t tleAt = 0;
  Sgp4 sgp4;
  passinfo pass;
  bool havePass = false;
  double siteLat = 0, siteLon = 0;  // the pass was computed for this location
  bool visibleOnly = true;
};
SatState sats[MAX_SATS];

double jdToUnix(double jd) { return (jd - 2440587.5) * 86400.0; }

const char *shortName(long id, const char *full) {
  switch (id) {
    case 25544: return "ISS";
    case 48274: return "CSS";
    case 20580: return "HST";  // Hubble; 6 letters don't fit
    default: return full;
  }
}

bool fetchTle(SatState &s) {
  char url[96];
  snprintf(url, sizeof(url), "https://celestrak.org/NORAD/elements/gp.php?CATNR=%ld&FORMAT=TLE", s.id);
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    feedError("Satellites: HTTP %d for %ld", code, s.id);
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();
  // Three lines: name, line 1, line 2.
  int a = body.indexOf('\n'), b = a < 0 ? -1 : body.indexOf('\n', a + 1);
  if (a < 0 || b < 0) {
    feedError("Satellites: no orbit data for %ld", s.id);
    return false;
  }
  String name = body.substring(0, a), l1 = body.substring(a + 1, b), l2 = body.substring(b + 1);
  name.trim();
  l1.trim();
  l2.trim();
  if (!l1.startsWith("1 ") || !l2.startsWith("2 ")) {
    feedError("Satellites: bad orbit data for %ld", s.id);
    return false;
  }
  strlcpy(s.name, name.c_str(), sizeof(s.name));
  strlcpy(s.line1, l1.c_str(), sizeof(s.line1));
  strlcpy(s.line2, l2.c_str(), sizeof(s.line2));
  s.sgp4.init(s.name, s.line1, s.line2);
  s.haveTle = true;
  s.tleAt = millis();
  s.havePass = false;
  return true;
}

// Finds the next pass (above 10 degrees) that hasn't ended yet.
bool findPass(SatState &s, double now) {
  s.sgp4.site(settings.lat, settings.lon, 0);
  s.siteLat = settings.lat;
  s.siteLon = settings.lon;
  s.sgp4.initpredpoint((unsigned long)now, 10.0);
  for (int tries = 0; tries < 30; tries++) {  // a couple of days of passes
    passinfo p;
    if (!s.sgp4.nextpass(&p, 20)) return false;
    vTaskDelay(1);  // let the idle task run: this is a lot of double math
    if (jdToUnix(p.jdstop) < now) continue;
    if (s.visibleOnly && p.sight != lighted) continue;
    s.pass = p;
    s.havePass = true;
    return true;
  }
  return false;
}

// The orbit around the globe, sampled over one revolution from now.
void addOrbit(SatState &s, double now, Card &c) {
  double period = 86400.0 / s.sgp4.revpday;
  double lat[ORBIT_POINTS], lon[ORBIT_POINTS];
  for (int i = 0; i < ORBIT_POINTS; i++) {
    double dt = period * i / ORBIT_POINTS;
    s.sgp4.findsat((unsigned long)(now + dt));
    lat[i] = s.sgp4.satLat;
    // The Earth turns under the orbit; add that back so the ring closes, as it
    // looks from space with the stars fixed.
    lon[i] = s.sgp4.satLon + 360.0 * dt / SIDEREAL_DAY;
  }
  // Where it crosses the equator heading north; look from a fixed angle past
  // that so the ring always has the same tilt.
  double node = lon[0];
  for (int i = 0; i < ORBIT_POINTS; i++) {
    int j = (i + 1) % ORBIT_POINTS;
    if (lat[i] < 0 && lat[j] >= 0) {
      double f = -lat[i] / (lat[j] - lat[i]);
      double dl = remainder(lon[j] - lon[i], 360.0);
      node = lon[i] + f * dl;
      break;
    }
  }
  double view = remainder(node + ORBIT_VIEW_FROM_NODE, 360.0);
  c.mapN = ORBIT_POINTS;
  c.mapW = c.mapH = 2 * ORBIT_C + 1;
  c.orbitT0 = (uint32_t)now;
  c.orbitPeriod = (uint16_t)lround(period);
  c.orbitViewLon = (int16_t)lround(view);
  c.orbitBehind = 0;
  for (int i = 0; i < ORBIT_POINTS; i++) {
    int x, y;
    bool behind;
    orbitPoint(lat[i], lon[i], ORBIT_VIEW_LAT, c.orbitViewLon, x, y, behind);
    c.mapX[i] = x;
    c.mapY[i] = y;
    if (behind) c.orbitBehind |= 1UL << i;
  }
}

void startCard(SatState &s, Card &c, bool dim) {
  c = Card();
  c.layout = LAYOUT_SKY;
  c.accentR = 120;
  c.accentG = dim ? 120 : 200;
  c.accentB = dim ? 140 : 255;
  c.hasAccent = true;
  strlcpy(c.title, shortName(s.id, s.name), sizeof(c.title));
}

void toCard(SatState &s, double now, Card &c) {
  startCard(s, c, false);
  const passinfo &p = s.pass;
  double start = jdToUnix(p.jdstart), stop = jdToUnix(p.jdstop);
  if (now >= start && now <= stop) {
    s.sgp4.findsat((unsigned long)now);
    strlcpy(c.subtitle, "NOW", sizeof(c.subtitle));
    snprintf(c.infoLeft, sizeof(c.infoLeft), "LOOK %s", compass(s.sgp4.satAz));
    snprintf(c.footer, sizeof(c.footer), "UP %d", (int)lround(s.sgp4.satEl));
  } else {
    formatCountdown(c.subtitle, sizeof(c.subtitle), (long)(start - now));
    strlcpy(c.infoLeft, "TO VIEW", sizeof(c.infoLeft));
    snprintf(c.footer, sizeof(c.footer), "%s>%s", compass(p.azstart), compass(p.azstop));
  }
  addOrbit(s, now, c);

  // Interrupt shortly before a visible pass (and while it's up).
  if ((settings.interrupts & INTERRUPT_SATELLITE) && p.sight == lighted && start - now <= 180 && now <= stop) {
    c.priority = 2;
    snprintf(c.key, sizeof(c.key), "%ld@%ld", s.id, (long)(start / 60));
  }
}

// For a satellite whose orbit never comes high enough to see from here.
void neverCard(SatState &s, double now, Card &c) {
  startCard(s, c, true);
  strlcpy(c.subtitle, "NEVER", sizeof(c.subtitle));
  strlcpy(c.infoLeft, "TOO FAR", sizeof(c.infoLeft));
  strlcpy(c.footer, settings.lat > 0 ? "NORTH" : "SOUTH", sizeof(c.footer));
  addOrbit(s, now, c);
}

}  // namespace

bool SatelliteProvider::fetch(CardList &out) {
  double now = (double)time(nullptr);
  if (now < 1700000000) {
    feedError("Satellites: waiting for the clock to be set");
    return false;
  }
  String ids = providerSetting(SATELLITE_ID, "ids", "25544");
  String vis = providerSetting(SATELLITE_ID, "visible", "yes");
  bool visibleOnly = !vis.equalsIgnoreCase("no");

  // Which satellites, in order (up to MAX_SATS).
  long want[MAX_SATS] = {0};
  int nwant = 0;
  int start = 0;
  while (start <= (int)ids.length() && nwant < MAX_SATS) {
    int end = ids.indexOf(',', start);
    if (end < 0) end = ids.length();
    long id = ids.substring(start, end).toInt();
    if (id > 0) want[nwant++] = id;
    start = end + 1;
  }

  bool anyOk = false;
  bool neverHere[MAX_SATS] = {false};
  int order[MAX_SATS], n = 0;
  for (int i = 0; i < nwant; i++) {
    SatState &s = sats[i];
    if (s.id != want[i] || s.visibleOnly != visibleOnly) {
      s.id = want[i];
      s.visibleOnly = visibleOnly;
      s.haveTle = false;
      s.havePass = false;
    }
    if (!s.haveTle || millis() - s.tleAt > TLE_REFRESH_MS) {
      if (WiFi.status() != WL_CONNECTED || !fetchTle(s)) {
        if (!s.haveTle) continue;  // keep using old orbit data if we have it
      }
    }
    // Some orbits never come high enough here (Hubble from Seattle): say so
    // instead of searching days of passes for nothing.
    if (fabs(settings.lat) > reachLatitude(s.line2, 10.0)) {
      neverHere[i] = true;
      anyOk = true;
      order[n++] = i;
      continue;
    }
    neverHere[i] = false;
    bool moved = s.siteLat != settings.lat || s.siteLon != settings.lon;
    if (!s.havePass || moved || jdToUnix(s.pass.jdstop) < now) {
      if (!findPass(s, now)) {
        feedError("Satellites: no pass found for %ld", s.id);
        continue;
      }
    }
    anyOk = true;
    order[n++] = i;
  }
  if (!anyOk && nwant) return false;

  // Soonest pass first; satellites that never rise here last.
  auto when = [&](int k) { return neverHere[k] ? 1e12 : sats[k].pass.jdstart; };
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && when(order[j]) < when(order[j - 1]); j--) {
      int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
  out.clear();
  for (int i = 0; i < n && i < MAX_CARDS; i++) {
    SatState &s = sats[order[i]];
    if (neverHere[order[i]]) neverCard(s, now, out.items[i]);
    else toCard(s, now, out.items[i]);
  }
  out.count = min(n, MAX_CARDS);
  out.total = n;
  out.ok = true;
  return true;
}

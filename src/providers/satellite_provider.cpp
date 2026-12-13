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

void skyPoint(double az, double el, int r, int rotDeg, int &x, int &y) {
  if (el < 0) el = 0;
  double d = r * (90.0 - el) / 90.0;  // zenith in the middle, horizon on the edge
  double a = (az + rotDeg) * M_PI / 180.0;
  x = (int)lround(r + d * sin(a));
  y = (int)lround(r - d * cos(a));
}

const char *compass(double az) {
  static const char *names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int i = (int)floor(fmod(az + 22.5 + 360.0, 360.0) / 45.0);
  return names[i % 8];
}

void formatCountdown(char *buf, size_t n, long secs, long when) {
  if (secs <= 30) {
    strlcpy(buf, "NOW", n);
  } else if (secs < 3600) {
    snprintf(buf, n, "%ld MIN", (secs + 59) / 60);
  } else if (secs < 10L * 3600) {
    snprintf(buf, n, "%ldH %02ld", secs / 3600, (secs % 3600) / 60);
  } else {
    time_t t = (time_t)when;
    struct tm lt;
    localtime_r(&t, &lt);
    int h12 = lt.tm_hour % 12 ? lt.tm_hour % 12 : 12;
    snprintf(buf, n, "%d:%02d%c", h12, lt.tm_min, lt.tm_hour < 12 ? 'A' : 'P');
  }
}

namespace {

constexpr int MAX_SATS = 3;
constexpr int TRACK_POINTS = 16;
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
    case 20580: return "HUBBLE";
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

void toCard(SatState &s, double now, Card &c) {
  c = Card();
  c.layout = LAYOUT_SKY;
  c.accentR = 120;
  c.accentG = 200;
  c.accentB = 255;
  c.hasAccent = true;
  strlcpy(c.title, shortName(s.id, s.name), sizeof(c.title));

  const passinfo &p = s.pass;
  double start = jdToUnix(p.jdstart), stop = jdToUnix(p.jdstop);
  bool up = now >= start && now <= stop;

  // The track across the sky, and where it is now during a pass.
  const int R = 14;
  c.mapN = TRACK_POINTS;
  c.mapW = c.mapH = 2 * R;
  for (int i = 0; i < TRACK_POINTS; i++) {
    double t = start + (stop - start) * i / (TRACK_POINTS - 1);
    s.sgp4.findsat((unsigned long)t);
    int x, y;
    skyPoint(s.sgp4.satAz, s.sgp4.satEl, R, settings.mapRotate, x, y);
    c.mapX[i] = x;
    c.mapY[i] = y;
  }
  if (up) {
    s.sgp4.findsat((unsigned long)now);
    int x, y;
    skyPoint(s.sgp4.satAz, s.sgp4.satEl, R, settings.mapRotate, x, y);
    c.mapHereX = x;
    c.mapHereY = y;
    strlcpy(c.subtitle, "NOW", sizeof(c.subtitle));
    snprintf(c.infoLeft, sizeof(c.infoLeft), "%s %d", compass(s.sgp4.satAz), (int)lround(s.sgp4.satEl));
    if (p.sight == lighted) snprintf(c.footer, sizeof(c.footer), "LOOK %s", compass(s.sgp4.satAz));
    else snprintf(c.footer, sizeof(c.footer), "SETS %s", compass(p.azstop));
  } else {
    formatCountdown(c.subtitle, sizeof(c.subtitle), (long)(start - now), (long)start);
    snprintf(c.infoLeft, sizeof(c.infoLeft), "%s>%s", compass(p.azstart), compass(p.azstop));
    snprintf(c.footer, sizeof(c.footer), "MAX %d", (int)lround(p.maxelevation));
  }

  // Interrupt shortly before a visible pass (and while it's up).
  if ((settings.interrupts & INTERRUPT_SATELLITE) && p.sight == lighted && start - now <= 180 && now <= stop) {
    c.priority = 2;
    snprintf(c.key, sizeof(c.key), "%ld@%ld", s.id, (long)(start / 60));
  }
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

  // Soonest pass first.
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && sats[order[j]].pass.jdstart < sats[order[j - 1]].pass.jdstart; j--) {
      int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
  out.clear();
  for (int i = 0; i < n && i < MAX_CARDS; i++) toCard(sats[order[i]], now, out.items[i]);
  out.count = min(n, MAX_CARDS);
  out.total = n;
  out.ok = true;
  return true;
}

#include "nyc_subway_provider.h"
#include "gtfsrt.h"
#include "nyc_stations.h"
#include "transit.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <math.h>

static const ProviderField FIELDS[] = {
  {"stops", "Stations",
   "Station IDs, comma-separated (e.g. <b>A27</b> for 42 St-Port Authority). Use the finder below.", ""},
  {"lines", "Only these lines (optional)", "e.g. <b>A,C</b>. Leave empty for every line at the station.", ""},
    TRANSIT_WALK_FIELD,
};

const ProviderField *NycSubwayProvider::fields(int &count) const {
  count = sizeof(FIELDS) / sizeof(FIELDS[0]);
  return FIELDS;
}

String NycSubwayProvider::settingsExtraHtml() const {
  // Station finder: calls /transit/nycsub/stations on the board.
  return F("<div class=hint style='margin-top:8px'>Find a station: "
           "<input id=nq placeholder='Name, e.g. Times Sq' style='margin:6px 0'>"
           "<button type=button class=inline onclick=\"nycFind(nq.value)\">Search</button> "
           "<button type=button class=inline onclick=\"nycFind('')\">Near my location</button>"
           "<div id=nres></div></div>"
           "<script>async function nycFind(q){const r=await fetch('/transit/nycsub/stations?q='+encodeURIComponent(q));"
           "const t=await r.text();nres.innerHTML=t.trim().split('\\n').filter(x=>x).map(l=>{const[id,n,d]=l.split('|');"
           "return `<div style='margin:4px 0'><b>${id}</b> ${n} <span style=color:#777>${d}</span> "
           "<a href=# style=color:#7af onclick=\"addStop('${id}');return false\">add</a></div>`}).join('')||'No match';}"
           "function addStop(id){const f=document.querySelector('[name=nycsub_stops]');"
           "const s=f.value.split(',').map(x=>x.trim()).filter(x=>x);if(!s.includes(id))s.push(id);f.value=s.join(',');}"
           "</script>");
}

void NycSubwayProvider::emptyDetail(char *buf, size_t n) const {
  strlcpy(buf, configured_ ? "NONE IN 30 MIN" : "SEE SETTINGS PAGE", n);
}

// ---------------------------------------------------------------------------
// Station lookups
// ---------------------------------------------------------------------------

static const NycStation *findStation(const char *id) {
  int lo = 0, hi = NYC_STATION_COUNT - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(NYC_STATIONS[mid].id, id);
    if (c == 0) return &NYC_STATIONS[mid];
    if (c < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

// Platform id "A27N" -> station "A27" (strip a trailing N/S).
static const NycStation *stationForStop(const char *stopId) {
  char id[8];
  strlcpy(id, stopId, sizeof(id));
  size_t len = strlen(id);
  if (len > 1 && (id[len - 1] == 'N' || id[len - 1] == 'S')) id[len - 1] = 0;
  return findStation(id);
}

static float distKm(double lat1, double lon1, double lat2, double lon2) {
  double x = radians(lon2 - lon1) * cos(radians((lat1 + lat2) / 2));
  double y = radians(lat2 - lat1);
  return (float)(sqrt(x * x + y * y) * 6371.0);
}

String nycStationSearch(const String &query, double lat, double lon, int max) {
  struct Hit { int i; float d; };
  Hit hits[12];
  int n = 0;
  max = constrain(max, 1, 12);
  String q = query;
  q.toLowerCase();
  for (int i = 0; i < NYC_STATION_COUNT; i++) {
    const NycStation &s = NYC_STATIONS[i];
    if (q.length()) {
      String name = s.name;
      name.toLowerCase();
      if (name.indexOf(q) < 0) continue;
    }
    float d = distKm(lat, lon, s.lat, s.lon);
    // keep the `max` nearest matches
    int pos = n;
    while (pos > 0 && hits[pos - 1].d > d) pos--;
    if (pos >= max) continue;
    for (int k = min(n, max - 1); k > pos; k--) hits[k] = hits[k - 1];
    hits[pos] = {i, d};
    if (n < max) n++;
  }
  String out;
  for (int k = 0; k < n; k++) {
    const NycStation &s = NYC_STATIONS[hits[k].i];
    out += String(s.id) + "|" + s.name + "|" + String(hits[k].d * 0.621371f, 1) + " mi\n";
  }
  return out;
}

// ---------------------------------------------------------------------------
// Feeds: which GTFS-rt feed carries which lines
// ---------------------------------------------------------------------------

enum Feed : uint8_t {
  F_NUM = 1 << 0,   // 1 2 3 4 5 6 7 S
  F_ACE = 1 << 1,   // A C E H, Rockaway shuttle
  F_BDFM = 1 << 2,  // B D F M, Franklin shuttle
  F_G = 1 << 3,
  F_JZ = 1 << 4,
  F_NQRW = 1 << 5,
  F_L = 1 << 6,
  F_SI = 1 << 7,    // Staten Island Railway
};

static const char *feedPath(int bit) {
  switch (bit) {
    case F_NUM: return "nyct%2Fgtfs";
    case F_ACE: return "nyct%2Fgtfs-ace";
    case F_BDFM: return "nyct%2Fgtfs-bdfm";
    case F_G: return "nyct%2Fgtfs-g";
    case F_JZ: return "nyct%2Fgtfs-jz";
    case F_NQRW: return "nyct%2Fgtfs-nqrw";
    case F_L: return "nyct%2Fgtfs-l";
    default: return "nyct%2Fgtfs-si";
  }
}

static uint8_t feedsForLine(const String &line) {
  String l = line;
  l.toUpperCase();
  if (l == "SI" || l == "SIR") return F_SI;
  char c = l.length() ? l[0] : 0;
  if (l == "FS" || l == "SF") return F_BDFM;
  if (l == "H" || l == "SR") return F_ACE;
  if ((c >= '1' && c <= '7') || l == "S" || l == "GS") return F_NUM;
  switch (c) {
    case 'A': case 'C': case 'E': return F_ACE;
    case 'B': case 'D': case 'F': case 'M': return F_BDFM;
    case 'G': return F_G;
    case 'J': case 'Z': return F_JZ;
    case 'N': case 'Q': case 'R': case 'W': return F_NQRW;
    case 'L': return F_L;
  }
  return 0;
}

// Without a line filter, guess the feeds from the station id's prefix. Stations
// shared by several lines can need more than one feed.
static uint8_t feedsForStation(const String &id) {
  char c = id.length() ? id[0] : 0;
  if (c >= '1' && c <= '9') return F_NUM;
  switch (c) {
    case 'A': return F_ACE | F_BDFM;
    case 'B': return F_BDFM;
    case 'D': return F_BDFM | F_NQRW;
    case 'E': return F_ACE;
    case 'F': return F_BDFM | F_G;
    case 'G': return F_G | F_ACE | F_BDFM | F_NQRW;
    case 'H': return F_ACE;
    case 'J': return F_JZ;
    case 'L': return F_L;
    case 'M': return F_BDFM | F_JZ;
    case 'N': case 'Q': case 'R': return F_NQRW;
    case 'S': return F_SI | F_BDFM;
  }
  return 0;
}

// Official line colors, used for the line name text.
static uint32_t lineColor(const char *route) {
  switch (route[0]) {
    case '1': case '2': case '3': return 0xEE352E;
    case '4': case '5': case '6': return 0x00933C;
    case '7': return 0xB933AD;
    case 'A': case 'C': case 'E': case 'H': return 0x0039A6;
    case 'B': case 'D': case 'F': case 'M': return 0xFF6319;
    case 'G': return 0x6CBE45;
    case 'J': case 'Z': return 0x996633;
    case 'L': return 0xA7A9AC;
    case 'N': case 'Q': case 'R': case 'W': return 0xFCCC0A;
    default: return 0x808183;  // shuttles, SIR
  }
}

// ---------------------------------------------------------------------------
// Fetch
// ---------------------------------------------------------------------------

namespace {

// Buffered reader over the HTTPS stream (one TLS read per 512 bytes, not per byte).
struct ClientSource : ByteSource {
  WiFiClient *c;
  uint32_t deadline;
  uint8_t buf[512];
  int len = 0, pos = 0;
  int read() override {
    if (pos < len) return buf[pos++];
    while (true) {
      int avail = c->available();
      if (avail > 0) {
        len = c->read(buf, min(avail, (int)sizeof(buf)));
        pos = 0;
        if (len > 0) return buf[pos++];
      }
      if (!c->connected()) return -1;
      if ((int32_t)(millis() - deadline) > 0) return -1;  // stalled
      delay(1);
    }
  }
};

constexpr int MAX_STATIONS = 8;

struct Ctx {
  char stations[MAX_STATIONS][8];  // station ids from settings, e.g. "A27"
  int nstations = 0;
  const String *lines;             // optional line filter
  ArrivalList *list;
  int64_t *times;                  // raw arrival time (unix s) per list entry
};

// Called for every stop in the feed (thousands per fetch), so keep it cheap.
bool matchStop(const char *stopId, void *p) {
  Ctx *ctx = (Ctx *)p;
  size_t len = strlen(stopId);
  if (len > 1 && (stopId[len - 1] == 'N' || stopId[len - 1] == 'S')) len--;
  for (int i = 0; i < ctx->nstations; i++)
    if (strlen(ctx->stations[i]) == len && strncmp(ctx->stations[i], stopId, len) == 0) return true;
  return false;
}

// What riders call the line: 6X/7X express -> 6/7, shuttles -> S.
void normalizeLine(const char *route, char *line, size_t n) {
  strlcpy(line, route, n);
  size_t rl = strlen(line);
  if (rl == 2 && line[1] == 'X') line[1] = 0;
  if (!strcmp(line, "GS") || !strcmp(line, "FS") || !strcmp(line, "H")) strlcpy(line, "S", n);
}

// Route shapes, learned from the feed itself: the trip through your station
// with the most stops left traces (nearly) the whole line. Kept across fetches.
struct ShapeEntry {
  char route[8];
  uint8_t stops;  // how many stations the shape was built from
  RouteShape shape;
};
constexpr int MAX_SHAPES = 8;
ShapeEntry shapes[MAX_SHAPES];
int nshapes = 0;

ShapeEntry *shapeFor(const char *line) {
  for (int i = 0; i < nshapes; i++)
    if (!strcmp(shapes[i].route, line)) return &shapes[i];
  return nullptr;
}

void learnShape(const char *route, const char (*stops)[8], int n, void *p) {
  char line[8];
  normalizeLine(route, line, sizeof(line));
  ShapeEntry *e = shapeFor(line);
  if (e && e->stops >= n) return;
  if (!e) {
    if (nshapes == MAX_SHAPES) return;
    e = &shapes[nshapes++];
    strlcpy(e->route, line, sizeof(e->route));
    e->stops = 0;
    e->shape.n = 0;
  }
  static float lat[GTFSRT_MAX_TRIP_STOPS], lon[GTFSRT_MAX_TRIP_STOPS];
  int m = 0;
  for (int i = 0; i < n; i++) {
    const NycStation *st = stationForStop(stops[i]);
    if (!st) continue;
    if (m && lat[m - 1] == st->lat && lon[m - 1] == st->lon) continue;
    lat[m] = st->lat;
    lon[m] = st->lon;
    m++;
  }
  if (m < 2 || m <= e->stops) return;
  simplifyShape(lat, lon, m, e->shape);
  e->stops = (uint8_t)min(m, 255);
}

void addArrival(const GtfsRtArrival &g, void *p) {
  Ctx *ctx = (Ctx *)p;
  char line[8];
  normalizeLine(g.route, line, sizeof(line));
  if (!routeAllowed(line, *ctx->lines)) return;

  Arrival *a = ctx->list->add();
  if (!a) return;
  memset(a, 0, sizeof(*a));
  strlcpy(a->route, line, sizeof(a->route));
  strlcpy(a->badge, line, sizeof(a->badge));
  a->stopsAway = g.stopsAway;
  const NycStation *dest = stationForStop(g.lastStop);
  copyClean(a->dest, sizeof(a->dest), dest ? dest->name : g.lastStop);
  if (dest) { a->destLat = dest->lat; a->destLon = dest->lon; }
  const NycStation *here = stationForStop(g.stopId);
  copyClean(a->stop, sizeof(a->stop), here ? here->name : g.stopId);
  if (here) { a->hereLat = here->lat; a->hereLon = here->lon; }
  a->realtime = true;
  a->color = lineColor(g.route);
  a->hasColor = true;
  ctx->times[ctx->list->count - 1] = g.time;  // minutes are filled in after decoding
}

// Service alerts from the MTA's subway alerts feed, for the lines on screen.
// It changes slowly and is large, so it's fetched every few minutes, not every poll.
struct AlertEntry {
  char line[8];
  char text[160];
};
constexpr int MAX_ALERTS = 8;
AlertEntry alerts[MAX_ALERTS];
int nalerts = 0;
uint32_t alertsFetchedAt = 0;
bool alertsEverFetched = false;
const uint32_t ALERT_REFRESH_MS = 5UL * 60 * 1000;

struct AlertCtx {
  const ArrivalList *list;
  AlertEntry fresh[MAX_ALERTS];
  int n = 0;
};

void addAlert(const GtfsRtAlert &a, void *p) {
  AlertCtx *ctx = (AlertCtx *)p;
  for (int r = 0; r < a.nroutes; r++) {
    char line[8];
    normalizeLine(a.routes[r], line, sizeof(line));
    bool onScreen = false;
    for (int i = 0; i < ctx->list->count && !onScreen; i++) onScreen = !strcmp(ctx->list->items[i].route, line);
    if (!onScreen) continue;
    bool have = false;  // first alert per line wins
    for (int i = 0; i < ctx->n; i++) have |= !strcmp(ctx->fresh[i].line, line);
    if (have || ctx->n == MAX_ALERTS) continue;
    strlcpy(ctx->fresh[ctx->n].line, line, sizeof(ctx->fresh[0].line));
    strlcpy(ctx->fresh[ctx->n].text, a.header, sizeof(ctx->fresh[0].text));
    ctx->n++;
  }
}

void refreshAlerts(const ArrivalList &list) {
  if (alertsEverFetched && millis() - alertsFetchedAt < ALERT_REFRESH_MS) return;
  alertsFetchedAt = millis();
  alertsEverFetched = true;
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(15000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, "https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/camsys%2Fsubway-alerts")) return;
  int code = http.GET();
  if (code != 200) {
    feedError("NYC subway: HTTP %d for alerts", code);
    http.end();
    return;
  }
  ClientSource src;
  src.c = http.getStreamPtr();
  src.deadline = millis() + 25000;
  static AlertCtx ctx;  // static: ~1.3 KB
  ctx.list = &list;
  ctx.n = 0;
  bool ok = gtfsrtDecodeAlerts(src, addAlert, &ctx);
  http.end();
  if (!ok) {
    feedError("NYC subway: alerts feed cut off");
    return;  // keep the previous alerts
  }
  memcpy(alerts, ctx.fresh, sizeof(alerts));
  nalerts = ctx.n;
}

}  // namespace

bool NycSubwayProvider::fetch(CardList &out) {
  String stops = providerSetting(NYC_SUBWAY_ID, "stops");
  String lines = providerSetting(NYC_SUBWAY_ID, "lines");
  stops.trim();
  configured_ = stops.length() > 0;
  if (!configured_) {
    out.clear();
    out.ok = true;
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) return false;

  uint8_t feeds = 0;
  bool anyLine = false;
  forEachItem(lines, [&](const String &l) {
    anyLine = true;
    feeds |= feedsForLine(l);
  });
  if (!anyLine) forEachItem(stops, [&](const String &s) { feeds |= feedsForStation(s); });

  static ArrivalList list;             // static: keeps ~5 KB off the task stack
  static int64_t times[MAX_ARRIVALS];
  list.count = 0;
  bool anyOk = false;

  for (int bit = 1; bit <= 0x80; bit <<= 1) {
    if (!(feeds & bit)) continue;
    String url = String("https://api-endpoint.mta.info/Dataservice/mtagtfsfeeds/") + feedPath(bit);

    WiFiClientSecure client;
    client.setInsecure();  // public data; avoids hard-coding CA certificates
    HTTPClient http;
    http.useHTTP10(true);  // plain byte stream, no chunked encoding
    http.setTimeout(15000);
    http.setUserAgent("Overhead/1.0");
    if (!http.begin(client, url)) continue;
    int code = http.GET();
    if (code != 200) {
      feedError("NYC subway: HTTP %d for %s", code, feedPath(bit));
      http.end();
      continue;
    }

    ClientSource src;
    src.c = http.getStreamPtr();
    src.deadline = millis() + 20000;
    Ctx ctx;
    forEachItem(stops, [&](const String &id) {
      if (ctx.nstations < MAX_STATIONS) {
        String up = id;
        up.toUpperCase();
        strlcpy(ctx.stations[ctx.nstations++], up.c_str(), 8);
      }
    });
    ctx.lines = &lines;
    ctx.list = &list;
    ctx.times = times;
    int before = list.count;
    uint64_t headerTime = 0;
    bool ok = gtfsrtDecode(src, matchStop, addArrival, &ctx, headerTime, learnShape);
    http.end();
    if (!ok) feedError("NYC subway: %s feed cut off", feedPath(bit));

    // Minutes are relative to the feed's own timestamp, so no clock is needed.
    for (int i = before; i < list.count; i++)
      list.items[i].minutes = headerTime ? (int32_t)((times[i] - (int64_t)headerTime) / 60) : 9999;
    anyOk |= headerTime != 0;
  }

  if (!anyOk) return false;
  refreshAlerts(list);
  // Shapes are looked up after decoding: a later trip may have improved one.
  for (int i = 0; i < list.count; i++) {
    ShapeEntry *e = shapeFor(list.items[i].route);
    list.items[i].shape = e ? &e->shape : nullptr;
    list.items[i].alert = nullptr;
    for (int k = 0; k < nalerts; k++)
      if (!strcmp(alerts[k].line, list.items[i].route)) list.items[i].alert = alerts[k].text;
  }
  // Line filter already applied while decoding.
  buildTransitCards(list, String(), transitWalkMinutes(NYC_SUBWAY_ID), 30, out);
  return true;
}

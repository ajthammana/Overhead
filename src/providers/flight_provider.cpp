#include "flight_provider.h"
#include "../flights.h"
#include "../settings.h"
#include "../config.h"
#include "../logos.h"
#include <math.h>

uint32_t FlightProvider::pollIntervalMs() const { return FLIGHT_POLL_MS; }

void FlightProvider::emptyDetail(char *buf, size_t n) const {
  char unit[4];
  strlcpy(unit, distUnit(), sizeof(unit));
  for (char *u = unit; *u; u++) *u = toupper(*u);
  snprintf(buf, n, "NONE IN %ld%s", (long)lround(kmToUser(settings.radiusKm)), unit);
}

struct AirlineColor { const char *icao; uint8_t r, g, b; };
static const AirlineColor AIRLINE_COLORS[] = {
  {"UAL", 40, 110, 255},  // United
  {"ASA", 0, 170, 190},   // Alaska
  {"QXE", 0, 170, 190},   // Horizon (Alaska)
  {"DAL", 230, 40, 50},   // Delta
  {"AAL", 190, 200, 210}, // American
  {"SWA", 255, 170, 0},   // Southwest
  {"JBU", 60, 120, 255},  // JetBlue
  {"SKW", 120, 170, 255}, // SkyWest
  {"FDX", 150, 60, 220},  // FedEx
  {"UPS", 200, 140, 40},  // UPS
  {"ACA", 230, 40, 40},   // Air Canada
  {"WJA", 0, 160, 170},   // WestJet
  {"FFT", 40, 200, 90},   // Frontier
  {"NKS", 255, 220, 0},   // Spirit
};


// Operators that fly under another airline's brand: show the brand's logo.
struct LogoAlias { const char *icao, *logo; };
static const LogoAlias LOGO_ALIASES[] = {
  {"QXE", "ASA"},  // Horizon flies as Alaska
};

static void formatAlt(char *buf, size_t n, int32_t ft) {
  if (settings.units == UNITS_METRIC) snprintf(buf, n, "%ldM", (long)lround(ft * 0.3048));
  else snprintf(buf, n, "%ldFT", (long)ft);
}

static void formatSpeed(char *buf, size_t n, float kt) {
  switch (settings.units) {
    case UNITS_AVIATION: snprintf(buf, n, "%dKT", (int)lround(kt)); break;
    case UNITS_METRIC:   snprintf(buf, n, "%dKMH", (int)lround(kt * 1.852)); break;
    default:             snprintf(buf, n, "%dMPH", (int)lround(kt * 1.15078)); break;
  }
}

static void formatDist(char *buf, size_t n, float km) {
  float v = km;
  const char *unit = "KM";
  if (settings.units == UNITS_IMPERIAL) { v = km * 0.621371f; unit = "MI"; }
  else if (settings.units == UNITS_AVIATION) { v = km / 1.852f; unit = "NM"; }
  snprintf(buf, n, v < 10 ? "%.1f%s" : "%.0f%s", v, unit);
}

// Aircraft worth stopping for (ICAO type codes).
static const char *const RARE_TYPES[] = {
  "A388",                          // A380
  "B741", "B742", "B743", "B744", "B748", "B74S",  // 747s
  "A124", "A225", "AN22",          // Antonov giants
  "C5M", "C17", "B52", "B1", "B2", "E3TF", "E6",  // big military
  "CONC", "A3ST", "A337", "BLCF",  // Concorde (one can hope), Belugas, Dreamlifter
  "U2", "SR71",
};

int flightPriority(const Flight &f, char *why, size_t n) {
  why[0] = 0;
  if ((settings.interrupts & INTERRUPT_RARE) &&
      (!strcmp(f.squawk, "7700") || !strcmp(f.squawk, "7600") || !strcmp(f.squawk, "7500"))) {
    snprintf(why, n, "SQUAWK %s", f.squawk);
    return 3;
  }
  if (settings.interrupts & INTERRUPT_RARE)
    for (const char *t : RARE_TYPES)
      if (!strcmp(f.type, t)) return 2;
  // Almost straight overhead: within ~1.5 km and low enough to see and hear.
  if ((settings.interrupts & INTERRUPT_OVERHEAD) && f.distKm < 1.5f && f.altFt > 0 && f.altFt < 15000) return 1;
  return 0;
}

static void toCard(const Flight &f, Card &c) {
  c = Card();

  char prefix[4];
  int prefixLen = airlineIcao(f.callsign, prefix);
  if (prefixLen) {
    strlcpy(c.logo, prefix, sizeof(c.logo));
    for (const auto &al : LOGO_ALIASES)
      if (strcmp(prefix, al.icao) == 0) strlcpy(c.logo, al.logo, sizeof(c.logo));
    for (const auto &a : AIRLINE_COLORS) {
      if (strcmp(prefix, a.icao) == 0) { c.accentR = a.r; c.accentG = a.g; c.accentB = a.b; c.hasAccent = true; }
    }
  } else {
    // Callsign is a registration (N123AB): private / general aviation.
    strlcpy(c.logo, LOGO_GENERIC_PLANE, sizeof(c.logo));
  }

  strlcpy(c.title, f.callsign, sizeof(c.title));
  if (prefixLen) strlcpy(c.shortTitle, f.callsign + prefixLen, sizeof(c.shortTitle));

  if (f.origin[0] && f.dest[0]) {
    snprintf(c.subtitle, sizeof(c.subtitle), "%s>%s", f.origin, f.dest);
  } else {
    strlcpy(c.subtitle, f.reg[0] ? f.reg : "--", sizeof(c.subtitle));
    c.subtitleDim = true;
  }

  strlcpy(c.infoLeft, f.type[0] ? f.type : "?", sizeof(c.infoLeft));
  formatDist(c.infoRight, sizeof(c.infoRight), f.distKm);

  char alt[12], spd[12];
  formatAlt(alt, sizeof(alt), f.altFt);
  formatSpeed(spd, sizeof(spd), f.gsKt);
  snprintf(c.footer, sizeof(c.footer), "%s %s", alt, spd);

  c.trend = f.vrateFpm > 300 ? 1 : (f.vrateFpm < -300 ? -1 : 0);

  char why[16];
  c.priority = flightPriority(f, why, sizeof(why));
  if (c.priority) {
    strlcpy(c.key, f.callsign, sizeof(c.key));
    if (why[0]) strlcpy(c.footer, why, sizeof(c.footer));  // say why it's on screen
  }
}

bool FlightProvider::fetch(CardList &out) {
  FlightList flights;
  if (!fetchFlights(flights)) return false;
  resolveRoutes(flights, ROUTE_LOOKUPS_PER_FETCH);

  out.clear();
  int shown = 0;
  for (int i = 0; i < flights.count && shown < MAX_CARDS; i++) {
    const Flight &f = flights.items[i];
    if (settings.flightFilter == FILTER_WITH_ROUTE && !(f.origin[0] && f.dest[0])) continue;
    toCard(f, out.items[shown++]);
  }
  out.count = shown;
  out.total = flights.totalInRange;
  out.ok = true;
  return true;
}

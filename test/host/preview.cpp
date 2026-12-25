// Renders sample screens with the real display code (display.cpp + Adafruit GFX)
// into one image, so layout changes can be checked without a panel:
//   preview out.ppm
// Built a second time with -DPANEL_HEIGHT=64 for the 64x64 panel (preview64).
#include "display.h"
#include "settings.h"
#include "providers/transit.h"
#include "providers/nyc_stations.h"
#include "providers/satellite_provider.h"
#include <cstdio>
#include <vector>

extern std::vector<uint16_t> g_frame;
extern int g_w, g_h;
static std::vector<std::vector<uint16_t>> frames;
static void grab() { frames.push_back(g_frame); }

static RouteShape shapeFromStations(char prefix) {
  std::vector<float> la, lo;
  for (int i = 0; i < NYC_STATION_COUNT; i++)
    if (NYC_STATIONS[i].id[0] == prefix) {
      la.push_back(NYC_STATIONS[i].lat);
      lo.push_back(NYC_STATIONS[i].lon);
    }
  RouteShape s;
  simplifyShape(la.data(), lo.data(), (int)la.size(), s);
  return s;
}

static void add(ArrivalList &l, const char *route, const char *dest, const char *stop, int m, uint32_t color,
                int stops, const RouteShape *shape, const char *alert = nullptr) {
  Arrival *a = l.add();
  memset(a, 0, sizeof(*a));
  strcpy(a->route, route);
  strcpy(a->dest, dest);
  strcpy(a->stop, stop);
  a->minutes = m;
  a->color = color;
  a->hasColor = true;
  a->stopsAway = stops;
  a->shape = shape;
  a->hereLat = 40.7573f;
  a->hereLon = -73.9897f;
  a->alert = alert;
  if (!strncmp(dest, "Astoria", 7)) a->destLat = 40.7750f, a->destLon = -73.9120f;
  if (!strncmp(dest, "Inwood", 6)) a->destLat = 40.8681f, a->destLon = -73.9199f;
}

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : "preview.ppm";
  settingsLoad();
  displayBegin();

  static RouteShape shA = shapeFromStations('A'), shN = shapeFromStations('R');
  static ArrivalList l;
  add(l, "A", "Inwood-207 St", "42 St-Port Authority", 3, 0x0039A6, 1, &shA);
  add(l, "A", "Inwood-207 St", "42 St-Port Authority", 9, 0x0039A6, 4, &shA);
  add(l, "A", "Inwood-207 St", "42 St-Port Authority", 17, 0x0039A6, 9, &shA);
  add(l, "N", "Astoria-Ditmars Blvd", "Times Sq-42 St", 0, 0xFCCC0A, 0, &shN,
      "[N] trains are delayed while we address a signal problem at 57 St-7 Av");
  add(l, "N", "Astoria-Ditmars Blvd", "Times Sq-42 St", 6, 0xFCCC0A, 3, &shN);
  add(l, "E Line", "Aurora Village", "3rd Ave & Pine St", 5, 0xE51937, -1, nullptr);
  // A twisty Seattle bus (roughly the 8: Seattle Center, Capitol Hill, Rainier
  // Valley), with two buses reported and one guessed.
  static const float B8[][2] = {{47.6205f, -122.3493f}, {47.6190f, -122.3380f}, {47.6188f, -122.3270f},
                                {47.6195f, -122.3205f}, {47.6150f, -122.3125f}, {47.6080f, -122.3055f},
                                {47.5990f, -122.2990f}, {47.5900f, -122.2985f}, {47.5800f, -122.2960f},
                                {47.5700f, -122.2900f}, {47.5610f, -122.2870f}};
  static RouteShape sh8;
  {
    float la[11], lo[11];
    for (int i = 0; i < 11; i++) la[i] = B8[i][0], lo[i] = B8[i][1];
    simplifyShape(la, lo, 11, sh8);
  }
  for (int k = 0; k < 3; k++) {
    add(l, "8", "Mount Baker", "E John St & Broadway", 4 + k * 9, 0x00A0DF, -1, &sh8);
    Arrival &a = l.items[l.count - 1];
    a.hereLat = 47.6195f, a.hereLon = -122.3205f;
    if (k == 0) a.vLat = 47.6189f, a.vLon = -122.3300f;
    if (k == 1) a.vLat = 47.6200f, a.vLon = -122.3470f;
  }
  static CardList cards;
  buildTransitCards(l, String(), 0, 60, cards);

  for (int i = 0; i < cards.count; i++) {
    displaySetScroll(-1);
    displayCards(&cards.items[i], 1, i, cards.count);
    grab();
  }
  // The N card's alert part-way through its scroll.
  for (int i = 0; i < cards.count; i++)
    if (cards.items[i].alert[0]) {
      displaySetScroll(90);
      displayCards(&cards.items[i], 1, i, cards.count);
      grab();
    }
  displaySetScroll(-1);

  Card f;
  strcpy(f.logo, "_GA");
  strcpy(f.title, "N55AB");
  strcpy(f.subtitle, "BFI>PAE");
  strcpy(f.infoLeft, "C172");
  strcpy(f.infoRight, "2.1MI");
  strcpy(f.footer, "2500FT 98MPH");
  f.trend = 1;
  displayCards(&f, 1, 0, 1);
  grab();
  // The same plane as an interrupt (border blinks on the panel).
  strcpy(f.footer, "SQUAWK 7700");
  displaySetHighlight(true);
  displayCards(&f, 1, 0, 1);
  displaySetHighlight(false);
  grab();

  // Clock + weather.
  Card w;
  w.layout = LAYOUT_CLOCK;
  w.icon = ICON_RAIN;
  strcpy(w.subtitle, "48");
  strcpy(w.infoLeft, "LT RAIN");
  strcpy(w.footer, "DRY IN 45 MIN");
  displayCards(&w, 1, 0, 1);
  grab();
  w.icon = ICON_SUN;
  strcpy(w.subtitle, "61");
  strcpy(w.infoLeft, "CLEAR");
  strcpy(w.footer, "MOUNTAIN IS OUT");
  displayCards(&w, 1, 0, 1);
  grab();

  // A satellite going round the globe (an ISS-like 51.6 degree orbit, Seattle).
  Card s;
  s.layout = LAYOUT_SKY;
  s.accentR = 120, s.accentG = 200, s.accentB = 255;
  strcpy(s.title, "ISS");
  strcpy(s.subtitle, "12H40");
  strcpy(s.infoLeft, "TO VIEW");
  strcpy(s.footer, "NW>SE");
  s.mapN = 24;
  s.mapW = s.mapH = 29;
  s.orbitPeriod = 5560;
  s.orbitViewLon = -180 + ORBIT_VIEW_FROM_NODE;
  s.orbitT0 = (uint32_t)time(nullptr) - 5560 / 5;
  for (int i = 0; i < 24; i++) {
    double th = 2 * M_PI * i / 24, inc = 51.6 * M_PI / 180;
    double lat = asin(sin(inc) * sin(th)) * 180 / M_PI;
    double lon = atan2(cos(inc) * sin(th), cos(th)) * 180 / M_PI - 180;  // crosses northbound at 180
    int x, y;
    bool behind;
    orbitPoint(lat, lon, ORBIT_VIEW_LAT, -180 + ORBIT_VIEW_FROM_NODE, x, y, behind);
    s.mapX[i] = x;
    s.mapY[i] = y;
    if (behind) s.orbitBehind |= 1UL << i;
  }
  displayCards(&s, 1, 0, 1);
  grab();

  // Citi Bike and a ferry use the default layout.
  Card b;
  b.accentR = 0, b.accentG = 150, b.accentB = 255;
  b.hasAccent = true;
  strcpy(b.title, "W 52 ST");
  strcpy(b.subtitle, "7 BIKES");
  strcpy(b.infoLeft, "3 EBIKES");
  strcpy(b.infoRight, "12 DOCKS");
  strcpy(b.footer, "CITI BIKE");
  displayCards(&b, 1, 0, 1);
  grab();
  Card fe;
  fe.accentR = 60, fe.accentG = 200, fe.accentB = 120;
  fe.hasAccent = true;
  strcpy(fe.title, "SEA>BAI");
  strcpy(fe.subtitle, "18 MIN");
  strcpy(fe.infoLeft, "WENATCHEE");
  strcpy(fe.infoRight, "1:25P");
  strcpy(fe.footer, "THEN 2:20P 3:10P");
  displayCards(&fe, 1, 0, 1);
  grab();
  displayQR("192.168.86.189");
  grab();
  displayEmpty("No", "arrivals", "NONE IN 30 MIN", true);
  grab();
#if defined(PANEL_HEIGHT) && PANEL_HEIGHT == 64
  // A 64x64 panel shows two cards stacked.
  displayCards(cards.items, 2, 0, 2);
  grab();
  displayCards(&cards.items[2], 2, 1, 2);
  grab();
#endif

  // Lay the frames out two per row as LEDs: 6x6 dots with a 2 px gap.
  const int S = 8, GAP = 16, COLS = 2;
  int rows = (frames.size() + COLS - 1) / COLS;
  int W = COLS * g_w * S + (COLS + 1) * GAP, H = rows * g_h * S + (rows + 1) * GAP;
  std::vector<uint8_t> img(W * H * 3, 24);
  for (size_t k = 0; k < frames.size(); k++) {
    int ox = GAP + (k % COLS) * (g_w * S + GAP), oy = GAP + (k / COLS) * (g_h * S + GAP);
    for (int y = 0; y < g_h; y++)
      for (int x = 0; x < g_w; x++) {
        uint16_t v = frames[k][y * g_w + x];
        uint8_t r = (v >> 11) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
        if (!v) r = g = b = 40;  // unlit LED
        for (int dy = 1; dy < S - 1; dy++)
          for (int dx = 1; dx < S - 1; dx++) {
            uint8_t *p = &img[((oy + y * S + dy) * W + ox + x * S + dx) * 3];
            p[0] = r, p[1] = g, p[2] = b;
          }
      }
  }
  FILE *fp = fopen(out, "wb");
  fprintf(fp, "P6 %d %d 255\n", W, H);
  fwrite(img.data(), 1, img.size(), fp);
  fclose(fp);
  printf("preview: %zu screens -> %s\n", frames.size(), out);
  return 0;
}

// Renders sample screens with the real display code (display.cpp + Adafruit GFX)
// into one image, so layout changes can be checked without a panel:
//   preview out.ppm
#include "display.h"
#include "settings.h"
#include "providers/transit.h"
#include "providers/nyc_stations.h"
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
  displayQR("192.168.86.189");
  grab();
  displayEmpty("No", "arrivals", "NONE IN 30 MIN", true);
  grab();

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

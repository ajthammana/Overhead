#include "display.h"
#include "providers/transit.h"
#include "config.h"
#include "settings.h"
#include "logos.h"
#include "qr.h"
#include "earth_mask.h"
#include "providers/satellite_provider.h"
#include <time.h>
#include <Fonts/TomThumb.h>

// Layout per 64x32 panel (logo optional; text shifts right when one is present).
// With several panels chained side by side, each panel shows its own card.
//   y 0-15  [16x16 logo] title (accent) / subtitle            page dots at x=63
//   y 17-22 small: infoLeft .............. infoRight
//   y 25-30 small: footer                 trend arrow

static MatrixPanel_I2S_DMA *dma = nullptr;
static int panels = 1;            // panels chained left to right (Display settings)
static int W = PANEL_WIDTH;       // total width in pixels
static const int X0 = 1;  // left margin: shifts left-aligned content 1 px right
static int scrollPx = -1;  // service alert scroll position, -1 = not scrolling
static bool highlight = false;  // interrupt: border around the card

// All drawing goes through this: a 64x32 window ("slot") onto the panel, so
// every layout is written for 64x32 and a 64x64 panel shows two slots stacked.
// Drawing outside the slot's 32 rows is clipped.
class SlotGFX : public Adafruit_GFX {
 public:
  SlotGFX() : Adafruit_GFX(PANEL_WIDTH * MAX_PANELS, SLOT_HEIGHT) {}
  MatrixPanel_I2S_DMA *panel = nullptr;
  int dy = 0;  // panel row of the slot's top
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (y >= 0 && y < SLOT_HEIGHT) panel->drawPixel(x, y + dy, c);
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override {
    if (y >= 0 && y < SLOT_HEIGHT) panel->drawFastHLine(x, y + dy, w, c);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { fillRect(x, y, 1, h, c); }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    if (h < 0) y += h + 1, h = -h;
    if (y < 0) h += y, y = 0;
    if (y + h > SLOT_HEIGHT) h = SLOT_HEIGHT - y;
    if (h > 0 && w > 0) panel->fillRect(x, y + dy, w, h, c);
  }
  void fillScreen(uint16_t c) override { panel->fillRect(0, dy, width(), SLOT_HEIGHT, c); }
};
static SlotGFX slot;
static Adafruit_GFX *gfx = &slot;
static const int ROWS = PANEL_HEIGHT / SLOT_HEIGHT;  // slots stacked on each panel

// Single full-screen messages (setup, QR, "no arrivals") sit in the middle slot.
static void useCenter() { slot.dy = (PANEL_HEIGHT - SLOT_HEIGHT) / 2; }

static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return dma->color565(r, g, b); }

// A 0xRRGGBB setting, optionally scaled down (for the contrast setting).
static uint16_t hex(uint32_t c, float scale = 1.0f) {
  return rgb((uint8_t)(((c >> 16) & 0xFF) * scale), (uint8_t)(((c >> 8) & 0xFF) * scale),
             (uint8_t)((c & 0xFF) * scale));
}

// Contrast 0..100 dims the small secondary lines down to 40% of their color.
static float secondaryScale() { return 1.0f - 0.6f * settings.contrast / 100.0f; }

static void bigText(int x, int y, const char *s, uint16_t color) {
  gfx->setFont(nullptr);  // built-in 5x7 font, cursor = top-left
  gfx->setTextSize(1);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(s);
}

// TomThumb: 3x5 glyphs, 4px advance, cursor = baseline.
static void smallText(int x, int baseline, const char *s, uint16_t color) {
  gfx->setFont(&TomThumb);
  gfx->setTextColor(color);
  gfx->setCursor(x, baseline);
  gfx->print(s);
}

static int smallWidth(const char *s) { return (int)strlen(s) * 4; }

static void flip() { dma->flipDMABuffer(); }

void displayBegin() {
  HUB75_I2S_CFG::i2s_pins pins = {PIN_R1, PIN_G1, PIN_B1, PIN_R2, PIN_G2, PIN_B2,
                                  PIN_A,  PIN_B,  PIN_C,  PIN_D,  PIN_E,
                                  PIN_LAT, PIN_OE, PIN_CLK};
  panels = constrain((int)settings.panelCount, 1, MAX_PANELS);
  W = PANEL_WIDTH * panels;
  HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, panels, pins);
  cfg.driver = PANEL_DRIVER;
  cfg.clkphase = PANEL_CLKPHASE;
  cfg.setPixelColorDepthBits(PANEL_COLOR_DEPTH);
  cfg.double_buff = true;  // draw off-screen, then flip: no flicker on redraw

  dma = new MatrixPanel_I2S_DMA(cfg);
  slot.panel = dma;
  if (!dma->begin()) {
    Serial.println("[display] begin() failed - check pins in config.h");
  }
  gfx->setTextWrap(false);
  dma->setBrightness8(settings.brightness);
  dma->clearScreen();
  flip();
  dma->clearScreen();
}

int displayPanels() { return panels * ROWS; }

void displaySetBrightness(uint8_t b) {
  if (dma) dma->setBrightness8(b);
}

void displayMessage(const char *title, const char *l1, const char *l2, const char *l3) {
  if (!dma) return;
  dma->clearScreen();
  useCenter();
  bigText(0, 0, title, rgb(0, 200, 255));
  const char *lines[] = {l1, l2, l3};
  for (int i = 0; i < 3; i++)
    if (lines[i]) smallText(0, 15 + i * 7, lines[i], rgb(200, 200, 200));
  flip();
}

static void drawTrend(int8_t trend, int right) {
  const int cx = right - 4;
  if (trend == 1) {
    gfx->fillTriangle(cx, 25, cx - 3, 30, cx + 3, 30, rgb(0, 220, 80));
  } else if (trend == -1) {
    gfx->fillTriangle(cx - 3, 25, cx + 3, 25, cx, 30, rgb(255, 140, 0));
  } else if (trend == 0) {
    gfx->drawFastHLine(cx - 2, 28, 5, rgb(120, 120, 120));
  }
}

// Built-in top-down plane icon for private/GA flights (no airline logo).
static const uint16_t PLANE_ICON[16] = {
  0b0000000110000000,
  0b0000000110000000,
  0b0000000110000000,
  0b0000001111000000,
  0b0000011111100000,
  0b0001111111111000,
  0b0111111111111110,
  0b1111111111111111,
  0b0000001111000000,
  0b0000000110000000,
  0b0000000110000000,
  0b0000000110000000,
  0b0000011111100000,
  0b0000111111110000,
  0b0000000000000000,
  0b0000000000000000,
};

static void drawGenericPlane(int x0) {
  uint16_t color = rgb(190, 190, 200);
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++)
      if (PLANE_ICON[y] & (0x8000 >> x)) gfx->drawPixel(x0 + x, y + 1, color);
}

static void drawPixels(int x0, int y0, const uint16_t *px, int w, int h) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      gfx->drawPixel(x0 + x, y0 + y, px[y * w + x]);
}

static void drawPageDots(int index, int count) {
  if (count <= 1) return;
  for (int i = 0; i < count; i++)
    gfx->drawFastVLine(W - 1, 1 + i * 3, 2, i == index ? rgb(255, 255, 255) : rgb(50, 50, 50));
}

static void drawBottom(const Card &c, int infoBaseline, int x0) {
  float k = secondaryScale();
  int right = x0 + PANEL_WIDTH;
  smallText(x0 + X0, infoBaseline, c.infoLeft, hex(settings.colInfo, k));
  // +1: each small glyph ends in a blank column, so this lands flush with the edge.
  smallText(right - smallWidth(c.infoRight) + 1, infoBaseline, c.infoRight, hex(settings.colDist, k));
  smallText(x0 + X0, 30, c.footer, hex(settings.colFooter, k));
  drawTrend(c.trend, right);
}

// ---------------------------------------------------------------------------
// Transit layout: line badge, destination, minutes, and a strip of the stations
// leading up to yours with the next vehicles on it.
// ---------------------------------------------------------------------------

// Black text on light line colors (yellow N/Q/R/W), white on everything else.
static uint16_t badgeTextColor(uint8_t r, uint8_t g, uint8_t b) {
  int lum = (r * 299 + g * 587 + b * 114) / 1000;
  return lum > 150 ? rgb(0, 0, 0) : rgb(255, 255, 255);
}

static void drawStrip(const Card &c, int x0, uint8_t r, uint8_t g, uint8_t b) {
  const int y = 28;            // track row
  const int spacing = 7;       // pixels between stations
  const int stations = 8;      // stations shown, including yours
  const int home = x0 + PANEL_WIDTH - 5;  // your station, near the right edge
  uint16_t line = rgb(r, g, b);
  uint16_t lineDim = rgb(r / 4, g / 4, b / 4);

  gfx->drawFastHLine(x0 + 1, y, home - x0 - 1, lineDim);  // track
  for (int i = 1; i < stations; i++)                         // stations before yours
    gfx->drawFastVLine(home - i * spacing, y - 1, 3, rgb(110, 110, 110));
  gfx->drawRect(home - 1, y - 2, 3, 5, rgb(255, 255, 255));  // your station

  // Vehicles, furthest first so the next one is drawn on top. A vehicle with
  // k stops still to make before yours is between station k+1 and station k.
  for (int i = 2; i >= 0; i--) {
    int s = c.strip[i];
    if (s < 0) continue;
    uint16_t col = i == 0 ? rgb(255, 255, 255) : line;
    if (c.stripApprox) col = i == 0 ? rgb(150, 150, 150) : rgb(r / 2, g / 2, b / 2);  // estimated
    if (s >= stations - 1) {
      // Further out than the strip shows: arrow at the left edge.
      gfx->fillTriangle(x0 + 1, y, x0 + 4, y - 2, x0 + 4, y + 2, col);
      continue;
    }
    int vx = home - s * spacing - spacing / 2;
    gfx->fillRect(vx - 1, y - 1, 3, 3, col);
  }
}

// Draws the card's route map scaled into the box [bx0..bx1] x [by0..by1].
static void drawMiniMap(const Card &c, int bx0, int by0, int bx1, int by1, uint8_t r, uint8_t g, uint8_t b) {
  int bw = bx1 - bx0, bh = by1 - by0;  // usable span in pixels
  if (bw < 6 || bh < 4) return;
  float sx = c.mapW ? (float)bw / c.mapW : 1e9f, sy = c.mapH ? (float)bh / c.mapH : 1e9f;
  float k = min(sx, sy);
  if (k > 1e8f) return;
  // Center it in the box.
  int ox = bx0 + (int)((bw - c.mapW * k) / 2 + 0.5f);
  int oy = by0 + (int)((bh - c.mapH * k) / 2 + 0.5f);
  auto px = [&](int v) { return ox + (int)(v * k + 0.5f); };
  auto py = [&](int v) { return oy + (int)(v * k + 0.5f); };
  uint16_t col = rgb(r, g, b);
  for (int i = 0; i + 1 < c.mapN; i++)
    gfx->drawLine(px(c.mapX[i]), py(c.mapY[i]), px(c.mapX[i + 1]), py(c.mapY[i + 1]), col);
  if (c.mapHereX >= 0) gfx->drawPixel(px(c.mapHereX), py(c.mapHereY), rgb(255, 255, 255));
}

// LAYOUT_ROUTE: the whole route on the left with its two ends in red and blue,
// your stop as a white box and the next vehicles as dots in the color of the end
// they're heading to; the line, next arrival, destination and later times on
// the right.
static void drawRouteAt(const Card &c, int x0) {
  uint8_t r = c.accentR, g = c.accentG, b = c.accentB;
  if (!c.hasAccent) {
    r = (settings.colTitle >> 16) & 0xFF;
    g = (settings.colTitle >> 8) & 0xFF;
    b = settings.colTitle & 0xFF;
  }
  const int mx0 = x0 + 1, my0 = 1, mw = 25, mh = 29;  // map box
  const int tx = x0 + 28;                             // text column, 36 px wide
  float k = secondaryScale();

  // Badge and destination, the next arrival, your stop, the later times.
  int len = strlen(c.badge);
  int bw = len * 6 + 3;
  gfx->fillRoundRect(tx, 0, bw, 9, 2, rgb(r, g, b));
  bigText(tx + 2, 1, c.badge, badgeTextColor(r, g, b));
  char dest[sizeof(c.title)];
  fitWords(dest, sizeof(dest), c.title, (x0 + PANEL_WIDTH - (tx + bw + 2) + 1) / 4);
  for (char *p = dest; *p; p++) *p = toupper((unsigned char)*p);
  smallText(tx + bw + 2, 7, dest, hex(settings.colRoute, k));
  bigText(tx, 11, c.subtitle, hex(settings.colInfo));
  int room = (x0 + PANEL_WIDTH - tx + 1) / 4;
  if (c.alert[0] && scrollPx >= 0) {
    smallText(x0 + PANEL_WIDTH - scrollPx, 24, c.alert, rgb(255, 170, 0));
  } else {
    char stop[sizeof(c.infoLeft)];
    fitWords(stop, sizeof(stop), c.infoLeft, room);
    smallText(tx, 24, stop, hex(settings.colFooter, k));
  }
  if (c.infoRight[0]) {
    char later[24];
    snprintf(later, sizeof(later), "THEN %s", c.infoRight);
    if ((int)strlen(later) > room) strlcpy(later, c.infoRight, sizeof(later));
    smallText(tx, 30, later, hex(settings.colDist, k));
  }

  // The map, drawn last over a cleared box so a scrolling alert passes behind it.
  gfx->fillRect(x0, 0, tx - x0 - 1, SLOT_HEIGHT, 0);
  float sx = c.mapW ? (float)(mw - 1) / c.mapW : 1e9f, sy = c.mapH ? (float)(mh - 1) / c.mapH : 1e9f;
  float s = min(sx, sy);
  if (s > 1e8f) return;
  int ox = mx0 + (int)((mw - 1 - c.mapW * s) / 2 + 0.5f);
  int oy = my0 + (int)((mh - 1 - c.mapH * s) / 2 + 0.5f);
  auto px = [&](int v) { return ox + (int)(v * s + 0.5f); };
  auto py = [&](int v) { return oy + (int)(v * s + 0.5f); };
  // The route in its own color, toned down to the same brightness whatever the
  // color (dark blues would vanish at a fixed fraction), so the ends and
  // vehicles stand out.
  int peak = max(1, (int)max(r, max(g, b)));
  uint16_t line = rgb(r * 110 / peak, g * 110 / peak, b * 110 / peak);
  for (int i = 0; i + 1 < c.mapN; i++)
    gfx->drawLine(px(c.mapX[i]), py(c.mapY[i]), px(c.mapX[i + 1]), py(c.mapY[i + 1]), line);
  const uint16_t red = rgb(255, 50, 40), blue = rgb(40, 120, 255);
  int last = c.mapN - 1;
  uint16_t lastCol = c.mapLastIsBlue ? blue : red, firstCol = c.mapLastIsBlue ? red : blue;
  uint16_t vehCol = c.vehToLast ? lastCol : firstCol;
  gfx->fillRect(px(c.mapX[0]) - 1, py(c.mapY[0]) - 1, 2, 2, firstCol);
  gfx->fillRect(px(c.mapX[last]) - 1, py(c.mapY[last]) - 1, 2, 2, lastCol);
  if (c.mapHereX >= 0) gfx->drawRect(px(c.mapHereX) - 1, py(c.mapHereY) - 1, 3, 3, rgb(255, 255, 255));
  // Vehicles: farthest first, so the next one is drawn on top.
  for (int v = 2; v >= 0; v--) {
    if (c.vehX[v] < 0) continue;
    int vx = px(c.vehX[v]), vy = py(c.vehY[v]);
    bool approx = (c.vehApprox >> v) & 1;
    if (approx) {
      // A guess from the time: hollow, so it reads as approximate.
      gfx->drawPixel(vx - 1, vy, vehCol);
      gfx->drawPixel(vx + 1, vy, vehCol);
      gfx->drawPixel(vx, vy - 1, vehCol);
      gfx->drawPixel(vx, vy + 1, vehCol);
    } else {
      gfx->fillRect(vx - 1, vy - 1, 3, 3, vehCol);
      gfx->drawPixel(vx, vy, rgb(255, 255, 255));
    }
  }
}

static void drawTransitAt(const Card &c, int x0) {
  int left = x0 + X0;
  uint8_t r = c.accentR, g = c.accentG, b = c.accentB;
  if (!c.hasAccent) {
    r = (settings.colTitle >> 16) & 0xFF;
    g = (settings.colTitle >> 8) & 0xFF;
    b = settings.colTitle & 0xFF;
  }

  // Badge: the line name on a block of the line's color.
  int len = strlen(c.badge);
  int bw = max(13, len * 6 + 5);
  gfx->fillRoundRect(left, 0, bw, 15, 3, rgb(r, g, b));
  gfx->setFont(nullptr);
  gfx->setTextSize(1);
  gfx->setTextColor(badgeTextColor(r, g, b));
  gfx->setCursor(left + (bw - (len * 6 - 1)) / 2, 4);
  gfx->print(c.badge);

  // Destination, then the next arrival.
  int tx = left + bw + 2;
  char dest[sizeof(c.title)];
  fitWords(dest, sizeof(dest), c.title, (x0 + PANEL_WIDTH - tx + 1) / 6);
  bigText(tx, 0, dest, hex(settings.colRoute));
  // Next arrival: the number in the big font, "MIN" small beside it.
  int mx = tx;
  const char *sp = strstr(c.subtitle, " MIN");
  if (sp) {
    char num[8];
    int nl = min((int)(sp - c.subtitle), 7);
    memcpy(num, c.subtitle, nl);
    num[nl] = 0;
    bigText(tx, 8, num, hex(settings.colInfo));
    mx = tx + nl * 6 + 1;
    smallText(mx, 14, "MIN", hex(settings.colInfo));
    mx += smallWidth("MIN");
  } else {
    bigText(tx, 8, c.subtitle, hex(settings.colInfo));
    mx = tx + strlen(c.subtitle) * 6;
  }

  // Tiny route map in the space right of the minutes.
  if (c.mapN >= 2) drawMiniMap(c, mx + 3, 8, x0 + PANEL_WIDTH - 2, 16, r, g, b);

  // Your stop on the left, later arrivals on the right; or a service alert
  // scrolling across the same line.
  float k = secondaryScale();
  if (c.alert[0] && scrollPx >= 0) {
    smallText(x0 + PANEL_WIDTH - scrollPx, 22, c.alert, rgb(255, 170, 0));
  } else {
    smallText(left, 22, c.infoLeft, hex(settings.colFooter, k));
    smallText(x0 + PANEL_WIDTH - smallWidth(c.infoRight) + 1, 22, c.infoRight, hex(settings.colDist, k));
  }

  drawStrip(c, x0, r, g, b);
}

// ---------------------------------------------------------------------------
// Clock + weather layout
// ---------------------------------------------------------------------------

// 9x9 weather icons from simple shapes, top-left at (x, y).
static void drawCloud(int x, int y, uint16_t c) {
  gfx->fillCircle(x + 3, y + 3, 2, c);
  gfx->fillCircle(x + 6, y + 2, 2, c);
  gfx->fillRect(x + 1, y + 3, 8, 3, c);
}

static void drawWeatherIcon(uint8_t icon, int x, int y) {
  uint16_t sun = rgb(255, 190, 0), cloud = rgb(150, 150, 160), rain = rgb(60, 140, 255);
  switch (icon) {
    case ICON_SUN:
      gfx->fillCircle(x + 4, y + 4, 2, sun);
      for (int i = 0; i < 9; i += 8) {
        gfx->drawPixel(x + 4, y + i, sun);
        gfx->drawPixel(x + i, y + 4, sun);
      }
      gfx->drawPixel(x + 1, y + 1, sun);
      gfx->drawPixel(x + 7, y + 1, sun);
      gfx->drawPixel(x + 1, y + 7, sun);
      gfx->drawPixel(x + 7, y + 7, sun);
      break;
    case ICON_MOON:
      gfx->fillCircle(x + 4, y + 4, 3, rgb(220, 220, 170));
      gfx->fillCircle(x + 6, y + 3, 3, 0);
      break;
    case ICON_PARTLY:
      gfx->fillCircle(x + 6, y + 2, 2, sun);
      drawCloud(x, y + 3, cloud);
      break;
    case ICON_CLOUD:
      drawCloud(x, y + 1, cloud);
      break;
    case ICON_FOG:
      for (int i = 0; i < 3; i++) gfx->drawFastHLine(x + (i % 2), y + 2 + i * 2, 8, cloud);
      break;
    case ICON_RAIN:
    case ICON_SNOW:
      drawCloud(x, y, cloud);
      for (int i = 0; i < 3; i++) {
        uint16_t c = icon == ICON_RAIN ? rain : rgb(255, 255, 255);
        gfx->drawPixel(x + 2 + i * 3, y + 7, c);
        if (icon == ICON_RAIN) gfx->drawPixel(x + 1 + i * 3, y + 8, c);
      }
      break;
    case ICON_STORM:
      drawCloud(x, y, cloud);
      gfx->drawLine(x + 5, y + 5, x + 3, y + 7, sun);
      gfx->drawLine(x + 3, y + 7, x + 5, y + 7, sun);
      gfx->drawLine(x + 5, y + 7, x + 3, y + 9, sun);
      break;
    default:
      break;
  }
}

static void drawClockAt(const Card &c, int x0) {
  int left = x0 + X0;
  // The time is drawn live from the board's clock, so it's always current.
  char hm[8] = "--:--", ampm[3] = "";
  time_t t = time(nullptr);
  if (t > 1700000000) {
    struct tm lt;
    localtime_r(&t, &lt);
    int h12 = lt.tm_hour % 12 ? lt.tm_hour % 12 : 12;
    snprintf(hm, sizeof(hm), "%d:%02d", h12, lt.tm_min);
    strlcpy(ampm, lt.tm_hour < 12 ? "AM" : "PM", sizeof(ampm));
  }
  gfx->setFont(nullptr);
  gfx->setTextSize(2);
  gfx->setTextColor(hex(settings.colRoute));
  gfx->setCursor(left, 0);
  gfx->print(hm);
  gfx->setTextSize(1);
  int tw = strlen(hm) * 12 - 2;
  if (left + tw + 2 + smallWidth(ampm) <= x0 + PANEL_WIDTH) smallText(left + tw + 2, 6, ampm, hex(settings.colDist));

  // Weather: icon, temperature, condition.
  drawWeatherIcon(c.icon, left, 16);
  int tx = left + 11;
  bigText(tx, 17, c.subtitle, hex(settings.colInfo));
  int dx = tx + strlen(c.subtitle) * 6;
  if (c.subtitle[0]) gfx->drawRect(dx - 1, 17, 3, 3, hex(settings.colInfo));  // degree mark
  char cond[16];
  int room = (x0 + PANEL_WIDTH - (dx + 4)) / 4;
  fitWords(cond, sizeof(cond), c.infoLeft, room);
  smallText(dx + 4, 23, cond, hex(settings.colTitle));

  // Bottom line: rain soon, the mountain, or highs/lows and sunset.
  smallText(left, 31, c.footer, hex(settings.colFooter, secondaryScale()));
}

// ---------------------------------------------------------------------------
// Sky layout (satellite passes): a dome, north up, with the pass track
// ---------------------------------------------------------------------------

// A little Earth seen from space above (lat0, lon0), north up, lit by the sun:
// day side bright, night side dim. Drawn pixel by pixel (about 250).
static void drawGlobe(int cx, int cy, int R, float lat0, float lon0, time_t now) {
  const float d = (float)M_PI / 180.0f;
  float p0 = lat0 * d, l0 = lon0 * d;
  float E[3] = {-sinf(l0), cosf(l0), 0};
  float N[3] = {-sinf(p0) * cosf(l0), -sinf(p0) * sinf(l0), cosf(p0)};
  float U[3] = {cosf(p0) * cosf(l0), cosf(p0) * sinf(l0), sinf(p0)};
  // Point under the sun, near enough: declination from the day of the year,
  // longitude from the UTC time of day.
  float sun[3] = {0, 0, 0};
  bool haveSun = now > 1700000000;
  if (haveSun) {
    struct tm g;
    gmtime_r(&now, &g);
    float decl = -23.44f * cosf(2 * (float)M_PI * (g.tm_yday + 10) / 365.0f) * d;
    float slon = (12.0f - (g.tm_hour + g.tm_min / 60.0f)) * 15.0f * d;
    sun[0] = cosf(decl) * cosf(slon);
    sun[1] = cosf(decl) * sinf(slon);
    sun[2] = sinf(decl);
  }
  float rr = R + 0.5f;
  for (int dy = -R; dy <= R; dy++)
    for (int dx = -R; dx <= R; dx++) {
      float x = dx / rr, y = -dy / rr, q = x * x + y * y;
      if (q > 1) continue;
      float z = sqrtf(1 - q);
      float v[3];
      for (int k = 0; k < 3; k++) v[k] = x * E[k] + y * N[k] + z * U[k];
      bool land = earthIsLand(asinf(v[2]) / d, atan2f(v[1], v[0]) / d);
      float light = haveSun ? v[0] * sun[0] + v[1] * sun[1] + v[2] * sun[2] : 1;
      uint16_t col;
      if (light > 0.05f) col = land ? rgb(60, 160, 40) : rgb(20, 70, 200);
      else if (light > -0.05f) col = land ? rgb(40, 100, 28) : rgb(14, 40, 120);  // dusk
      else col = land ? rgb(22, 55, 16) : rgb(8, 20, 70);
      gfx->drawPixel(cx + dx, cy + dy, col);
    }
}

// Satellite card: the orbit as a ring round the globe, the satellite moving along
// it, you as a yellow dot on the Earth; text on the right.
static void drawSkyAt(const Card &c, int x0) {
  const int ox = x0 + X0, oy = 1;  // top-left of the 29x29 orbit box
  const int cx = ox + ORBIT_C, cy = oy + ORBIT_C;
  uint8_t ar = c.accentR, ag = c.accentG, ab = c.accentB;
  time_t now = time(nullptr);
  // The ring was worked out for the Earth's turn at orbitT0; the camera stays
  // fixed to the stars, so the globe keeps turning under it from there.
  float viewLon = c.orbitViewLon;
  if (c.orbitT0) viewLon -= 360.0f * (float)((long)now - (long)c.orbitT0) / (float)SIDEREAL_DAY;
  drawGlobe(cx, cy, ORBIT_GLOBE_R, ORBIT_VIEW_LAT, viewLon, now);
  double ye, yn, yu;
  viewVector(settings.lat, settings.lon, ORBIT_VIEW_LAT, viewLon, ye, yn, yu);
  if (yu > 0)  // you
    gfx->drawPixel(cx + (int)lround(ORBIT_GLOBE_R * ye), cy - (int)lround(ORBIT_GLOBE_R * yn), rgb(255, 210, 0));

  int n = c.mapN;
  auto hidden = [&](int i) { return (c.orbitBehind >> i) & 1; };
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    if (hidden(i) || hidden(j)) continue;
    gfx->drawLine(ox + c.mapX[i], oy + c.mapY[i], ox + c.mapX[j], oy + c.mapY[j], rgb(ar / 2, ag / 2, ab / 2));
  }
  if (n && c.orbitPeriod) {
    // Where it is now, between two samples of the orbit.
    long el = ((long)now - (long)c.orbitT0) % c.orbitPeriod;
    if (el < 0) el += c.orbitPeriod;
    float u = el * (float)n / c.orbitPeriod;
    int i = (int)u % n, j = (i + 1) % n;
    float f = u - (int)u;
    int sx = ox + (int)lroundf(c.mapX[i] + (c.mapX[j] - c.mapX[i]) * f);
    int sy = oy + (int)lroundf(c.mapY[i] + (c.mapY[j] - c.mapY[i]) * f);
    // A short bright tail over the last two samples.
    int p = (i + n - 1) % n;
    if (!hidden(p) && !hidden(i)) {
      gfx->drawLine(ox + c.mapX[p], oy + c.mapY[p], ox + c.mapX[i], oy + c.mapY[i], rgb(ar, ag, ab));
    }
    if (!hidden(i)) gfx->drawLine(ox + c.mapX[i], oy + c.mapY[i], sx, sy, rgb(ar, ag, ab));
    if (!(hidden(i) && hidden(j))) {
      gfx->drawPixel(sx - 1, sy, rgb(ar, ag, ab));
      gfx->drawPixel(sx + 1, sy, rgb(ar, ag, ab));
      gfx->drawPixel(sx, sy - 1, rgb(ar, ag, ab));
      gfx->drawPixel(sx, sy + 1, rgb(ar, ag, ab));
      gfx->drawPixel(sx, sy, rgb(255, 255, 255));
    }
  }

  int tx = ox + 2 * ORBIT_C + 3;
  bigText(tx, 0, c.title, rgb(ar, ag, ab));
  bigText(tx, 9, c.subtitle, hex(settings.colInfo));
  float k = secondaryScale();
  smallText(tx, 23, c.infoLeft, hex(settings.colRoute, k));
  smallText(tx, 30, c.footer, hex(settings.colFooter, k));
}

// Draws one card into the 64x32 panel that starts at column x0.
static void drawCardAt(const Card &c, int x0) {
  if (c.layout == LAYOUT_CLOCK) {
    drawClockAt(c, x0);
    return;
  }
  if (c.layout == LAYOUT_SKY) {
    drawSkyAt(c, x0);
    return;
  }
  if (c.layout == LAYOUT_ROUTE) {
    drawRouteAt(c, x0);
    return;
  }
  if (c.badge[0]) {
    drawTransitAt(c, x0);
    return;
  }

  uint16_t accent = (settings.airlineColors && c.hasAccent) ? rgb(c.accentR, c.accentG, c.accentB)
                                                           : hex(settings.colTitle);
  // Unknown route shows the registration instead, at reduced intensity.
  uint16_t subColor = c.subtitleDim ? hex(settings.colRoute, 0.55f * secondaryScale())
                                    : hex(settings.colRoute);

  static uint16_t logo[LOGO_MAX_PIXELS];
  uint8_t lw = 0, lh = 0;
  bool haveLogo = logoLoad(c.logo, logo, lw, lh);
  int left = x0 + X0;

  if (haveLogo && lw > LOGO_SIZE) {
    // Wordmark layout: [ FedEx ] 1234 / route / info / footer
    drawPixels(left, (10 - lh) / 2, logo, lw, lh);
    bigText(left + lw + 3, 1, c.shortTitle[0] ? c.shortTitle : c.title, accent);
    bigText(left, 11, c.subtitle, subColor);
    drawBottom(c, 24, x0);
    return;
  }

  // Icon layout: [icon] CALLSIGN / [icon] route / info / footer
  int textX = left;
  if (haveLogo) {
    drawPixels(left, 0, logo, lw, lh);
    textX = left + LOGO_SIZE + 2;
  } else if (strcmp(c.logo, LOGO_GENERIC_PLANE) == 0) {
    drawGenericPlane(left);
    textX = left + LOGO_SIZE + 2;
  }
  bigText(textX, 0, c.title, accent);
  bigText(textX, 8, c.subtitle, subColor);
  drawBottom(c, 22, x0);
}

void displayCards(const Card *cards, int n, int page, int pageCount) {
  if (!dma) return;
  dma->clearScreen();
  // Slots fill left to right, then top to bottom. A lone card on a 64x64 panel
  // (the last page, an interrupt) sits in the middle rather than the top.
  int slots = panels * ROWS;
  bool center = panels == 1 && n < slots;
  for (int p = 0; p < slots && p < n; p++) {
    int x0 = (p % panels) * PANEL_WIDTH;
    slot.dy = center ? (PANEL_HEIGHT - n * SLOT_HEIGHT) / 2 + p * SLOT_HEIGHT : (p / panels) * SLOT_HEIGHT;
    drawCardAt(cards[p], x0);
    if (highlight) gfx->drawRect(x0, 0, PANEL_WIDTH, SLOT_HEIGHT, rgb(255, 255, 255));
  }
  slot.dy = 0;
  if (!highlight) drawPageDots(page, pageCount);  // on the right edge, top slot
  flip();
}

void displaySetScroll(int px) { scrollPx = px; }

void displaySetHighlight(bool on) { highlight = on; }

int displayScrollLength(const char *text) { return PANEL_WIDTH + smallWidth(text); }

void displayOff() {
  if (!dma) return;
  dma->clearScreen();
  flip();
}

void displayQR(const char *ip) {
  if (!dma) return;
  dma->clearScreen();
  useCenter();
  // QR alphanumeric mode is upper case only; phones accept "HTTP://" fine.
  char url[32];
  snprintf(url, sizeof(url), "HTTP://%s/", ip);
  QrCode q;
  if (qrEncode(url, q)) {
    // Light background with a 2-module quiet zone, dark modules unlit: the normal
    // polarity, which every scanner reads. One LED per module, 25x25 overall.
    const int ox = 1, oy = (SLOT_HEIGHT - (QR_SIZE + 4)) / 2;
    gfx->fillRect(ox, oy, QR_SIZE + 4, QR_SIZE + 4, rgb(255, 255, 255));
    for (int y = 0; y < QR_SIZE; y++)
      for (int x = 0; x < QR_SIZE; x++)
        if (q.modules[y][x]) gfx->drawPixel(ox + 2 + x, oy + 2 + y, 0);
  }
  // The address beside it, split after the second dot so it fits.
  const int tx = 29;
  smallText(tx, 6, "SCAN OR", rgb(0, 200, 255));
  smallText(tx, 12, "OPEN:", rgb(0, 200, 255));
  char a[20], b[20];
  strlcpy(a, ip, sizeof(a));
  b[0] = 0;
  char *dot = strchr(a, '.');
  if (dot) dot = strchr(dot + 1, '.');
  if (dot) {
    strlcpy(b, dot + 1, sizeof(b));
    dot[1] = 0;
  }
  smallText(tx, 22, a, rgb(220, 220, 220));
  smallText(tx, 28, b, rgb(220, 220, 220));
  flip();
}

void displayEmpty(const char *title, const char *subtitle, const char *detail, bool lastFetchOk) {
  if (!dma) return;
  dma->clearScreen();
  useCenter();
  if (lastFetchOk) {
    bigText(X0, 0, title, rgb(40, 80, 160));
    bigText(X0, 8, subtitle, rgb(40, 80, 160));
    if (detail && detail[0]) smallText(X0, 29, detail, rgb(80, 80, 80));
  } else {
    bigText(X0, 0, "No data", rgb(255, 100, 0));
    smallText(X0, 22, "CHECK WIFI/API", rgb(150, 150, 150));
  }
  flip();
}

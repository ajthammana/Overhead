#include "display.h"
#include "config.h"
#include "settings.h"
#include "logos.h"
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

static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return dma->color565(r, g, b); }

// A 0xRRGGBB setting, optionally scaled down (for the contrast setting).
static uint16_t hex(uint32_t c, float scale = 1.0f) {
  return rgb((uint8_t)(((c >> 16) & 0xFF) * scale), (uint8_t)(((c >> 8) & 0xFF) * scale),
             (uint8_t)((c & 0xFF) * scale));
}

// Contrast 0..100 dims the small secondary lines down to 40% of their color.
static float secondaryScale() { return 1.0f - 0.6f * settings.contrast / 100.0f; }

static void bigText(int x, int y, const char *s, uint16_t color) {
  dma->setFont(nullptr);  // built-in 5x7 font, cursor = top-left
  dma->setTextSize(1);
  dma->setTextColor(color);
  dma->setCursor(x, y);
  dma->print(s);
}

// TomThumb: 3x5 glyphs, 4px advance, cursor = baseline.
static void smallText(int x, int baseline, const char *s, uint16_t color) {
  dma->setFont(&TomThumb);
  dma->setTextColor(color);
  dma->setCursor(x, baseline);
  dma->print(s);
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
  cfg.double_buff = true;  // draw off-screen, then flip: no flicker on redraw

  dma = new MatrixPanel_I2S_DMA(cfg);
  if (!dma->begin()) {
    Serial.println("[display] begin() failed - check pins in config.h");
  }
  dma->setTextWrap(false);
  dma->setBrightness8(settings.brightness);
  dma->clearScreen();
  flip();
  dma->clearScreen();
}

int displayPanels() { return panels; }

void displaySetBrightness(uint8_t b) {
  if (dma) dma->setBrightness8(b);
}

void displayMessage(const char *title, const char *l1, const char *l2, const char *l3) {
  if (!dma) return;
  dma->clearScreen();
  bigText(0, 0, title, rgb(0, 200, 255));
  const char *lines[] = {l1, l2, l3};
  for (int i = 0; i < 3; i++)
    if (lines[i]) smallText(0, 15 + i * 7, lines[i], rgb(200, 200, 200));
  flip();
}

static void drawTrend(int8_t trend, int right) {
  const int cx = right - 4;
  if (trend == 1) {
    dma->fillTriangle(cx, 25, cx - 3, 30, cx + 3, 30, rgb(0, 220, 80));
  } else if (trend == -1) {
    dma->fillTriangle(cx - 3, 25, cx + 3, 25, cx, 30, rgb(255, 140, 0));
  } else if (trend == 0) {
    dma->drawFastHLine(cx - 2, 28, 5, rgb(120, 120, 120));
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
      if (PLANE_ICON[y] & (0x8000 >> x)) dma->drawPixel(x0 + x, y + 1, color);
}

static void drawPixels(int x0, int y0, const uint16_t *px, int w, int h) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      dma->drawPixel(x0 + x, y0 + y, px[y * w + x]);
}

static void drawPageDots(int index, int count) {
  if (count <= 1) return;
  for (int i = 0; i < count; i++)
    dma->drawFastVLine(W - 1, 1 + i * 3, 2, i == index ? rgb(255, 255, 255) : rgb(50, 50, 50));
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

// Draws one card into the 64x32 panel that starts at column x0.
static void drawCardAt(const Card &c, int x0) {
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
  for (int p = 0; p < panels && p < n; p++) drawCardAt(cards[p], p * PANEL_WIDTH);
  drawPageDots(page, pageCount);  // on the right edge of the last panel
  flip();
}

void displayEmpty(const char *title, const char *subtitle, const char *detail, bool lastFetchOk) {
  if (!dma) return;
  dma->clearScreen();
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

#pragma once
#include <Adafruit_GFX.h>
#include <vector>
struct HUB75_I2S_CFG {
  enum shift_driver { SHIFTREG, FM6124, FM6126A, ICN2038S, MBI5124 };
  struct i2s_pins { int8_t r1, g1, b1, r2, g2, b2, a, b, c, d, e, lat, oe, clk; };
  uint16_t mx_width, mx_height, chain_length; i2s_pins gpio;
  shift_driver driver = SHIFTREG; bool double_buff = false; bool clkphase = true;
  HUB75_I2S_CFG(uint16_t w, uint16_t h, uint16_t c, i2s_pins p) : mx_width(w), mx_height(h), chain_length(c), gpio(p) {}
  void setPixelColorDepthBits(uint8_t) {}
};
extern std::vector<uint16_t> g_frame; extern int g_w, g_h;
class MatrixPanel_I2S_DMA : public GFXcanvas16 {
 public:
  MatrixPanel_I2S_DMA(const HUB75_I2S_CFG &c) : GFXcanvas16(c.mx_width * c.chain_length, c.mx_height) {}
  bool begin() { return true; }
  void setBrightness8(uint8_t) {}
  void clearScreen() { fillScreen(0); }
  void flipDMABuffer() { g_w = width(); g_h = height(); g_frame.assign(getBuffer(), getBuffer() + g_w * g_h); }
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
};

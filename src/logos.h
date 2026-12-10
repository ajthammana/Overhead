#pragma once
#include <Arduino.h>

constexpr int LOGO_SIZE = 16;              // square icons: 16x16
constexpr int LOGO_MAX_W = 32;             // wordmark banners: up to 32 wide
constexpr int LOGO_MAX_H = 16;
constexpr int LOGO_MAX_PIXELS = LOGO_MAX_W * LOGO_MAX_H;

// Card.logo value meaning "no logo file, draw the built-in plane icon".
#define LOGO_GENERIC_PLANE "_GA"

void logosBegin();

// Looks up <key> in /logos.pak (built by tools/make_logos.py). Fills pixels
// (RGB565, row by row, w*h of them) and its size. False if missing.
bool logoLoad(const char *key, uint16_t *pixels /* LOGO_MAX_PIXELS */, uint8_t &w, uint8_t &h);

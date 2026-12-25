#pragma once
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------
// Everything is laid out in 64x32 "slots". A 64x64 panel is two slots stacked,
// showing two cards at once (top and bottom).
#define PANEL_WIDTH  64
#ifndef PANEL_HEIGHT
#define PANEL_HEIGHT 32  // physical rows: 32, or 64 for a 64x64 panel (set per board
                         // in platformio.ini)
#endif
#define SLOT_HEIGHT  32
#define PANEL_CHAIN  1   // default panel count (Display settings page)
#define MAX_PANELS   1   // panels offered on the Display page. Multi-panel layout is
                         // implemented but untested on hardware; raise to 4 to enable.

#if defined(BOARD_MATRIXPORTAL_S3)
// ---------------------------------------------------------------------------
// Adafruit MatrixPortal S3 (the board plugs straight into the panel's HUB75
// input). Pins from Adafruit's board definition. For a 64x64 panel, close the
// board's "Address E" jumper, which Adafruit sets to pad 8 (right for their
// panels); if the bottom half mirrors the top, check it.
// ---------------------------------------------------------------------------
#define PANEL_DRIVER   HUB75_I2S_CFG::SHIFTREG
#define PANEL_CLKPHASE false
// Bits per color in the panel's refresh buffers. 6 matches the 5-6-5 colors
// everything is drawn in, and keeps a 64x64 panel's double buffer small enough
// to leave internal RAM for Wi-Fi and TLS on this board. platformio.ini also
// sets PIXEL_COLOR_DEPTH_BITS=6 for this board so the library's brightness table
// matches; without it colors come out scrambled (grey as white, yellow as red).
#define PANEL_COLOR_DEPTH 6
#define PIN_R1  42
#define PIN_G1  41
#define PIN_B1  40
#define PIN_R2  38
#define PIN_G2  39
#define PIN_B2  37
#define PIN_A   45
#define PIN_B   36
#define PIN_C   48
#define PIN_D   35
#define PIN_E   21
#define PIN_LAT 47
#define PIN_OE  14
#define PIN_CLK 2
#else
// Driver chip on the panel. Waveshare's own examples for their panels and the
// ESP32-S3-RGB-Matrix board use FM6126A with clkphase = false.
// If the panel stays dark or garbled, try HUB75_I2S_CFG::SHIFTREG / true.
#define PANEL_DRIVER   HUB75_I2S_CFG::FM6126A
#define PANEL_CLKPHASE false
#define PANEL_COLOR_DEPTH 8  // bits per color in the refresh buffers (library default)

// ---------------------------------------------------------------------------
// Pins (ESP32-S3)
// These match the Waveshare ESP32-S3-RGB-Matrix driver board, whose HUB75
// socket is hard-wired to these GPIOs (also the HUB75 library's S3 defaults).
// For a plain dev board wired by hand, use the same numbers.
// ---------------------------------------------------------------------------
// Green and blue are swapped vs. the library defaults: this Waveshare panel's
// LEDs are wired R-B-G, so yellow showed as magenta with the default order.
#define PIN_R1  4
#define PIN_G1  6
#define PIN_B1  5
#define PIN_R2  7
#define PIN_G2  16
#define PIN_B2  15
#define PIN_A   18
#define PIN_B   8
#define PIN_C   3
#define PIN_D   42
#define PIN_E   9    // only used by 64x64 (1/32 scan) panels; wired on the Waveshare board
#define PIN_LAT 40
#define PIN_OE  2
#define PIN_CLK 41
#endif

// ---------------------------------------------------------------------------
// Defaults (all of these can be changed later on the settings web page)
// ---------------------------------------------------------------------------
#define DEFAULT_LAT        47.6062
#define DEFAULT_LON        -122.3321
#define DEFAULT_RADIUS_KM  15
#define DEFAULT_MAX_ALT_FT 0        // 0 = no altitude limit
#define DEFAULT_BRIGHTNESS 30       // 1-255; the panel is very bright indoors
#define DEFAULT_ROTATE_SEC 6        // seconds per flight when several are nearby
#define DEFAULT_API_BASE   "https://opendata.adsb.fi/api/v2"
#define DEFAULT_PROVIDER   "flights"   // see registry.cpp
#define DEFAULT_TZ         "PST8PDT,M3.2.0,M11.1.0"  // US Pacific (night mode)

// How often the flight provider pulls aircraft positions (ms).
// Planes pass overhead in a minute or two, so this needs to be seconds, not hours.
#define FLIGHT_POLL_MS     15000

// Max route lookups per refresh (each is one HTTPS call, results are cached).
#define ROUTE_LOOKUPS_PER_FETCH 3

#define FW_VERSION    "1.3.0"     // shown on the settings page
#define HOSTNAME      "overhead"
#define SETUP_AP_NAME "Overhead-Setup"

#pragma once
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------
#define PANEL_WIDTH  64
#define PANEL_HEIGHT 32
#define PANEL_CHAIN  1   // default panel count (Display settings page)
#define MAX_PANELS   1   // panels offered on the Display page. Multi-panel layout is
                         // implemented but untested on hardware; raise to 4 to enable.

// Driver chip on the panel. Waveshare's own examples for their panels and the
// ESP32-S3-RGB-Matrix board use FM6126A with clkphase = false.
// If the panel stays dark or garbled, try HUB75_I2S_CFG::SHIFTREG / true.
#define PANEL_DRIVER   HUB75_I2S_CFG::FM6126A
#define PANEL_CLKPHASE false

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

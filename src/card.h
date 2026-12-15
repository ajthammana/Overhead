#pragma once
#include <Arduino.h>

// A Card is the neutral thing the screen draws. Providers (flights, trains,
// buses...) turn their data into Cards; the renderer knows nothing about planes.
//
//   [logo] TITLE            <- big font, accent color
//   [logo] SUBTITLE         <- big font, white (or gray if subtitleDim)
//   infoLeft      infoRight <- small font
//   footer           trend  <- small font + up/down/level arrow
//
// With a wide wordmark logo the top becomes: [WORDMARK] SHORTTITLE, then SUBTITLE.

constexpr int8_t TREND_NONE = 127;
constexpr int MAX_CARDS = 5;   // per provider
constexpr int MAX_SHOWN = 12;  // in rotation at once, across every source in the playlist

// Which layout display.cpp uses. The default picks flight or transit (badge set).
enum CardLayout : uint8_t {
  LAYOUT_DEFAULT = 0,
  LAYOUT_CLOCK = 1,  // live clock + weather (title unused: the time is drawn live)
  LAYOUT_ROUTE = 3,  // transit with a route shape: the whole route on the left with the
                     // next vehicles on it, times on the right
  LAYOUT_SKY = 2,    // satellite: its orbit around a little globe centered on you, text on the right
};

// Weather icons for LAYOUT_CLOCK.
enum WeatherIcon : uint8_t { ICON_NONE, ICON_SUN, ICON_MOON, ICON_PARTLY, ICON_CLOUD, ICON_FOG, ICON_RAIN, ICON_SNOW, ICON_STORM };

struct Card {
  char    logo[8];        // key of /logos/<logo>.bin on the board, "" = no logo
  char    title[12];
  char    shortTitle[8];  // title when a wide logo already names the operator
                          // (e.g. "2998" instead of "DAL2998"); "" = use title
  char    subtitle[12];
  char    infoLeft[16];
  char    infoRight[12];
  char    footer[20];
  uint8_t accentR = 0, accentG = 200, accentB = 255;
  bool    hasAccent = false;  // accent is a brand color (else the user's title color is used)
  bool    subtitleDim = false;
  int8_t  trend = TREND_NONE;  // -1 down, 0 level, 1 up

  // Transit cards (badge non-empty) use their own layout:
  //   [BADGE] TITLE (destination)
  //   [BADGE] SUBTITLE (next arrival, e.g. "3 MIN")
  //   infoLeft (stop)            infoRight (later arrivals)
  //   o----o----o-*--o----o--[]  strip: stations before yours, dots = vehicles
  char    badge[5] = {};         // line name in the badge, e.g. "A", "E", "M15"; "" = not transit
  int8_t  strip[3] = {-1, -1, -1};  // stops away of the next vehicles, -1 = none
  bool    stripApprox = false;   // positions estimated from times, not reported
  // Tiny route map, already projected and turned: points in 0..mapW x 0..mapH.
  uint8_t mapN = 0;              // 0 = no map
  uint8_t mapW = 0, mapH = 0;
  uint8_t mapX[24], mapY[24];
  int8_t  mapHereX = -1, mapHereY = -1;  // your stop, -1 = unknown
  // LAYOUT_ROUTE: the next vehicles on the map (same coordinates), -1 = none.
  // The route's two ends are told apart by color: the north (or east) end is
  // blue, the other red; a vehicle's dot takes the color of the end it's
  // heading to.
  int8_t  vehX[3] = {-1, -1, -1}, vehY[3] = {-1, -1, -1};
  uint8_t vehApprox = 0;         // bit k: vehicle k's spot is estimated from its time
  bool    mapLastIsBlue = true;  // the last point of the map is the blue end
  bool    vehToLast = true;      // the vehicles are heading toward the last point
  // Satellite cards: mapX/mapY hold mapN points of the orbit sampled evenly over
  // one revolution starting at orbitT0 (unix time); bit i of orbitBehind = point
  // i is hidden behind the globe. The display moves the dot along it live.
  uint32_t orbitT0 = 0;
  uint16_t orbitPeriod = 0;  // seconds per revolution
  int16_t  orbitViewLon = 0; // camera longitude (degrees, Earth-fixed) at orbitT0
  uint32_t orbitBehind = 0;
  char    alert[100] = {};       // service alert, scrolled across the info line; "" = none

  uint8_t layout = LAYOUT_DEFAULT;
  uint8_t icon = ICON_NONE;      // LAYOUT_CLOCK: current weather

  // Interrupts: a card with priority > 0 briefly takes over the screen when it
  // first appears. `key` identifies it so the same thing doesn't interrupt twice.
  uint8_t priority = 0;          // 0 none, 1 nice to know, 2 interesting, 3 urgent
  char    key[16] = {};
};

struct CardList {
  // Empties the list in place (assigning CardList() builds a second ~800-byte copy on the stack).
  void clear() { count = 0; total = 0; ok = false; }
  Card items[MAX_SHOWN];  // most relevant first; a provider fills at most MAX_CARDS
  int  count = 0;         // cards in items
  int  total = 0;         // how many matched overall (may exceed count)
  bool ok = false;        // last fetch succeeded
};

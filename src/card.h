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
constexpr int MAX_CARDS = 5;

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
};

struct CardList {
  Card items[MAX_CARDS];  // most relevant first
  int  count = 0;         // cards in items
  int  total = 0;         // how many matched overall (may exceed MAX_CARDS)
  bool ok = false;        // last fetch succeeded
};

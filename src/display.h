#pragma once
#include <Arduino.h>
#include "card.h"

void displayBegin();
void displaySetBrightness(uint8_t b);

// A title line in the normal font plus up to three lines in the small font
// (16 characters each). Used for boot, Wi-Fi setup and errors.
void displayMessage(const char *title, const char *l1 = nullptr,
                    const char *l2 = nullptr, const char *l3 = nullptr);

// How many 64x32 panels are chained side by side (from Display settings).
int displayPanels();

// Draws up to displayPanels() cards, one per panel, left to right. page/pageCount
// drive the page dots when there are more cards than panels.
void displayCards(const Card *cards, int n, int page, int pageCount);

// Nothing to show: either the provider's empty text or a data error.
void displayEmpty(const char *title, const char *subtitle, const char *detail, bool lastFetchOk);

// Service alerts: px >= 0 draws a card's alert scrolled px pixels in from the
// right edge, in place of its info line; -1 = normal info line.
void displaySetScroll(int px);
// Pixels a scroll of `text` takes, from entering on the right to leaving on the left.
int displayScrollLength(const char *text);

// Blank panel (night mode "off").
void displayOff();

// Boot screen: a QR code of http://<ip>/ plus the address in text.
void displayQR(const char *ip);

// Interrupts: draw a border around the cards (toggled to make it blink).
void displaySetHighlight(bool on);

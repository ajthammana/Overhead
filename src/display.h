#pragma once
#include <Arduino.h>
#include "card.h"

void displayBegin();
void displaySetBrightness(uint8_t b);

// A title line in the normal font plus up to three lines in the small font
// (16 characters each). Used for boot, Wi-Fi setup and errors.
void displayMessage(const char *title, const char *l1 = nullptr,
                    const char *l2 = nullptr, const char *l3 = nullptr);

// Draws any provider's card. index/count drive the page dots.
void displayCard(const Card &c, int index, int count);

// Nothing to show: either the provider's empty text or a data error.
void displayEmpty(const char *title, const char *subtitle, bool lastFetchOk);

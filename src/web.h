#pragma once
#include "card.h"

// Starts the settings web server on port 80 (http://<device-ip>/).
void webBegin();
void webLoop();

// Set by the web page when settings change, so the main loop refetches now.
extern volatile bool settingsChanged;

// The main loop owns this; the web page shows it.
extern CardList currentCards;

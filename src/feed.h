#pragma once
// Background fetching. A FreeRTOS task owns the providers and calls fetch() on
// their schedule; the main loop only draws what the task last published. A slow
// or hung API can no longer freeze page rotation or the settings page.
#include <Arduino.h>
#include "card.h"

// The provider picked on the settings page, plus an optional second one whose
// cards rotate in after the first one's ("Also show").
constexpr int FEED_SLOTS = 2;

struct FeedSlotStats {
  char     provider[12];    // "" = slot unused
  uint32_t fetches;
  uint32_t failures;
  uint32_t lastFetchAt;     // millis() when the last fetch finished, 0 = never
  uint32_t lastDurationMs;
  bool     lastOk;
  uint32_t lastErrorAt;     // millis() of the most recent error, 0 = none yet
  char     lastError[80];   // most recent error message (kept after a later success)
};

struct FeedSnapshot {
  CardList cards;  // the first provider's cards, then the second one's
  char emptyTitle[16], emptySubtitle[16], emptyDetail[24];  // when there are no cards
  FeedSlotStats stats[FEED_SLOTS];
  uint32_t stackFree;  // fetch task's lowest free stack so far, bytes
};

// Starts the fetch task for these providers (ids from registry.cpp; second may be "").
void feedBegin(const char *primary, const char *secondary);
// Swaps providers and refetches now (call after settings change).
void feedConfigure(const char *primary, const char *secondary);
// Changes whenever a new snapshot is published.
uint32_t feedVersion();
// Copies the latest snapshot. FeedSnapshot is a few KB: keep it static, not on a stack.
void feedRead(FeedSnapshot &out);

// For providers: records why the current fetch went wrong (also printed to Serial).
// Only meaningful from inside Provider::fetch().
void feedError(const char *fmt, ...);

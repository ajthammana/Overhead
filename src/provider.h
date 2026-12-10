#pragma once
#include "card.h"

// The "abstract bean". One implementation per data source.
// To add one (e.g. NYC subway): subclass this, then add one line to
// registry.cpp. Nothing else in the firmware changes.
class Provider {
 public:
  virtual ~Provider() = default;

  // How often the main loop should call fetch(). Live data (planes): seconds.
  // Schedules (trains): could be an hour.
  virtual uint32_t pollIntervalMs() const = 0;

  // Fill `out` with up to MAX_CARDS cards. Return false on network/API error
  // (the screen keeps showing the last good result).
  virtual bool fetch(CardList &out) = 0;

  // Shown when fetch succeeded but nothing matched.
  virtual const char *emptyTitle() const { return "Nothing"; }
  virtual const char *emptySubtitle() const { return "nearby"; }
};

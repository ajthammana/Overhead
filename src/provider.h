#pragma once
#include "card.h"

// A setting a provider needs from the user (stop IDs, an API key...). The
// settings page renders these automatically for whichever provider is selected
// and stores them per provider (see providerSetting() in settings.h).
struct ProviderField {
  const char *key;    // short storage key, e.g. "stops" (provider id + key <= 15 chars)
  const char *label;  // shown on the settings page
  const char *hint;   // help text under the field (may contain HTML links)
  const char *def;    // default value
  bool secret;        // API keys etc.: never shown back on the settings page
};

// The "abstract bean". One implementation per data source.
// To add one: subclass this, then add one line to registry.cpp. Nothing else in
// the firmware changes.
class Provider {
 public:
  virtual ~Provider() = default;

  // How often the main loop should call fetch(). Live data (planes): seconds.
  // Schedules (trains): could be an hour.
  virtual uint32_t pollIntervalMs() const = 0;

  // Fill `out` with up to MAX_CARDS cards. Return false on network/API error
  // (the screen keeps showing the last good result).
  virtual bool fetch(CardList &out) = 0;

  // Shown when fetch succeeded but nothing matched: two lines in the big font,
  // one in the small font (up to 16 characters).
  virtual const char *emptyTitle() const { return "Nothing"; }
  virtual const char *emptySubtitle() const { return "nearby"; }
  virtual void emptyDetail(char *buf, size_t n) const { buf[0] = 0; }

  // User settings this provider needs. Default: none.
  virtual const ProviderField *fields(int &count) const {
    count = 0;
    return nullptr;
  }

  // Optional extra HTML shown under the provider's fields on the settings page
  // (e.g. a station finder).
  virtual String settingsExtraHtml() const { return String(); }
};

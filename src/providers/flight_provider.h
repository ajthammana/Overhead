#pragma once
#include "../provider.h"

// Nearest aircraft from adsb.lol / adsb.fi, routes from adsbdb.
class FlightProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override;
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return "Clear"; }
  const char *emptySubtitle() const override { return "skies"; }
  void emptyDetail(char *buf, size_t n) const override;
};

struct Flight;
// Interrupt priority for a flight (0 = none) under the user's interrupt settings;
// `why` gets a reason worth showing, if any ("SQUAWK 7700").
int flightPriority(const Flight &f, char *why, size_t n);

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

#pragma once
#include "../provider.h"

constexpr const char CITIBIKE_ID[] = "citibike";

// Citi Bike (NYC) dock availability from the public GBFS feeds: bikes, e-bikes
// and free docks at the stations you pick. No key needed.
class CitiBikeProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override { return 60000; }
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return configured_ ? "No" : "Add a"; }
  const char *emptySubtitle() const override { return configured_ ? "stations" : "station"; }
  void emptyDetail(char *buf, size_t n) const override;
  const ProviderField *fields(int &count) const override;
  String settingsExtraHtml() const override;

 private:
  bool configured_ = false;
};

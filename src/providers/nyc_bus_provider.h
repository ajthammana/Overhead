#pragma once
#include "../provider.h"

// Settings id (also the prefix of its stored settings).
constexpr const char NYC_BUS_ID[] = "nycbus";

// NYC buses from MTA Bus Time (SIRI StopMonitoring). Needs a free API key.
class NycBusProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override { return 30000; }
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return configured_ ? "No" : "Add a"; }
  const char *emptySubtitle() const override { return configured_ ? "buses" : "stop"; }
  void emptyDetail(char *buf, size_t n) const override;
  const ProviderField *fields(int &count) const override;

 private:
  bool configured_ = false;
};

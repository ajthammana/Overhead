#pragma once
#include "../provider.h"

constexpr const char FERRY_ID[] = "wsf";

// Washington State Ferries: the next sailings on the routes you pick, from the
// WSDOT Traveler API (free access code).
class FerryProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override { return 60000; }
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return configured_ ? "No" : "Add a"; }
  const char *emptySubtitle() const override { return configured_ ? "sailings" : "route"; }
  void emptyDetail(char *buf, size_t n) const override;
  const ProviderField *fields(int &count) const override;
  String settingsExtraHtml() const override;

 private:
  bool configured_ = false;
};

// "/Date(1702512000000-0800)/" -> unix seconds (0 if it doesn't parse).
long long parseMsDate(const char *s);
// Short name for a WSF terminal id ("SEA" for 7), or nullptr if unknown.
const char *ferryTerminalAbbrev(int id);

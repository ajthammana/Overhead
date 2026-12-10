#pragma once
#include "../provider.h"

// Settings id (also the prefix of its stored settings).
constexpr const char NYC_SUBWAY_ID[] = "nycsub";

// NYC subway arrivals from the MTA's GTFS-realtime feeds (no API key needed).
class NycSubwayProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override { return 30000; }
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return configured_ ? "No" : "Pick a"; }
  const char *emptySubtitle() const override { return configured_ ? "trains" : "station"; }
  void emptyDetail(char *buf, size_t n) const override;
  const ProviderField *fields(int &count) const override;
  String settingsExtraHtml() const override;

 private:
  bool configured_ = false;
};

// For the settings page's station finder: up to `max` stations whose name
// contains `query` (case-insensitive), or nearest to lat/lon if query is empty.
// Writes "id|name|distance_km" lines.
String nycStationSearch(const String &query, double lat, double lon, int max);

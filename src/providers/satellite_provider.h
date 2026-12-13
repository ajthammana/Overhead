#pragma once
#include "../provider.h"

constexpr const char SATELLITE_ID[] = "sats";

// Satellite passes over your location (the ISS by default), computed on the
// board with SGP4 from CelesTrak's orbit data. Shows the next pass on a little
// sky dome: where it rises, the track, and where it is during the pass.
class SatelliteProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override { return 20000; }
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return "No"; }
  const char *emptySubtitle() const override { return "passes"; }
  void emptyDetail(char *buf, size_t n) const override;
  const ProviderField *fields(int &count) const override;
};

// Pure helpers, unit-tested on a PC.
// Sky position (azimuth from north, elevation, degrees) -> point in a dome of
// radius r drawn in a (2r x 2r) box, north up, turned clockwise by rotDeg.
void skyPoint(double azDeg, double elDeg, int r, int rotDeg, int &x, int &y);
// Compass direction for an azimuth: "N", "NE", ...
const char *compass(double azDeg);
// "NOW", "4 MIN", "1H 05" (under 10 h), or a clock time "7:42P".
void formatCountdown(char *buf, size_t n, long secondsAway, long unixWhen);

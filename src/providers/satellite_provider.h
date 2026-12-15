#pragma once
#include "../provider.h"

constexpr const char SATELLITE_ID[] = "sats";

// Satellite passes over your location (the ISS by default), computed on the
// board with SGP4 from CelesTrak's orbit data. Draws the satellite going round
// a little globe centered on your location, with a countdown to the next pass.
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
// The globe view: a disc of radius ORBIT_GLOBE_R centered at (ORBIT_C, ORBIT_C)
// in a 29x29 box, seen from space above ORBIT_VIEW_LAT, north up, from a
// longitude ORBIT_VIEW_FROM_NODE degrees past where the orbit crosses the
// equator northbound, so it always shows as a tilted ring around the Earth.
// The camera stays fixed to the stars: the globe turns under the ring. The orbit
// is drawn at radius ORBIT_R (height exaggerated so it clears the globe).
constexpr int ORBIT_C = 14, ORBIT_GLOBE_R = 9, ORBIT_R = 14;
constexpr double ORBIT_VIEW_LAT = 15, ORBIT_VIEW_FROM_NODE = 60;
constexpr double SIDEREAL_DAY = 86164.09;  // seconds for the Earth to turn once
// Direction (lat, lon in degrees) -> east/north/toward-viewer components of the
// unit vector, for a viewer above (viewLat, viewLon).
void viewVector(double lat, double lon, double viewLat, double viewLon, double &e, double &n,
                double &u);
// A point of the orbit (lat, lon in degrees, lon fixed to the stars rather than
// the turning Earth) -> where it appears in the view, and whether the globe
// hides it.
void orbitPoint(double lat, double lon, double viewLat, double viewLon, int &x, int &y,
                bool &behind);
// Compass direction for an azimuth: "N", "NE", ...
const char *compass(double azDeg);
// Highest latitude (degrees, north or south) from which a satellite ever climbs
// above `minElDeg`, from its TLE line 2 (inclination and mean motion). Hubble's
// low-inclination orbit, for example, never gets above 10 degrees in Seattle.
double reachLatitude(const char *tleLine2, double minElDeg);
// Time until a pass, at most 5 characters: "NOW", "4 MIN", "42MIN", "1H 05",
// "12H40", "2D 3H", "12D".
void formatCountdown(char *buf, size_t n, long secondsAway);

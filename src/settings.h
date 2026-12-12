#pragma once
#include <Arduino.h>

enum FlightFilter : uint8_t {
  FILTER_ALL = 0,          // everything with a callsign
  FILTER_AIRLINES = 1,     // hide private planes (registration callsigns like N55AB)
  FILTER_WITH_ROUTE = 2,   // airlines with a known origin/destination only
};

enum Units : uint8_t {
  UNITS_IMPERIAL = 0,  // ft, mph, mi
  UNITS_AVIATION = 1,  // ft, kt, nm
  UNITS_METRIC   = 2,  // m, km/h, km
};

struct Settings {
  double   lat;
  double   lon;
  uint16_t radiusKm;
  uint32_t maxAltFt;    // 0 = no limit
  uint8_t  brightness;  // 0-255
  uint8_t  units;       // Units
  uint16_t rotateSec;
  String   apiBase;     // readsb-style v2 API base, e.g. https://api.adsb.lol/v2
  String   provider;    // which data source is active, see registry.cpp
  uint8_t  flightFilter; // FlightFilter

  // Display look (Display settings page)
  uint8_t  panelCount;     // 64x32 panels chained side by side (1-4); applied at boot
  uint8_t  contrast;       // 0-100: how much dimmer the small secondary lines are
  bool     airlineColors;  // color callsigns by airline when known
  uint32_t colTitle;       // 0xRRGGBB: callsign (when no airline color)
  uint32_t colRoute;       // route line
  uint32_t colInfo;        // aircraft type
  uint32_t colDist;        // distance
  uint32_t colFooter;      // altitude / speed
  bool     transitMap;     // little route map on transit cards
  uint16_t mapRotate;      // degrees clockwise to turn that map (0 = north up)
};

extern Settings settings;

void settingsLoad();
void settingsSave();
void settingsResetColors();

// Per-provider settings (stop IDs, API keys...), stored as "<providerId>_<key>".
String providerSetting(const char *providerId, const char *key, const char *def = "");
void setProviderSetting(const char *providerId, const char *key, const String &value);

// Distance shown to the user in their chosen units (radius is stored in km).
inline const char *distUnit() {
  return settings.units == UNITS_IMPERIAL ? "mi" : settings.units == UNITS_AVIATION ? "nm" : "km";
}
inline double kmToUser(double km) {
  return settings.units == UNITS_IMPERIAL ? km / 1.609344 : settings.units == UNITS_AVIATION ? km / 1.852 : km;
}
inline double userToKm(double v) {
  return settings.units == UNITS_IMPERIAL ? v * 1.609344 : settings.units == UNITS_AVIATION ? v * 1.852 : v;
}

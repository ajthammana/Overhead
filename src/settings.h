#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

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
  String   provider2;   // more sources whose cards rotate in after, comma-separated ("" = none)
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

  // Night mode: between nightStart and nightEnd (local hours, 0-23) the panel
  // runs at nightBright, or turns off when that is 0.
  bool     nightOn;
  uint8_t  nightStart;
  uint8_t  nightEnd;
  uint8_t  nightBright;
  String   tz;             // POSIX time zone, e.g. "PST8PDT,M3.2.0,M11.1.0"

  // Interrupts: which kinds of things may take over the screen (InterruptKind bits).
  uint8_t  interrupts;
};

enum InterruptKind : uint8_t {
  INTERRUPT_OVERHEAD = 1,   // a plane passing almost straight overhead
  INTERRUPT_RARE = 2,       // emergency squawks and rare aircraft types
  INTERRUPT_SATELLITE = 4,  // a visible satellite pass about to start
  INTERRUPT_LEAVE = 8,      // time to leave for your train or bus (needs a walking time)
};

extern Settings settings;

void settingsLoad();
void settingsSave();
void settingsResetColors();

// Backup/restore: every setting above as JSON. Provider settings are separate
// (see web.cpp), since they live under each provider's own keys.
void settingsToJson(JsonObject out);
void settingsFromJson(JsonObjectConst in);  // missing keys keep their current value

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

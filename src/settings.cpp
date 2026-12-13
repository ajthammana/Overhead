#include "settings.h"
#include "config.h"
#include <Preferences.h>

Settings settings;

static const uint32_t DEF_TITLE = 0x00C8FF, DEF_ROUTE = 0xFFFFFF, DEF_INFO = 0xFFC83C,
                      DEF_DIST = 0x787878, DEF_FOOTER = 0x78DCFF;

void settingsResetColors() {
  settings.contrast = 0;
  settings.airlineColors = true;
  settings.colTitle = DEF_TITLE;
  settings.colRoute = DEF_ROUTE;
  settings.colInfo = DEF_INFO;
  settings.colDist = DEF_DIST;
  settings.colFooter = DEF_FOOTER;
}

static Preferences prefs;

void settingsLoad() {
  prefs.begin("overhead", true);
  settings.lat        = prefs.getDouble("lat", DEFAULT_LAT);
  settings.lon        = prefs.getDouble("lon", DEFAULT_LON);
  settings.radiusKm   = prefs.getUShort("radius", DEFAULT_RADIUS_KM);
  settings.maxAltFt   = prefs.getUInt("maxalt", DEFAULT_MAX_ALT_FT);
  settings.brightness = prefs.getUChar("bright", DEFAULT_BRIGHTNESS);
  settings.units      = prefs.getUChar("units", UNITS_IMPERIAL);
  settings.rotateSec  = prefs.getUShort("rotate", DEFAULT_ROTATE_SEC);
  settings.apiBase    = prefs.getString("api", DEFAULT_API_BASE);
  settings.provider   = prefs.getString("provider", DEFAULT_PROVIDER);
  settings.flightFilter = prefs.getUChar("filter", FILTER_AIRLINES);
  settings.panelCount    = prefs.getUChar("panels", PANEL_CHAIN);
  settings.contrast      = prefs.getUChar("contrast", 0);
  settings.airlineColors = prefs.getBool("airlinecol", true);
  settings.colTitle      = prefs.getUInt("cTitle", DEF_TITLE);
  settings.colRoute      = prefs.getUInt("cRoute", DEF_ROUTE);
  settings.colInfo       = prefs.getUInt("cInfo", DEF_INFO);
  settings.colDist       = prefs.getUInt("cDist", DEF_DIST);
  settings.colFooter     = prefs.getUInt("cFooter", DEF_FOOTER);
  settings.transitMap    = prefs.getBool("tmap", true);
  settings.mapRotate     = prefs.getUShort("maprot", 0) % 360;
  prefs.end();
}

void settingsSave() {
  prefs.begin("overhead", false);
  prefs.putDouble("lat", settings.lat);
  prefs.putDouble("lon", settings.lon);
  prefs.putUShort("radius", settings.radiusKm);
  prefs.putUInt("maxalt", settings.maxAltFt);
  prefs.putUChar("bright", settings.brightness);
  prefs.putUChar("units", settings.units);
  prefs.putUShort("rotate", settings.rotateSec);
  prefs.putString("api", settings.apiBase);
  prefs.putString("provider", settings.provider);
  prefs.putUChar("filter", settings.flightFilter);
  prefs.putUChar("panels", settings.panelCount);
  prefs.putUChar("contrast", settings.contrast);
  prefs.putBool("airlinecol", settings.airlineColors);
  prefs.putUInt("cTitle", settings.colTitle);
  prefs.putUInt("cRoute", settings.colRoute);
  prefs.putUInt("cInfo", settings.colInfo);
  prefs.putUInt("cDist", settings.colDist);
  prefs.putUInt("cFooter", settings.colFooter);
  prefs.putBool("tmap", settings.transitMap);
  prefs.putUShort("maprot", settings.mapRotate);
  prefs.end();
}

static String providerKey(const char *providerId, const char *key) {
  String k = String(providerId) + "_" + key;
  if (k.length() > 15) k = k.substring(0, 15);  // NVS key limit
  return k;
}

String providerSetting(const char *providerId, const char *key, const char *def) {
  String k = providerKey(providerId, key);
  String v = def;
  if (prefs.begin("overhead", true)) {
    if (prefs.isKey(k.c_str())) v = prefs.getString(k.c_str(), def);
    prefs.end();
  }
  return v;
}

void setProviderSetting(const char *providerId, const char *key, const String &value) {
  prefs.begin("overhead", false);
  prefs.putString(providerKey(providerId, key).c_str(), value);
  prefs.end();
}

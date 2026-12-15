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
  settings.provider2  = prefs.getString("provider2", "");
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
  settings.nightOn       = prefs.getBool("nightOn", false);
  settings.nightStart    = prefs.getUChar("nightStart", 23) % 24;
  settings.nightEnd      = prefs.getUChar("nightEnd", 7) % 24;
  settings.nightBright   = prefs.getUChar("nightBright", 0);
  settings.tz            = prefs.getString("tz", DEFAULT_TZ);
  settings.interrupts    = prefs.getUChar("interrupts", INTERRUPT_OVERHEAD | INTERRUPT_RARE | INTERRUPT_SATELLITE | INTERRUPT_LEAVE);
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
  prefs.putString("provider2", settings.provider2);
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
  prefs.putBool("nightOn", settings.nightOn);
  prefs.putUChar("nightStart", settings.nightStart);
  prefs.putUChar("nightEnd", settings.nightEnd);
  prefs.putUChar("nightBright", settings.nightBright);
  prefs.putString("tz", settings.tz);
  prefs.putUChar("interrupts", settings.interrupts);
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

// Keys match the names used on the settings pages where there is one.
void settingsToJson(JsonObject o) {
  o["lat"] = settings.lat;
  o["lon"] = settings.lon;
  o["radiusKm"] = settings.radiusKm;
  o["maxAltFt"] = settings.maxAltFt;
  o["brightness"] = settings.brightness;
  o["units"] = settings.units;
  o["rotateSec"] = settings.rotateSec;
  o["apiBase"] = settings.apiBase;
  o["provider"] = settings.provider;
  o["provider2"] = settings.provider2;
  o["flightFilter"] = settings.flightFilter;
  o["panelCount"] = settings.panelCount;
  o["contrast"] = settings.contrast;
  o["airlineColors"] = settings.airlineColors;
  o["colTitle"] = settings.colTitle;
  o["colRoute"] = settings.colRoute;
  o["colInfo"] = settings.colInfo;
  o["colDist"] = settings.colDist;
  o["colFooter"] = settings.colFooter;
  o["transitMap"] = settings.transitMap;
  o["mapRotate"] = settings.mapRotate;
  o["nightOn"] = settings.nightOn;
  o["nightStart"] = settings.nightStart;
  o["nightEnd"] = settings.nightEnd;
  o["nightBright"] = settings.nightBright;
  o["tz"] = settings.tz;
  o["interrupts"] = settings.interrupts;
}

template <typename T>
static void take(JsonObjectConst in, const char *key, T &field, T lo, T hi) {
  if (in[key].is<T>()) field = constrain(in[key].as<T>(), lo, hi);
}

static void takeString(JsonObjectConst in, const char *key, String &field) {
  if (in[key].is<const char *>()) field = in[key].as<const char *>();
}

void settingsFromJson(JsonObjectConst in) {
  take<double>(in, "lat", settings.lat, -90, 90);
  take<double>(in, "lon", settings.lon, -180, 180);
  take<uint16_t>(in, "radiusKm", settings.radiusKm, 1, 400);
  take<uint32_t>(in, "maxAltFt", settings.maxAltFt, 0, 60000);
  take<uint8_t>(in, "brightness", settings.brightness, 1, 255);
  take<uint8_t>(in, "units", settings.units, 0, 2);
  take<uint16_t>(in, "rotateSec", settings.rotateSec, 2, 60);
  takeString(in, "apiBase", settings.apiBase);
  if (!settings.apiBase.startsWith("https://")) settings.apiBase = DEFAULT_API_BASE;
  takeString(in, "provider", settings.provider);
  takeString(in, "provider2", settings.provider2);
  take<uint8_t>(in, "flightFilter", settings.flightFilter, 0, 2);
  take<uint8_t>(in, "panelCount", settings.panelCount, 1, MAX_PANELS);
  take<uint8_t>(in, "contrast", settings.contrast, 0, 100);
  if (in["airlineColors"].is<bool>()) settings.airlineColors = in["airlineColors"];
  take<uint32_t>(in, "colTitle", settings.colTitle, 0, 0xFFFFFF);
  take<uint32_t>(in, "colRoute", settings.colRoute, 0, 0xFFFFFF);
  take<uint32_t>(in, "colInfo", settings.colInfo, 0, 0xFFFFFF);
  take<uint32_t>(in, "colDist", settings.colDist, 0, 0xFFFFFF);
  take<uint32_t>(in, "colFooter", settings.colFooter, 0, 0xFFFFFF);
  if (in["transitMap"].is<bool>()) settings.transitMap = in["transitMap"];
  take<uint16_t>(in, "mapRotate", settings.mapRotate, 0, 359);
  if (in["nightOn"].is<bool>()) settings.nightOn = in["nightOn"];
  take<uint8_t>(in, "nightStart", settings.nightStart, 0, 23);
  take<uint8_t>(in, "nightEnd", settings.nightEnd, 0, 23);
  take<uint8_t>(in, "nightBright", settings.nightBright, 0, 255);
  takeString(in, "tz", settings.tz);
  take<uint8_t>(in, "interrupts", settings.interrupts, 0, 15);
}

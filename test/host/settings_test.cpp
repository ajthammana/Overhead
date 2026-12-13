// Tests for settings backup/restore (settingsToJson / settingsFromJson).
#include "settings.h"
#include <cstdio>

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
      failures++;                                                      \
    }                                                                  \
  } while (0)

int main() {
  settingsLoad();
  settings.lat = 41.6;
  settings.provider = "nycsub";
  settings.provider2 = "flights";
  settings.nightOn = true;
  settings.nightStart = 22;
  settings.nightBright = 5;
  settings.colTitle = 0x123456;
  settings.tz = "EST5EDT,M3.2.0,M11.1.0";

  JsonDocument doc;
  settingsToJson(doc.to<JsonObject>());
  String text;
  serializeJson(doc, text);

  // Change everything, then restore from the JSON text.
  settingsLoad();
  settings.lat = 0;
  settings.provider = "flights";
  settings.provider2 = "";
  settings.nightOn = false;
  JsonDocument in;
  CHECK(!deserializeJson(in, text.c_str()));
  settingsFromJson(in.as<JsonObjectConst>());
  CHECK(fabs(settings.lat - 41.6) < 1e-5);  // ArduinoJson parses short numbers as float: ~1 m
  CHECK(settings.provider == "nycsub");
  CHECK(settings.provider2 == "flights");
  CHECK(settings.nightOn && settings.nightStart == 22 && settings.nightBright == 5);
  CHECK(settings.colTitle == 0x123456);
  CHECK(settings.tz == "EST5EDT,M3.2.0,M11.1.0");

  // Missing keys are left alone; out-of-range and wrong-typed values are clamped or ignored.
  JsonDocument bad;
  deserializeJson(bad, "{\"rotateSec\": 999, \"nightEnd\": \"x\", \"apiBase\": \"http://evil\", \"lat\": 120}");
  settings.nightEnd = 6;
  settingsFromJson(bad.as<JsonObjectConst>());
  CHECK(settings.rotateSec == 60);
  CHECK(settings.nightEnd == 6);
  CHECK(settings.apiBase.startsWith("https://"));
  CHECK(settings.lat == 90);
  CHECK(settings.provider == "nycsub");

  // Saved and loaded back through (stub) flash.
  settingsSave();
  settings.provider2 = "zzz";
  settingsLoad();
  CHECK(settings.provider2 == "flights");

  if (failures) {
    printf("settings: %d failure(s)\n", failures);
    return 1;
  }
  printf("settings: ok\n");
  return 0;
}

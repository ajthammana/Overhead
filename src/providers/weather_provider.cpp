#include "weather_provider.h"
#include "../net.h"
#include "transit.h"
#include "../settings.h"
#include "../feed.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <math.h>
#include <time.h>

WeatherCode describeWeather(int code, bool isDay) {
  if (code == 0) return {(uint8_t)(isDay ? ICON_SUN : ICON_MOON), "CLEAR"};
  if (code == 1) return {(uint8_t)(isDay ? ICON_SUN : ICON_MOON), "FAIR"};
  if (code == 2) return {ICON_PARTLY, "PTLY CLDY"};
  if (code == 3) return {ICON_CLOUD, "CLOUDY"};
  if (code == 45 || code == 48) return {ICON_FOG, "FOG"};
  if (code >= 51 && code <= 57) return {ICON_RAIN, "DRIZZLE"};
  if (code == 61 || code == 80) return {ICON_RAIN, "LT RAIN"};
  if (code == 63 || code == 81) return {ICON_RAIN, "RAIN"};
  if (code == 65 || code == 82) return {ICON_RAIN, "HVY RAIN"};
  if (code == 66 || code == 67) return {ICON_RAIN, "ICY RAIN"};
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return {ICON_SNOW, "SNOW"};
  if (code >= 95) return {ICON_STORM, "STORMS"};
  return {ICON_CLOUD, ""};
}

void rainMessage(char *buf, size_t n, const float *precip, int steps, bool rainingNow) {
  buf[0] = 0;
  const float WET = 0.1f;  // mm per 15 min
  for (int i = 1; i < steps; i++) {
    bool wet = precip[i] >= WET;
    if (wet != rainingNow) {
      snprintf(buf, n, wet ? "RAIN IN %d MIN" : "DRY IN %d MIN", i * 15);
      return;
    }
  }
}

const char *mountainMessage(float cloud, bool isDay) {
  if (!isDay || cloud < 0) return "";
  if (cloud <= 30) return "MOUNTAIN IS OUT";
  if (cloud >= 70) return "MOUNTAIN HIDING";
  return "MOUNTAIN MAYBE";
}

namespace {

// Mount Rainier and two points on the way there from Seattle: the mountain is
// "out" when the sky along that line is mostly clear.
const float RAINIER_LAT = 46.8529f, RAINIER_LON = -121.7604f;

float kmBetween(float la1, float lo1, float la2, float lo2) {
  float dx = (lo2 - lo1) * cosf((la1 + la2) * 0.5f * 0.0174533f) * 111.32f;
  float dy = (la2 - la1) * 110.57f;
  return sqrtf(dx * dx + dy * dy);
}

bool getJson(const String &url, JsonDocument &doc, JsonDocument &filter) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true);
  http.setTimeout(10000);
  http.setUserAgent("Overhead/1.0");
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    feedError("Weather: HTTP %d", code);
    http.end();
    return false;
  }
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    feedError("Weather: bad response (%s)", err.c_str());
    return false;
  }
  return true;
}

void formatClock(char *buf, size_t n, int64_t when) {
  time_t t = (time_t)when;
  struct tm lt;
  localtime_r(&t, &lt);
  int h12 = lt.tm_hour % 12 ? lt.tm_hour % 12 : 12;
  snprintf(buf, n, "%d:%02d", h12, lt.tm_min);
}

}  // namespace

bool WeatherProvider::fetch(CardList &out) {
  if (WiFi.status() != WL_CONNECTED) return false;
  bool metric = settings.units == UNITS_METRIC;
  char url[400];
  snprintf(url, sizeof(url),
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day,precipitation"
           "&minutely_15=precipitation&forecast_minutely_15=9"
           "&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset&forecast_days=2"
           "&timezone=auto&timeformat=unixtime&temperature_unit=%s",
           settings.lat, settings.lon, metric ? "celsius" : "fahrenheit");

  JsonDocument filter;
  for (const char *k : {"temperature_2m", "weather_code", "is_day", "precipitation", "time"}) filter["current"][k] = true;
  filter["minutely_15"]["precipitation"] = true;
  for (const char *k : {"temperature_2m_max", "temperature_2m_min", "sunrise", "sunset"}) filter["daily"][k] = true;
  JsonDocument doc(psram());
  if (!getJson(url, doc, filter)) return false;

  JsonObject cur = doc["current"];
  if (cur.isNull()) {
    feedError("Weather: no current conditions in response");
    return false;
  }
  bool isDay = (cur["is_day"] | 1) != 0;
  int64_t now = cur["time"] | (int64_t)time(nullptr);
  WeatherCode wc = describeWeather(cur["weather_code"] | 3, isDay);

  out.clear();
  Card &c = out.items[0];
  c = Card();
  c.layout = LAYOUT_CLOCK;
  c.icon = wc.icon;
  strlcpy(c.title, "CLOCK", sizeof(c.title));  // for the settings page list; the screen draws the time
  snprintf(c.subtitle, sizeof(c.subtitle), "%d", (int)lroundf(cur["temperature_2m"] | 0.0f));
  strlcpy(c.infoLeft, wc.text, sizeof(c.infoLeft));

  // Bottom line, most useful first: rain starting/stopping, the mountain,
  // then highs/lows with the next sunrise or sunset.
  float precip[9];
  int steps = 0;
  for (float p : doc["minutely_15"]["precipitation"].as<JsonArray>()) {
    if (steps == 9) break;
    precip[steps++] = p;
  }
  bool raining = (cur["precipitation"] | 0.0f) >= 0.1f;
  if (steps) rainMessage(c.footer, sizeof(c.footer), precip, steps, raining);

  if (!c.footer[0] && kmBetween(settings.lat, settings.lon, RAINIER_LAT, RAINIER_LON) < 150) {
    char murl[300];
    float la = settings.lat, lo = settings.lon;
    snprintf(murl, sizeof(murl),
             "https://api.open-meteo.com/v1/forecast?latitude=%.3f,%.3f,%.3f&longitude=%.3f,%.3f,%.3f"
             "&current=cloud_cover",
             la + (RAINIER_LAT - la) / 3, la + 2 * (RAINIER_LAT - la) / 3, RAINIER_LAT,
             lo + (RAINIER_LON - lo) / 3, lo + 2 * (RAINIER_LON - lo) / 3, RAINIER_LON);
    JsonDocument mf;
    mf.add<JsonObject>()["current"]["cloud_cover"] = true;  // array of locations
    JsonDocument md;
    if (getJson(murl, md, mf)) {
      float sum = 0;
      int n = 0;
      for (JsonObject loc : md.as<JsonArray>()) {
        if (loc["current"]["cloud_cover"].isNull()) continue;
        sum += loc["current"]["cloud_cover"].as<float>();
        n++;
      }
      strlcpy(c.footer, mountainMessage(n ? sum / n : -1, isDay), sizeof(c.footer));
    }
  }

  if (!c.footer[0]) {
    JsonObject daily = doc["daily"];
    int hi = (int)lroundf(daily["temperature_2m_max"][0] | 0.0f);
    int lo = (int)lroundf(daily["temperature_2m_min"][0] | 0.0f);
    int64_t sunrise = daily["sunrise"][0] | (int64_t)0, sunset = daily["sunset"][0] | (int64_t)0;
    int64_t next = now < sunrise ? sunrise : now < sunset ? sunset : (daily["sunrise"][1] | (int64_t)0);
    char when[8] = "";
    if (next) formatClock(when, sizeof(when), next);
    snprintf(c.footer, sizeof(c.footer), "%d/%d %s %s", hi, lo, next == sunset ? "SET" : "RISE", when);
  }

  out.count = 1;
  out.total = 1;
  out.ok = true;
  return true;
}

#pragma once
#include "../provider.h"

constexpr const char WEATHER_ID[] = "weather";

// A clock with the weather from Open-Meteo (no key): temperature, conditions,
// rain starting or stopping soon, highs/lows, sunset. Near Seattle it also says
// whether Mount Rainier is out.
class WeatherProvider : public Provider {
 public:
  uint32_t pollIntervalMs() const override { return 10UL * 60 * 1000; }
  bool fetch(CardList &out) override;
  const char *emptyTitle() const override { return "No"; }
  const char *emptySubtitle() const override { return "weather"; }
};

// Pure helpers, unit-tested on a PC.
struct WeatherCode {
  uint8_t icon;       // WeatherIcon
  const char *text;   // upper case, 9 characters at most (what fits beside the temperature)
};
WeatherCode describeWeather(int wmoCode, bool isDay);
// Rain in the next 15-minute steps: "RAIN IN 30 MIN", "DRY IN 45 MIN", or "" if
// nothing changes. precip[i] is mm in step i (step 0 = now).
void rainMessage(char *buf, size_t n, const float *precip, int steps, bool rainingNow);
// "MOUNTAIN IS OUT" / "MOUNTAIN HIDING" from cloud cover (%) between Seattle and Rainier.
const char *mountainMessage(float avgCloudCover, bool isDay);

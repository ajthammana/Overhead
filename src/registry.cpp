#include "registry.h"
#include "providers/flight_provider.h"
#include "providers/seattle_provider.h"
#include "providers/nyc_subway_provider.h"
#include "providers/nyc_bus_provider.h"
#include "providers/weather_provider.h"
#include "providers/satellite_provider.h"
#include "providers/citibike_provider.h"
#include "providers/ferry_provider.h"

// Add new providers here. First entry is the default.
static const ProviderBinding BINDINGS[] = {
  {"flights", "Nearby flights", [] () -> Provider * { return new FlightProvider(); }},
  {SEATTLE_ID, "Seattle transit (Link, buses)", [] () -> Provider * { return new SeattleTransitProvider(); }},
  {NYC_SUBWAY_ID, "NYC subway", [] () -> Provider * { return new NycSubwayProvider(); }},
  {NYC_BUS_ID, "NYC buses", [] () -> Provider * { return new NycBusProvider(); }},
  {WEATHER_ID, "Clock and weather", [] () -> Provider * { return new WeatherProvider(); }},
  {SATELLITE_ID, "Satellite passes (ISS)", [] () -> Provider * { return new SatelliteProvider(); }},
  {CITIBIKE_ID, "Citi Bike docks (NYC)", [] () -> Provider * { return new CitiBikeProvider(); }},
  {FERRY_ID, "Washington State Ferries", [] () -> Provider * { return new FerryProvider(); }},
};

const ProviderBinding *providerBindings(int &count) {
  count = sizeof(BINDINGS) / sizeof(BINDINGS[0]);
  return BINDINGS;
}

const char *defaultProviderId() { return BINDINGS[0].id; }

Provider *createProvider(const char *id) {
  for (const auto &b : BINDINGS)
    if (strcmp(b.id, id) == 0) return b.create();
  return nullptr;
}

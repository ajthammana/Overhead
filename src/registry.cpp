#include "registry.h"
#include "providers/flight_provider.h"

// Add new providers here. First entry is the default.
static const ProviderBinding BINDINGS[] = {
  {"flights", "Nearby flights", [] () -> Provider * { return new FlightProvider(); }},
  // {"nyc-subway", "NYC subway arrivals", [] () -> Provider * { return new GtfsProvider(...); }},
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

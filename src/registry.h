#pragma once
#include "provider.h"

// The "module": binds a string id (stored in settings) to a factory.
struct ProviderBinding {
  const char *id;            // stored in settings, e.g. "flights"
  const char *label;         // shown on the settings page
  Provider *(*create)();     // factory
};

const ProviderBinding *providerBindings(int &count);
const char *defaultProviderId();

// Returns nullptr for an unknown id.
Provider *createProvider(const char *id);

#pragma once
// Shared helpers for fetching JSON over HTTPS.
#include <ArduinoJson.h>
#include <stdlib.h>
#ifdef ARDUINO_ARCH_ESP32
#include <esp_heap_caps.h>
#endif

// Puts a JsonDocument's memory in PSRAM when the board has it. ArduinoJson
// allocates in small blocks, which the ESP32 otherwise keeps in internal RAM,
// and a big response (a wide flight radius) can use up internal RAM that the
// display and TLS need. Falls back to normal memory without PSRAM.
struct PsramAllocator : ArduinoJson::Allocator {
  void *allocate(size_t n) override {
#ifdef ARDUINO_ARCH_ESP32
    if (void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return p;
#endif
    return malloc(n);
  }
  void deallocate(void *p) override { free(p); }  // free() works for either kind
  void *reallocate(void *p, size_t n) override {
#ifdef ARDUINO_ARCH_ESP32
    if (void *q = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return q;
#endif
    return realloc(p, n);
  }
};

inline ArduinoJson::Allocator *psram() {
  static PsramAllocator a;
  return &a;
}

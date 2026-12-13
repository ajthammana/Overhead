#pragma once
#include <Arduino.h>
#define WL_CONNECTED 3
struct WiFiClient : Client {
  int read(uint8_t *, size_t) override { return 0; }
  int read() override { return -1; }
  int available() override { return 0; }
  uint8_t connected() override { return 0; }
};
struct WiFiStub { int status() { return WL_CONNECTED; } };
static WiFiStub WiFi;

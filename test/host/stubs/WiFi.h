#pragma once
#include <Arduino.h>
#define WL_CONNECTED 3
struct WiFiClient : Stream { int read(uint8_t*,size_t){return 0;} int read() override {return -1;} int available() override {return 0;} bool connected(){return false;} };
struct WiFiStub{ int status(){return WL_CONNECTED;} } ; static WiFiStub WiFi;

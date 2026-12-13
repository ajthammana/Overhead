#pragma once
#include <WiFi.h>
struct HTTPClient { void useHTTP10(bool){} void setTimeout(int){} void setUserAgent(const char*){} bool begin(WiFiClient&,const String&){return true;} int GET(){return 200;} void end(){} WiFiClient c; Stream& getStream(){return c;} WiFiClient* getStreamPtr(){return &c;} String errorToString(int){return "";} };

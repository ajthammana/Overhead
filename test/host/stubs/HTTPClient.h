#pragma once
#include <WiFi.h>
// Compiles the providers on a PC; never actually talks to the network.
struct HTTPClient {
  WiFiClient c;
  void useHTTP10(bool) {}
  void setReuse(bool) {}
  void collectHeaders(const char **, size_t) {}
  String header(const char *) { return String(); }
  void setTimeout(int) {}
  void setUserAgent(const char *) {}
  void addHeader(const char *, const char *) {}
  bool begin(WiFiClient &, const String &) { return true; }
  int GET() { return 200; }
  void end() {}
  Stream &getStream() { return c; }
  WiFiClient *getStreamPtr() { return &c; }
  String getString() { return String(); }
  String errorToString(int) { return String(); }
};

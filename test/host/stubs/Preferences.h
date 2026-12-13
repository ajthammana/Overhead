#pragma once
// In-memory Preferences (NVS) so settings code can be tested. Values are kept
// as strings in one shared map, which is all the tests need.
#include <Arduino.h>
#include <map>
#include <string>
std::map<std::string, std::string> &prefsStore();
struct Preferences {
  bool begin(const char *, bool) { return true; }
  void end() {}
  bool isKey(const char *k) { return prefsStore().count(k) > 0; }
  std::string get(const char *k, const std::string &d) { auto &m = prefsStore(); auto it = m.find(k); return it == m.end() ? d : it->second; }
  String getString(const char *k, const char *d) { return String(get(k, d ? d : "")); }
  String getString(const char *k, const String &d) { return String(get(k, d.s)); }
  double getDouble(const char *k, double d) { return isKey(k) ? atof(get(k, "").c_str()) : d; }
  unsigned short getUShort(const char *k, unsigned short d) { return isKey(k) ? atoi(get(k, "").c_str()) : d; }
  unsigned getUInt(const char *k, unsigned d) { return isKey(k) ? strtoul(get(k, "").c_str(), 0, 10) : d; }
  unsigned char getUChar(const char *k, unsigned char d) { return isKey(k) ? atoi(get(k, "").c_str()) : d; }
  bool getBool(const char *k, bool d) { return isKey(k) ? get(k, "") == "1" : d; }
  void putString(const char *k, const String &v) { prefsStore()[k] = v.s; }
  void putDouble(const char *k, double v) { prefsStore()[k] = std::to_string(v); }
  void putUShort(const char *k, unsigned short v) { prefsStore()[k] = std::to_string(v); }
  void putUInt(const char *k, unsigned v) { prefsStore()[k] = std::to_string(v); }
  void putUChar(const char *k, unsigned char v) { prefsStore()[k] = std::to_string(v); }
  void putBool(const char *k, bool v) { prefsStore()[k] = v ? "1" : "0"; }
};

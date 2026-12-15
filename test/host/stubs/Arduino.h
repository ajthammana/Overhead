#pragma once
// Just enough of the Arduino core to compile Overhead's portable code on a PC
// for tests and layout previews. Not a general-purpose emulation.
#define PROGMEM
#include "Print.h"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cctype>
#include <string>
#include <algorithm>
using std::min;
using std::max;
#define DEG_TO_RAD 0.017453292519943295
#define radians(x) ((x) * DEG_TO_RAD)
template <class T, class L, class H> T constrain(T a, L l, H h) { return a < l ? (T)l : (a > h ? (T)h : a); }
// glibc 2.38+ and macOS already have these.
#if !(defined(__APPLE__) || (defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 38))))
inline size_t strlcpy(char *d, const char *s, size_t n) {
  size_t l = strlen(s);
  if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; }
  return l;
}
inline size_t strlcat(char *d, const char *s, size_t n) { size_t dl = strlen(d); return dl + strlcpy(d + dl, s, n > dl ? n - dl : 0); }
#endif
extern unsigned long g_millis;  // tests can move the clock
inline unsigned long millis() { return g_millis; }
inline void delay(unsigned long) {}
class __FlashStringHelper;
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))
class String {
 public:
  std::string s;
  String() {}
  String(const char *c) : s(c ? c : "") {}
  String(const std::string &x) : s(x) {}
  String(const __FlashStringHelper *f) : s(reinterpret_cast<const char *>(f)) {}
  String(int v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  String(float v, int d = 2) { char b[32]; snprintf(b, 32, "%.*f", d, v); s = b; }
  String(double v, int d = 2) { char b[32]; snprintf(b, 32, "%.*f", d, v); s = b; }
  unsigned length() const { return s.size(); }
  const char *c_str() const { return s.c_str(); }
  long toInt() const { return atol(s.c_str()); }
  double toDouble() const { return atof(s.c_str()); }
  int indexOf(char c, unsigned from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  int indexOf(const String &x) const { auto p = s.find(x.s); return p == std::string::npos ? -1 : (int)p; }
  String substring(unsigned a, unsigned b) const { return s.substr(a, b - a); }
  String substring(unsigned a) const { return s.substr(a); }
  void trim() {
    size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    s = a == std::string::npos ? "" : s.substr(a, b - a + 1);
  }
  bool equalsIgnoreCase(const String &o) const {
    return s.size() == o.s.size() && std::equal(s.begin(), s.end(), o.s.begin(), [](char a, char b) { return tolower(a) == tolower(b); });
  }
  void toUpperCase() { for (auto &c : s) c = toupper(c); }
  void toLowerCase() { for (auto &c : s) c = tolower(c); }
  char operator[](unsigned i) const { return s[i]; }
  String &operator+=(const String &o) { s += o.s; return *this; }
  String &operator+=(const char *o) { s += o; return *this; }
  String &operator+=(char c) { s += c; return *this; }
  bool operator==(const String &o) const { return s == o.s; }
  bool operator==(const char *o) const { return s == o; }
  bool operator!=(const String &o) const { return s != o.s; }
  bool startsWith(const char *p) const { return s.rfind(p, 0) == 0; }
  bool concat(const char *p, unsigned n) { s.append(p, n); return true; }  // ArduinoJson writes into Strings this way
  bool concat(const char *p) { s += p; return true; }
  bool concat(char c) { s += c; return true; }
};
inline String operator+(const String &a, const String &b) { return a.s + b.s; }
inline String operator+(const String &a, const char *b) { return a.s + b; }
inline String operator+(const char *a, const String &b) { return std::string(a) + b.s; }
struct Stream : Print {
  size_t write(uint8_t) override { return 1; }
  virtual int read() { return -1; }
  virtual int available() { return 0; }
  virtual size_t readBytes(char *b, size_t n) {  // like Arduino's: read() until n bytes or no more
    size_t k = 0;
    int c;
    while (k < n && (c = read()) >= 0) b[k++] = (char)c;
    return k;
  }
  virtual int peek() { return -1; }
};
// Network client interface (WiFiClient implements it on the board).
struct Client : Stream {
  virtual int read(uint8_t *buf, size_t n) = 0;
  int read() override = 0;
  virtual uint8_t connected() = 0;
};
// FreeRTOS bits the firmware uses outside feed.cpp.
inline void vTaskDelay(int) {}
#define pdMS_TO_TICKS(ms) (ms)
struct SerialStub {
  template <class... A> void printf(const char *f, A... a) { ::printf(f, a...); }
  void println(const char *s) { puts(s); }
};
static SerialStub Serial;

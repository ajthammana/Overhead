#include "json_stream.h"

bool BufferedStream::fill() {
  if (pos_ < len_) return true;
  uint32_t start = millis();
  while (millis() - start < timeout_) {
    int n = src_.available();
    if (n > 0) {
      len_ = src_.read(buf_, n < (int)sizeof(buf_) ? n : (int)sizeof(buf_));
      pos_ = 0;
      if (len_ > 0) return true;
    } else if (!src_.connected()) {
      return false;  // closed and drained
    }
    delay(1);
  }
  return false;
}

bool seekArray(Stream &s, const char *key) {
  // Watch for "key" (quotes included), then expect optional spaces, ':' and '['.
  char pattern[40];
  snprintf(pattern, sizeof(pattern), "\"%s\"", key);
  size_t plen = strlen(pattern), matched = 0;
  int c;
  while ((c = s.read()) >= 0) {
    if ((char)c == pattern[matched]) {
      if (++matched < plen) continue;
      while ((c = s.read()) >= 0 && (c == ' ' || c == ':' || c == '\n' || c == '\r' || c == '\t')) {}
      if (c == '[') return true;
      matched = 0;
    } else {
      matched = (char)c == pattern[0] ? 1 : 0;
    }
  }
  return false;
}

bool nextElement(Stream &s, JsonDocument &doc, JsonDocument &filter) {
  int c;
  while ((c = s.peek()) >= 0 && (c == ' ' || c == ',' || c == '\n' || c == '\r' || c == '\t')) s.read();
  if (c < 0 || c == ']') return false;
  return !deserializeJson(doc, s, DeserializationOption::Filter(filter));
}

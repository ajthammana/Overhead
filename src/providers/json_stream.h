#pragma once
// Helpers for walking very large JSON responses (bike share feeds run to
// hundreds of KB) without holding them in memory: buffer the network stream,
// skip ahead to an array, then parse it one element at a time.
#include <Arduino.h>
#include <ArduinoJson.h>

// A Stream that reads ahead in 512-byte chunks (byte-at-a-time reads from a TLS
// client are slow). Ends when the connection closes or after `timeoutMs` of silence.
class BufferedStream : public Stream {
 public:
  BufferedStream(Client &src, uint32_t timeoutMs = 8000) : src_(src), timeout_(timeoutMs) {}
  int available() override { return (len_ - pos_) + src_.available(); }
  int read() override { return fill() ? buf_[pos_++] : -1; }
  int peek() override { return fill() ? buf_[pos_] : -1; }
  size_t write(uint8_t) override { return 0; }

 private:
  bool fill();
  Client &src_;
  uint32_t timeout_;
  uint8_t buf_[512];
  int len_ = 0, pos_ = 0;
};

// Reads up to and including the '[' that opens the array named `key` (the
// first match of "key" followed by ':' and '['). Returns false if not found.
bool seekArray(Stream &s, const char *key);

// After seekArray: parses the next element into `doc` (with `filter`). Returns
// false at the end of the array or on bad data.
bool nextElement(Stream &s, JsonDocument &doc, JsonDocument &filter);

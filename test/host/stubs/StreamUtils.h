#pragma once
#include <Arduino.h>
// The PC build never sees a chunked reply; pass the stream straight through.
struct ChunkDecodingStream : Stream {
  Stream &s;
  explicit ChunkDecodingStream(Stream &t) : s(t) {}
  int available() override { return s.available(); }
  int read() override { return s.read(); }
  int peek() override { return s.peek(); }
  size_t write(uint8_t c) override { return s.write(c); }
};

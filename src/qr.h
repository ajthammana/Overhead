#pragma once
// A tiny QR code encoder for one job: a URL like "HTTP://192.168.1.20/" on a
// 64x32 panel. Version 1 (21x21 modules), error correction level L, alphanumeric
// mode (digits, A-Z and " $%*+-./:"), so up to 25 characters. Write URLs in
// upper case: QR alphanumeric mode has no lower case, and phones accept
// "HTTP://" just fine. No Arduino dependencies, so it can be tested on a PC.
#include <stdint.h>

constexpr int QR_SIZE = 21;

struct QrCode {
  uint8_t modules[QR_SIZE][QR_SIZE];  // [y][x], 1 = dark
};

// Returns false if `text` is too long or has characters alphanumeric mode can't hold.
bool qrEncode(const char *text, QrCode &out);

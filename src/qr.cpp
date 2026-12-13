// Follows the structure of Project Nayuki's QR Code generator (MIT), cut down
// to version 1, error correction level L, alphanumeric mode.
#include "qr.h"
#include <string.h>
#include <stdlib.h>

namespace {

const char ALNUM[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
constexpr int N = QR_SIZE;
constexpr int DATA_CW = 19;  // version 1-L
constexpr int ECC_CW = 7;

struct Grid {
  uint8_t dark[N][N];
  uint8_t func[N][N];  // function patterns (finders, timing, format) aren't masked
};

void setFunc(Grid &g, int x, int y, bool d) {
  g.dark[y][x] = d;
  g.func[y][x] = 1;
}

// --- Reed-Solomon over GF(2^8), polynomial 0x11D ---

uint8_t gfMul(uint8_t x, uint8_t y) {
  int z = 0;
  for (int i = 7; i >= 0; i--) {
    z = (z << 1) ^ ((z >> 7) * 0x11D);
    z ^= ((y >> i) & 1) * x;
  }
  return (uint8_t)z;
}

void rsDivisor(uint8_t div[ECC_CW]) {
  memset(div, 0, ECC_CW);
  div[ECC_CW - 1] = 1;
  uint8_t root = 1;
  for (int i = 0; i < ECC_CW; i++) {
    for (int j = 0; j < ECC_CW; j++) {
      div[j] = gfMul(div[j], root);
      if (j + 1 < ECC_CW) div[j] ^= div[j + 1];
    }
    root = gfMul(root, 0x02);
  }
}

void rsRemainder(const uint8_t *data, int len, const uint8_t div[ECC_CW], uint8_t out[ECC_CW]) {
  memset(out, 0, ECC_CW);
  for (int i = 0; i < len; i++) {
    uint8_t f = data[i] ^ out[0];
    memmove(out, out + 1, ECC_CW - 1);
    out[ECC_CW - 1] = 0;
    for (int j = 0; j < ECC_CW; j++) out[j] ^= gfMul(div[j], f);
  }
}

// --- Function patterns ---

void drawFinder(Grid &g, int cx, int cy) {
  for (int dy = -4; dy <= 4; dy++)
    for (int dx = -4; dx <= 4; dx++) {
      int x = cx + dx, y = cy + dy;
      if (x < 0 || x >= N || y < 0 || y >= N) continue;
      int dist = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
      setFunc(g, x, y, dist != 2 && dist != 4);
    }
}

void drawFormat(Grid &g, int mask) {
  int data = (1 << 3) | mask;  // level L = 01
  int rem = data;
  for (int i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
  int bits = ((data << 10) | rem) ^ 0x5412;
  auto bit = [&](int i) { return ((bits >> i) & 1) != 0; };
  for (int i = 0; i <= 5; i++) setFunc(g, 8, i, bit(i));
  setFunc(g, 8, 7, bit(6));
  setFunc(g, 8, 8, bit(7));
  setFunc(g, 7, 8, bit(8));
  for (int i = 9; i < 15; i++) setFunc(g, 14 - i, 8, bit(i));
  for (int i = 0; i < 8; i++) setFunc(g, N - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; i++) setFunc(g, 8, N - 15 + i, bit(i));
  setFunc(g, 8, N - 8, true);  // the always-dark module
}

bool maskBit(int mask, int x, int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

void applyMask(Grid &g, int mask) {
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++)
      if (!g.func[y][x] && maskBit(mask, x, y)) g.dark[y][x] ^= 1;
}

// --- Mask penalty (the standard's four rules) ---

void addHistory(int run, int hist[7]) {
  if (hist[0] == 0) run += N;  // light border before the first run
  memmove(hist + 1, hist, 6 * sizeof(int));
  hist[0] = run;
}

int countFinderLike(const int h[7]) {
  int n = h[1];
  bool core = n > 0 && h[2] == n && h[3] == n * 3 && h[4] == n && h[5] == n;
  return (core && h[0] >= n * 4 && h[6] >= n ? 1 : 0) + (core && h[6] >= n * 4 && h[0] >= n ? 1 : 0);
}

int terminate(bool color, int run, int hist[7]) {
  if (color) {
    addHistory(run, hist);
    run = 0;
  }
  run += N;
  addHistory(run, hist);
  return countFinderLike(hist);
}

long penalty(const Grid &g) {
  long result = 0;
  for (int pass = 0; pass < 2; pass++) {  // rows, then columns
    for (int a = 0; a < N; a++) {
      bool color = false;
      int run = 0, hist[7] = {0};
      for (int b = 0; b < N; b++) {
        bool d = pass == 0 ? g.dark[a][b] : g.dark[b][a];
        if (d == color) {
          run++;
          if (run == 5) result += 3;
          else if (run > 5) result++;
        } else {
          addHistory(run, hist);
          if (!color) result += countFinderLike(hist) * 40;
          color = d;
          run = 1;
        }
      }
      result += terminate(color, run, hist) * 40;
    }
  }
  for (int y = 0; y < N - 1; y++)
    for (int x = 0; x < N - 1; x++) {
      uint8_t c = g.dark[y][x];
      if (c == g.dark[y][x + 1] && c == g.dark[y + 1][x] && c == g.dark[y + 1][x + 1]) result += 3;
    }
  int dark = 0;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) dark += g.dark[y][x];
  int total = N * N;
  int k = (abs(dark * 20 - total * 10) + total - 1) / total - 1;
  result += k * 10;
  return result;
}

}  // namespace

bool qrEncode(const char *text, QrCode &out) {
  int len = strlen(text);
  if (len > 25) return false;

  // Data bits: mode, length, pairs of characters in 11 bits, a lone last one in 6.
  uint8_t data[DATA_CW + ECC_CW];
  memset(data, 0, sizeof(data));
  int nbits = 0;
  auto put = [&](uint32_t v, int n) {
    for (int i = n - 1; i >= 0; i--, nbits++)
      if ((v >> i) & 1) data[nbits >> 3] |= 0x80 >> (nbits & 7);
  };
  int vals[25];
  for (int i = 0; i < len; i++) {
    const char *p = strchr(ALNUM, text[i]);
    if (!p || !text[i]) return false;
    vals[i] = p - ALNUM;
  }
  put(0x2, 4);
  put(len, 9);
  for (int i = 0; i + 1 < len; i += 2) put(vals[i] * 45 + vals[i + 1], 11);
  if (len % 2) put(vals[len - 1], 6);
  int cap = DATA_CW * 8;
  put(0, cap - nbits < 4 ? cap - nbits : 4);  // terminator
  if (nbits % 8) put(0, 8 - nbits % 8);
  for (uint8_t pad = 0xEC; nbits < cap; pad ^= 0xEC ^ 0x11) put(pad, 8);

  uint8_t div[ECC_CW];
  rsDivisor(div);
  rsRemainder(data, DATA_CW, div, data + DATA_CW);

  static Grid g;
  memset(&g, 0, sizeof(g));
  for (int i = 0; i < N; i++) {
    setFunc(g, 6, i, i % 2 == 0);
    setFunc(g, i, 6, i % 2 == 0);
  }
  drawFinder(g, 3, 3);
  drawFinder(g, N - 4, 3);
  drawFinder(g, 3, N - 4);
  drawFormat(g, 0);  // reserves the format areas

  // Codewords zigzag up and down two columns at a time, right to left.
  int i = 0, total = (DATA_CW + ECC_CW) * 8;
  for (int right = N - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;  // skip the vertical timing column
    for (int vert = 0; vert < N; vert++)
      for (int j = 0; j < 2; j++) {
        int x = right - j;
        bool upward = ((right + 1) & 2) == 0;
        int y = upward ? N - 1 - vert : vert;
        if (!g.func[y][x] && i < total) {
          g.dark[y][x] = (data[i >> 3] >> (7 - (i & 7))) & 1;
          i++;
        }
      }
  }

  int best = 0;
  long bestScore = -1;
  for (int m = 0; m < 8; m++) {
    applyMask(g, m);
    drawFormat(g, m);
    long s = penalty(g);
    if (bestScore < 0 || s < bestScore) {
      bestScore = s;
      best = m;
    }
    applyMask(g, m);  // undo
  }
  applyMask(g, best);
  drawFormat(g, best);
  memcpy(out.modules, g.dark, sizeof(out.modules));
  return true;
}

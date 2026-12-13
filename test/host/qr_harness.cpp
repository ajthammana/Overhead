// Writes the QR code for argv[1] as a scaled-up PGM image (argv[2]) for qr_test.py.
#include "qr.h"
#include <cstdio>

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  QrCode q;
  if (!qrEncode(argv[1], q)) return 1;
  const int S = 10, B = 4, W = (QR_SIZE + 2 * B) * S;
  FILE *f = fopen(argv[2], "wb");
  fprintf(f, "P5 %d %d 255\n", W, W);
  for (int y = 0; y < W; y++)
    for (int x = 0; x < W; x++) {
      int mx = x / S - B, my = y / S - B;
      bool dark = mx >= 0 && my >= 0 && mx < QR_SIZE && my < QR_SIZE && q.modules[my][mx];
      fputc(dark ? 0 : 255, f);
    }
  fclose(f);
  return 0;
}

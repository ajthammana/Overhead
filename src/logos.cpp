#include "logos.h"
#include <LittleFS.h>

// All logos live in one file, /logos.pak (see tools/make_logos.py):
//   "LOG2" | uint16 count | count x Entry (sorted by code) | RGB565 image data
// The entry index stays in RAM (12 bytes per logo); images are read on demand.

struct __attribute__((packed)) Entry {
  char     code[4];
  uint8_t  w, h;
  uint16_t reserved;
  uint32_t offset;
};

static File pak;
static uint16_t count = 0;
static Entry *index_ = nullptr;

void logosBegin() {
  // true = format if empty, so a board flashed without logos still boots.
  if (!LittleFS.begin(true)) {
    Serial.println("[logos] LittleFS mount failed; logos disabled");
    return;
  }
  pak = LittleFS.open("/logos.pak", "r");
  if (!pak) {
    Serial.println("[logos] no /logos.pak (run tools/make_logos.py + Upload Filesystem Image)");
    return;
  }
  char magic[4];
  uint16_t n = 0;
  if (pak.read((uint8_t *)magic, 4) != 4 || memcmp(magic, "LOG2", 4) != 0 ||
      pak.read((uint8_t *)&n, 2) != 2 || n == 0) {
    Serial.println("[logos] logos.pak is missing or from an old version; rerun make_logos.py");
    pak.close();
    return;
  }
  size_t bytes = (size_t)n * sizeof(Entry);
  index_ = (Entry *)malloc(bytes);
  if (!index_ || pak.read((uint8_t *)index_, bytes) != bytes) {
    Serial.println("[logos] could not read logo index");
    free(index_);
    index_ = nullptr;
    pak.close();
    return;
  }
  count = n;
  Serial.printf("[logos] %u logos loaded\n", count);
}

static const Entry *findCode(const char *key) {
  char k[4] = {0, 0, 0, 0};
  strncpy(k, key, 4);
  int lo = 0, hi = (int)count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int cmp = memcmp(index_[mid].code, k, 4);
    if (cmp == 0) return &index_[mid];
    if (cmp < 0) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

bool logoLoad(const char *key, uint16_t *pixels, uint8_t &w, uint8_t &h) {
  if (!count || !key || !key[0]) return false;
  const Entry *e = findCode(key);
  if (!e || e->w == 0 || e->h == 0 || e->w > LOGO_MAX_W || e->h > LOGO_MAX_H) return false;
  size_t bytes = (size_t)e->w * e->h * sizeof(uint16_t);
  if (!pak.seek(e->offset)) return false;
  if (pak.read((uint8_t *)pixels, bytes) != bytes) return false;
  w = e->w;
  h = e->h;
  return true;
}

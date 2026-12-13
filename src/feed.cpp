#include "feed.h"
#include "registry.h"
#include <stdarg.h>

namespace {

struct Slot {
  char id[12] = "";
  Provider *provider = nullptr;
  CardList cards;          // last good result
  bool fetched = false;    // at least one fetch attempted since configuring
  uint32_t nextAt = 0;
  FeedSlotStats stats;
};

SemaphoreHandle_t lock;
TaskHandle_t task;

// Owned by the fetch task.
Slot slots[FEED_SLOTS];
int current = -1;           // slot being fetched, for feedError()
bool errorReported = false;  // feedError() was called during the current fetch

// Shared, guarded by `lock`.
FeedSnapshot snap;
volatile uint32_t version = 0;
char wantIds[FEED_SLOTS][12];
bool reconfigure = true;

void setup(Slot &s, const char *id) {
  if (s.provider && !strcmp(s.id, id)) {
    s.fetched = false;  // same provider: just refetch now
    return;
  }
  delete s.provider;
  s.provider = id[0] ? createProvider(id) : nullptr;
  strlcpy(s.id, s.provider ? id : "", sizeof(s.id));
  s.cards.clear();
  s.fetched = false;
  memset(&s.stats, 0, sizeof(s.stats));
  strlcpy(s.stats.provider, s.id, sizeof(s.stats.provider));
}

void publish() {
  // Build the combined list outside the lock, then swap it in.
  static FeedSnapshot next;
  next.cards.clear();
  next.cards.ok = true;
  for (int i = 0; i < FEED_SLOTS; i++) {
    const Slot &s = slots[i];
    next.stats[i] = s.stats;
    if (!s.provider) continue;
    for (int k = 0; k < s.cards.count && next.cards.count < MAX_SHOWN; k++)
      next.cards.items[next.cards.count++] = s.cards.items[k];
    next.cards.total += s.cards.total;
    if (s.fetched && !s.cards.ok) next.cards.ok = false;
  }
  const Provider *p = slots[0].provider;
  strlcpy(next.emptyTitle, p ? p->emptyTitle() : "Nothing", sizeof(next.emptyTitle));
  strlcpy(next.emptySubtitle, p ? p->emptySubtitle() : "to show", sizeof(next.emptySubtitle));
  next.emptyDetail[0] = 0;
  if (p) p->emptyDetail(next.emptyDetail, sizeof(next.emptyDetail));
  next.stackFree = uxTaskGetStackHighWaterMark(nullptr);

  xSemaphoreTake(lock, portMAX_DELAY);
  snap = next;
  version++;
  xSemaphoreGive(lock);
}

void run(void *) {
  static CardList fresh;  // static: ~2.5 KB
  for (;;) {
    char ids[FEED_SLOTS][12];
    bool reconf = false;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (reconfigure) {
      reconfigure = false;
      reconf = true;
      memcpy(ids, wantIds, sizeof(ids));
    }
    xSemaphoreGive(lock);
    if (reconf) {
      for (int i = 0; i < FEED_SLOTS; i++) setup(slots[i], ids[i]);
      publish();
    }

    for (int i = 0; i < FEED_SLOTS; i++) {
      Slot &s = slots[i];
      if (!s.provider) continue;
      if (s.fetched && (int32_t)(millis() - s.nextAt) < 0) continue;

      current = i;
      errorReported = false;
      uint32_t t0 = millis();
      fresh.clear();
      bool ok = s.provider->fetch(fresh);
      current = -1;

      FeedSlotStats &st = s.stats;
      st.fetches++;
      st.lastFetchAt = millis();
      st.lastDurationMs = st.lastFetchAt - t0;
      st.lastOk = ok;
      if (ok) {
        s.cards = fresh;
      } else {
        st.failures++;
        s.cards.ok = false;  // keep showing the last good cards
        if (!errorReported) {  // failed without saying why
          st.lastErrorAt = millis();
          strlcpy(st.lastError, "Fetch failed (no details)", sizeof(st.lastError));
        }
      }
      s.fetched = true;
      s.nextAt = millis() + s.provider->pollIntervalMs();
      Serial.printf("[feed] %s: %d cards, %d matched, ok=%d, %lu ms\n", s.id, s.cards.count, s.cards.total,
                    ok, (unsigned long)st.lastDurationMs);
      publish();
    }
    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

}  // namespace

void feedConfigure(const char *primary, const char *also) {
  char ids[FEED_SLOTS][12] = {};
  strlcpy(ids[0], primary ? primary : "", sizeof(ids[0]));
  // "weather, flights" -> next slots, skipping blanks and repeats.
  int n = 1;
  const char *p = also ? also : "";
  while (*p && n < FEED_SLOTS) {
    char id[12];
    int len = 0;
    while (*p == ' ' || *p == ',') p++;
    while (*p && *p != ',' && len < 11) id[len++] = *p++;
    while (*p && *p != ',') p++;
    while (len && id[len - 1] == ' ') len--;
    id[len] = 0;
    if (!len) continue;
    bool dup = false;
    for (int i = 0; i < n; i++) dup |= !strcmp(ids[i], id);
    if (!dup) strlcpy(ids[n++], id, sizeof(ids[0]));
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  memcpy(wantIds, ids, sizeof(wantIds));
  reconfigure = true;
  xSemaphoreGive(lock);
}

void feedBegin(const char *primary, const char *also) {
  lock = xSemaphoreCreateMutex();
  feedConfigure(primary, also);
  // Core 0 alongside Wi-Fi; drawing and the web server stay on core 1. The stack
  // holds a TLS handshake plus JSON parsing, hence 16 KB.
  xTaskCreatePinnedToCore(run, "fetch", 16384, nullptr, 1, &task, 0);
}

uint32_t feedVersion() { return version; }

void feedRead(FeedSnapshot &out) {
  xSemaphoreTake(lock, portMAX_DELAY);
  out = snap;
  xSemaphoreGive(lock);
}

void feedError(const char *fmt, ...) {
  char buf[sizeof(FeedSlotStats::lastError)];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.printf("[feed] %s\n", buf);
  if (current < 0) return;
  FeedSlotStats &st = slots[current].stats;
  strlcpy(st.lastError, buf, sizeof(st.lastError));
  st.lastErrorAt = millis();
  errorReported = true;
}

// Runs the GTFS-rt decoder over a file and prints what it found, one line each,
// for gtfsrt_test.py to compare against what it put in the feed.
//   gtfsrt_harness trips  <feed.pb> [byte limit]   arrivals at stops starting "A27"
//   gtfsrt_harness alerts <feed.pb>
#include "providers/gtfsrt.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

struct FileSource : ByteSource {
  FILE *f;
  size_t limit, n = 0;
  int read() override {
    if (n >= limit) return -1;
    int c = fgetc(f);
    if (c == EOF) return -1;
    n++;
    return c;
  }
};

static bool matchA27(const char *stop, void *) { return strncmp(stop, "A27", 3) == 0; }
static void printArrival(const GtfsRtArrival &a, void *) {
  printf("%s %s %s %lld %d\n", a.route, a.stopId, a.lastStop, (long long)a.time, a.stopsAway);
}
static void printAlert(const GtfsRtAlert &a, void *) {
  for (int i = 0; i < a.nroutes; i++) printf("%s%s", i ? "," : "", a.routes[i]);
  printf("|%s\n", a.header);
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  FileSource src;
  src.f = fopen(argv[2], "rb");
  if (!src.f) return 2;
  src.limit = argc > 3 ? strtoul(argv[3], nullptr, 10) : (size_t)-1;
  bool ok;
  if (!strcmp(argv[1], "alerts")) {
    ok = gtfsrtDecodeAlerts(src, printAlert, nullptr);
  } else {
    uint64_t header = 0;
    ok = gtfsrtDecode(src, matchA27, printArrival, nullptr, header);
  }
  printf("ok=%d\n", ok ? 1 : 0);
  return 0;
}

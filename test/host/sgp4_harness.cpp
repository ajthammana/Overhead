// Prints the satellite library's view of a satellite for sgp4_test.py:
//   sgp4_harness <lat> <lon> <unix> <tle1> <tle2>
// -> "az el" now, then the next pass: "start stop maxel".
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define daylight sgp4_daylight
#include <Sgp4.h>
#undef daylight

int main(int argc, char **argv) {
  if (argc < 6) return 2;
  Sgp4 sat;
  char l1[130], l2[130];
  strncpy(l1, argv[4], sizeof(l1));
  strncpy(l2, argv[5], sizeof(l2));
  sat.init("SAT", l1, l2);
  sat.site(atof(argv[1]), atof(argv[2]), 0);
  unsigned long t = strtoul(argv[3], nullptr, 10);
  sat.findsat(t);
  printf("%.3f %.3f\n", sat.satAz, sat.satEl);
  sat.initpredpoint(t, 10.0);
  for (int i = 0; i < 30; i++) {
    passinfo p;
    if (!sat.nextpass(&p, 20)) return 1;
    double start = (p.jdstart - 2440587.5) * 86400, stop = (p.jdstop - 2440587.5) * 86400;
    if (stop < t) continue;
    printf("%.0f %.0f %.2f\n", start, stop, p.maxelevation);
    return 0;
  }
  return 1;
}

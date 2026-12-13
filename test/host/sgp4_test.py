"""Checks the satellite library against the reference SGP4 implementation
(python-sgp4): position in the sky at a moment, and the next pass."""
import math
import subprocess
import sys

from sgp4.api import Satrec, jday

HARNESS = sys.argv[1]
# An ISS element set and a moment a few hours after its epoch (2024-03-01).
L1 = "1 25544U 98067A   24061.50000000  .00016717  00000-0  30318-3 0  9991"
L2 = "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.49559475441234"
LAT, LON = 47.6205, -122.3493  # Seattle
T0 = 1709301600  # 2024-03-01 14:00 UTC
failures = 0


def check(cond, msg):
    global failures
    if not cond:
        failures += 1
        print("FAIL", msg)


def az_el(sat, unix):
    """Topocentric azimuth/elevation (degrees) from TEME, ignoring polar motion."""
    jd, fr = jday(1970, 1, 1, 0, 0, 0)
    jd, fr = jd, fr + unix / 86400.0
    e, r, _ = sat.sgp4(jd, fr)
    assert e == 0
    t = (jd - 2451545.0 + fr) / 36525.0
    gmst = math.radians((280.46061837 + 360.98564736629 * (jd - 2451545.0 + fr) + 0.000387933 * t * t) % 360)
    x = r[0] * math.cos(gmst) + r[1] * math.sin(gmst)  # TEME -> ECEF
    y = -r[0] * math.sin(gmst) + r[1] * math.cos(gmst)
    z = r[2]
    lat, lon = math.radians(LAT), math.radians(LON)
    a, f = 6378.137, 1 / 298.257223563
    e2 = f * (2 - f)
    n = a / math.sqrt(1 - e2 * math.sin(lat) ** 2)
    ox, oy, oz = n * math.cos(lat) * math.cos(lon), n * math.cos(lat) * math.sin(lon), n * (1 - e2) * math.sin(lat)
    dx, dy, dz = x - ox, y - oy, z - oz
    south = math.sin(lat) * math.cos(lon) * dx + math.sin(lat) * math.sin(lon) * dy - math.cos(lat) * dz
    east = -math.sin(lon) * dx + math.cos(lon) * dy
    up = math.cos(lat) * math.cos(lon) * dx + math.cos(lat) * math.sin(lon) * dy + math.sin(lat) * dz
    el = math.degrees(math.atan2(up, math.hypot(south, east)))
    az = (math.degrees(math.atan2(east, -south)) + 360) % 360
    return az, el


sat = Satrec.twoline2rv(L1, L2)
out = subprocess.run([HARNESS, str(LAT), str(LON), str(T0), L1, L2], capture_output=True, text=True, check=True).stdout.split("\n")
az, el = map(float, out[0].split())
raz, rel = az_el(sat, T0)
check(abs(el - rel) < 0.5, f"elevation {el:.2f} vs reference {rel:.2f}")
check(abs((az - raz + 180) % 360 - 180) < 0.5, f"azimuth {az:.2f} vs reference {raz:.2f}")

start, stop, maxel = map(float, out[1].split())
check(start >= T0 - 900 and stop > start and stop - start < 15 * 60, f"pass window {start}..{stop}")
# Reference: brute-force the same pass at 1-second steps.
best, above = -90, []
for t in range(int(start) - 120, int(stop) + 120):
    a, e = az_el(sat, t)
    best = max(best, e)
    if e >= 10:
        above.append(t)
check(abs(best - maxel) < 0.5, f"max elevation {maxel:.2f} vs reference {best:.2f}")
check(above and abs(above[0] - start) < 20 and abs(above[-1] - stop) < 20,
      f"rise/set {start:.0f}/{stop:.0f} vs reference {above[0] if above else None}/{above[-1] if above else None}")

print("sgp4: ok" if not failures else f"sgp4: {failures} failure(s)")
sys.exit(1 if failures else 0)

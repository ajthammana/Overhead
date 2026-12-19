#!/usr/bin/env python3
"""Builds and runs Overhead's host-side tests on a PC (no board needed).

    python3 test/host/run_tests.py                 # all tests
    python3 test/host/run_tests.py --preview out.png  # also render sample screens

Needs g++, git, and: pip install gtfs-realtime-bindings opencv-python-headless sgp4
The firmware's portable code (decoders, transit cards, QR, settings, display
layout) is compiled against small Arduino stubs in test/host/stubs.
"""
import argparse
import subprocess
import sys
from pathlib import Path

HOST = Path(__file__).resolve().parent
ROOT = HOST.parents[1]
SRC = ROOT / "src"
DEPS = HOST / ".deps"
BUILD = HOST / ".build"

# Same versions as platformio.ini.
LIBS = {
    "ArduinoJson": ("https://github.com/bblanchon/ArduinoJson.git", "v7.2.0"),
    "Adafruit-GFX-Library": ("https://github.com/adafruit/Adafruit-GFX-Library.git", "1.11.11"),
    "Sgp4-Library": ("https://github.com/Hopperpop/Sgp4-Library.git", "v1.0.3"),
}

FLAGS = [
    "-std=gnu++11", "-O1", "-w",
    "-Uunix",                         # gcc on Linux predefines `unix`, which code uses as a name
    "-DARDUINO=200",                  # Adafruit GFX wants it
    "-DARDUINOJSON_ENABLE_PROGMEM=0",  # no flash strings on a PC
    f"-I{HOST / 'stubs'}", f"-I{SRC}",
    f"-I{DEPS / 'ArduinoJson' / 'src'}", f"-I{DEPS / 'Adafruit-GFX-Library'}",
    f"-I{DEPS / 'Sgp4-Library' / 'src'}",
]
STUBS = [HOST / "stubs" / "stubs.cpp"]


def fetch_deps():
    DEPS.mkdir(exist_ok=True)
    for name, (url, tag) in LIBS.items():
        if not (DEPS / name).exists():
            subprocess.run(["git", "clone", "-q", "--depth", "1", "--branch", tag, url, str(DEPS / name)], check=True)


def build(name, sources, plain=False):
    BUILD.mkdir(exist_ok=True)
    out = BUILD / name
    flags = ["-std=gnu++11", "-O1", "-Wall", f"-I{SRC}"] if plain else FLAGS
    extra = [] if plain else STUBS
    subprocess.run(["g++", *flags, *map(str, sources), *map(str, extra), "-o", str(out)], check=True)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="write a PNG of sample screens here")
    args = ap.parse_args()
    fetch_deps()

    results = []
    transit = build("transit_test", [HOST / "transit_test.cpp", SRC / "providers/transit.cpp", SRC / "settings.cpp"])
    results.append(subprocess.run([str(transit)]).returncode)
    settings = build("settings_test", [HOST / "settings_test.cpp", SRC / "settings.cpp"])
    results.append(subprocess.run([str(settings)]).returncode)
    sgp4 = sorted((DEPS / "Sgp4-Library" / "src").glob("*.cpp"))
    screens = build("screens_test", [
        HOST / "screens_test.cpp", HOST / "stubs/feed_stub.cpp", SRC / "providers/weather_provider.cpp",
        SRC / "providers/satellite_provider.cpp", SRC / "providers/ferry_provider.cpp",
        SRC / "providers/flight_provider.cpp", SRC / "providers/json_stream.cpp", SRC / "providers/transit.cpp",
        SRC / "flights.cpp", SRC / "logos.cpp", SRC / "settings.cpp", *sgp4])
    results.append(subprocess.run([str(screens)]).returncode)
    sat = build("sgp4_harness", [HOST / "sgp4_harness.cpp", *sgp4])
    results.append(subprocess.run([sys.executable, str(HOST / "sgp4_test.py"), str(sat)]).returncode)
    gtfs = build("gtfsrt_harness", [HOST / "gtfsrt_harness.cpp", SRC / "providers/gtfsrt.cpp"], plain=True)
    results.append(subprocess.run([sys.executable, str(HOST / "gtfsrt_test.py"), str(gtfs)]).returncode)
    qr = build("qr_harness", [HOST / "qr_harness.cpp", SRC / "qr.cpp"], plain=True)
    results.append(subprocess.run([sys.executable, str(HOST / "qr_test.py"), str(qr)]).returncode)

    # The preview also checks that the display code compiles and runs.
    preview = build("preview", [
        HOST / "preview.cpp", HOST / "stubs/feed_stub.cpp", SRC / "display.cpp", SRC / "qr.cpp", SRC / "logos.cpp",
        SRC / "settings.cpp", SRC / "providers/transit.cpp", SRC / "providers/satellite_provider.cpp",
        DEPS / "Adafruit-GFX-Library/Adafruit_GFX.cpp", *sgp4])
    ppm = BUILD / "preview.ppm"
    results.append(subprocess.run([str(preview), str(ppm)]).returncode)
    # The same screens on a 64x64 panel (two 64x32 slots stacked).
    sources64 = [HOST / "preview.cpp", HOST / "stubs/feed_stub.cpp", SRC / "display.cpp", SRC / "qr.cpp",
                 SRC / "logos.cpp", SRC / "settings.cpp", SRC / "providers/transit.cpp",
                 SRC / "providers/satellite_provider.cpp", DEPS / "Adafruit-GFX-Library/Adafruit_GFX.cpp", *sgp4]
    FLAGS.append("-DPANEL_HEIGHT=64")
    preview64 = build("preview64", sources64)
    FLAGS.pop()
    results.append(subprocess.run([str(preview64), str(BUILD / "preview64.ppm")]).returncode)
    if args.preview:
        import cv2
        cv2.imwrite(args.preview, cv2.imread(str(ppm)))
        print(f"preview: wrote {args.preview}")

    failed = sum(1 for r in results if r)
    print("all host tests passed" if not failed else f"{failed} test program(s) failed")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

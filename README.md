# Overhead

A live display of the aircraft flying over you (or your next train or bus), on a 64×32 RGB LED
panel driven by an ESP32-S3.

Each nearby flight gets a card: airline logo, callsign, route (`SEA>LAX`), aircraft type,
distance, altitude, speed and a climb/descent arrow. It cycles through the closest planes and
is configured entirely from a web page the board serves itself, so no app and no reflashing
are needed to change location, filters, brightness or colors.

The data layer is pluggable. Pick what the panel shows on the settings page:

| Provider | What it shows | Needs |
|---|---|---|
| Nearby flights | Closest aircraft, logo, route, altitude, speed | Nothing |
| Seattle transit | Link light rail, King County Metro (incl. RapidRide), ST Express… arrivals | Stop IDs; OneBusAway key (`TEST` to try) |
| NYC subway | Next trains at your stations, by line and destination | Station IDs (built-in station finder) |
| NYC buses | Next buses at your stops | Stop codes; free MTA Bus Time key |

Transit cards show the line in its color, the destination, your stop, the next arrival and the
two after it. See [How the code is laid out](#how-the-code-is-laid-out) to add more.

## Features

- Nearest flights within a radius you set, from free public ADS-B data (no API key)
- Routes (origin → destination) looked up per callsign and cached
- Airline logos (16×16 icons, or 32×10 wordmarks) from a logo pack you build yourself
- Filters: all flights, airlines only (hides private planes), or only flights with a known route
- Settings page: location (with address search), radius, max altitude, units (mi/nm/km),
  seconds per flight, data source
- Display page: live brightness, contrast, color pickers for every line
- First-time Wi-Fi setup through a temporary `Overhead-Setup` hotspot, so it can be given
  as a gift and set up on someone else's network
- Over-the-air updates: firmware and logos upload from the browser at `/update`, or straight
  from PlatformIO's Upload button (see [Uploading over Wi-Fi](#uploading-over-wi-fi))
- Trains and buses (Seattle, NYC subway, NYC buses): line badge in the route's color, a strip
  of the stations before yours with the trains on it, and a tiny map of the route
- Service alerts (OneBusAway, MTA subway) scroll across the card
- Walking time per transit source: hides anything arriving sooner than you could get there
- A playlist: "Also show" rotates up to three more sources' cards in (say, Link, flights and the clock)
- Clock and weather (Open-Meteo, no key): live time, temperature, conditions, rain starting or
  stopping soon, highs/lows and sunset. Near Seattle it also says whether Mount Rainier is out.
- Satellites (the ISS by default), computed on the board with SGP4: the satellite going round a
  little day/night globe centered on you, a countdown to the next pass you can see, and where to
  look during it
- Citi Bike docks (NYC, no key) and Washington State Ferries sailings (free WSDOT access code)
- Interrupts: a plane right overhead, an emergency squawk or a rare plane (747, A380, ...), a
  visible satellite pass, or "time to leave" for your train can take over the screen for a few
  seconds, with a blinking border. Each kind can be switched off on the Display page.
- Night mode: dims or turns off the panel between set hours (time from the internet)
- QR code of the settings page on the panel at boot
- Diagnostics on the settings page and at `/status.json`: version, uptime, memory, last
  fetch time and error per source
- Back up and restore every setting as one JSON file, to set up a second board quickly

## Hardware

| Part | Notes |
|---|---|
| [Waveshare 64×32 RGB LED matrix, 2.5 mm pitch](https://www.amazon.com/2048-Matrix-Adjustable-Brightness-Compatible/dp/B0BRBGHFKQ) | HUB75 panel. Comes with the ribbon cable, power cable and a barrel-jack adapter. |
| [Waveshare ESP32-S3-RGB-Matrix driver board](https://www.waveshare.com/esp32-s3-rgb-matrix.htm) | Plugs straight onto the panel's HUB75 input header. No wiring, no level shifters. |
| 5V 4A power supply, 5.5×2.1 mm barrel plug | Powers the panel. The board runs from USB-C. |

That's it. No soldering is needed with the Waveshare driver board.

### Or: Adafruit MatrixPortal S3 with a 64×64 panel

| Part | Notes |
|---|---|
| [Adafruit MatrixPortal S3](https://www.adafruit.com/product/5778) | Plugs straight into the panel's HUB75 input. |
| [Adafruit 64×64 RGB LED matrix, 2.5 mm pitch](https://www.adafruit.com/product/5362) | Shows two cards at once, stacked. |

Build the `matrixportal_s3` environment (pick it in PlatformIO's status bar before Upload).
Every screen is laid out for 64×32, so a 64×64 panel shows two cards stacked; a lone card
(an interrupt, the last page) sits in the middle.

**No soldering needed for Adafruit's 64×64 panels:** the MatrixPortal S3's **Address E** jumper
comes set to pin 8, which is what they use
([Adafruit's guide](https://learn.adafruit.com/adafruit-matrixportal-s3/pinouts)). If the bottom
half of the panel repeats the top half, your panel puts address E elsewhere: check its pinout and
move the jumper. For a 64×32 panel, change `PANEL_HEIGHT` to 32 in that environment.

Logos go on separately: with `matrixportal_s3` selected, run PlatformIO > Platform > **Upload
Filesystem Image** once.

The MatrixPortal can power the panel from USB-C at the default brightness; for high
brightness, give the panel its own 5V supply.

**Using a plain ESP32-S3 dev board instead?** It works, but you wire the 13 HUB75 signals
yourself (see [Wiring a generic board](#wiring-a-generic-esp32-s3-board)). The firmware also
assumes octal flash/PSRAM (`opi_opi` in `platformio.ini`, right for WROOM-2 modules and the
Waveshare board); change those lines for a quad-SPI board.

### Power

Cut the spade forks off the panel's power cable, strip ~6 mm, and clamp red into `+` and black
into `−` on the barrel-jack adapter. Check polarity before plugging in. HUB75 carries data
only, so the panel always needs its own 5V. At typical brightness it draws well under 1 A;
full-white at full brightness can pull 3–4 A.

## Setup

1. Install [VS Code](https://code.visualstudio.com/) and the
   [PlatformIO](https://platformio.org/install/ide?install=vscode) extension.
2. Open this folder, then **Build** (✓ in the status bar). Libraries download automatically.
3. Plug the board in over USB-C and **Upload** (→). If it won't connect: hold BOOT, tap RESET,
   release BOOT, try again.
4. Plug the driver board onto the panel's **input** header (the arrows on the back point away
   from it). Power the panel first, then the board.
5. The panel says **WiFi setup**. On your phone, join `Overhead-Setup`, pick your 2.4 GHz
   network and enter the password.
6. The panel shows its IP address. Open it in a browser on the same network (or
   `http://overhead.local` where supported). Search your address, set a radius, Save.

The panel shows a QR code of its settings page for a few seconds at boot; scan it with a
phone on the same Wi-Fi.

### Uploading over Wi-Fi

Copy `wifi-upload.ini.example` to `wifi-upload.ini` and put your board's IP in it. PlatformIO's
**Upload** (and **Upload Filesystem Image**) then send the build to the board over Wi-Fi
instead of USB. That file is gitignored. Without it, uploads use USB as before. You can also
upload `.pio/build/esp32s3/firmware.bin` (or `.pio/build/matrixportal_s3/firmware.bin`) by
hand at `http://<board-ip>/update`. The first upload to a new board has to be over USB; keep one
section per board in `wifi-upload.ini`.

## Logos

Logos are **not included** in this repository. Airline logos are trademarks of their
respective owners, so you supply your own for personal use.

1. Get square airline icons named by ICAO code (`UAL.png`, `ASA.png`, …). The
   `flightaware_logos` folder of [Jxck-S/airline-logos](https://github.com/Jxck-S/airline-logos)
   (1,400+ airlines, 90×90) works well. Copy its contents into `logos_src/`.
2. `pip install pillow`, then `python tools/make_logos.py`. It trims, brightens and packs every
   logo into one file, `data/logos.pak` (~0.5 KB per logo). Wide wordmarks get a 32×10 banner
   layout; airlines without a logo fall back to colored text; private planes get a built-in
   plane icon.
3. In PlatformIO: **Platform → Build Filesystem Image**, then **Upload Filesystem Image**
   (or upload `.pio/build/esp32s3/littlefs.bin` under "Logos / filesystem" at `/update`).

## How the code is laid out

```
Provider (abstract)        src/provider.h      "where data comes from"
  └─ FlightProvider        src/providers/      nearby aircraft + routes
Registry                   src/registry.cpp    id -> factory; the settings page picks one
Card                       src/card.h          neutral display model: logo, title, lines, trend
Feed                       src/feed.*          background task: runs the providers, publishes cards
Renderer                   src/display.cpp     draws any Card; knows nothing about planes
Main loop                  src/main.cpp        paging, alert scrolling, night mode
Settings + web pages       src/settings.*, src/web.cpp
QR code                    src/qr.*            tiny encoder for the boot screen
Logo pack                  src/logos.*, tools/make_logos.py
```

Fetching runs in its own FreeRTOS task, so a slow API never freezes the screen or the
settings page; the main loop only draws the latest snapshot. Each provider sets its own poll
interval (flights: 15 s; transit: 30 s). To add a data source,
subclass `Provider`, fill in `Card`s, and add one line to `registry.cpp`. It then appears in the
"Show" dropdown on the settings page. A provider can declare its own settings (`fields()`),
which the settings page renders and stores automatically.

Transit providers share `providers/transit.*` (grouping arrivals into cards). The NYC subway
uses `providers/gtfsrt.*`, a small streaming GTFS-realtime (protobuf) decoder that has no
Arduino dependencies and can be unit-tested on a PC.

### Tests

`test/host` builds the portable code on a PC against small Arduino stubs and checks it: the
GTFS-rt decoder (trip updates and alerts, against feeds built with Google's bindings), transit
cards, settings backup/restore, weather/satellite/ferry/flight-interrupt helpers, the big-JSON
stream walker, the satellite library against the reference SGP4 implementation, the QR encoder
(read back with OpenCV), and the display code, which it also renders to an image of sample
screens:

```
pip install gtfs-realtime-bindings opencv-python-headless sgp4
python3 test/host/run_tests.py --preview preview.png
```

GitHub Actions runs these and a full firmware build on every push and pull request.

## Transit setup

**Seattle:** find your stop on [pugetsound.onebusaway.org](https://pugetsound.onebusaway.org)
or the stop sign. King County Metro stop #12345 is `1_12345`. Add several comma-separated,
and optionally limit routes (`E Line, C Line, 1 Line`). The `TEST` key is fine to try it out;
request your own key from Sound Transit's
[Open Transit Data](https://www.soundtransit.org/help-contacts/business-information/open-transit-data-otd/otd-downloads) page.

**NYC subway:** use the station finder on the settings page (search by name, or "Near my
location") and click *add*. Optionally limit lines (`A,C`). No key needed.

**NYC buses:** enter the 6-digit stop code from the bus stop sign and a free
[MTA Bus Time key](https://bt.mta.info/developers).

Every transit source also has **Minutes to walk to the stop**: arrivals sooner than that are
hidden, and (if the interrupt is on) the panel flags the one you should leave for now.

**Satellites:** add NORAD catalog numbers (25544 is the ISS). Orbit data comes from CelesTrak
twice a day; passes are worked out on the board for your location. By default only passes you
can actually see (dark sky, satellite in sunlight) are shown.

**Citi Bike:** use the station finder; it runs in your phone's browser against Citi Bike's
public feed. **Ferries:** pick routes from the list and paste in your free WSDOT access code. On the Display page: the route map (on/off, and rotation to match the way your window
faces) and night mode.

Pins, panel driver and defaults live in `src/config.h`.

## Wiring a generic ESP32-S3 board

Only needed without the Waveshare driver board. The GPIOs match `src/config.h` (the Waveshare
panel swaps green and blue, which `config.h` already accounts for).

| Signal | GPIO | HUB75 pin |
|---|---|---|
| R1 | 4 | 1 |
| G1 | 6 | 2 |
| B1 | 5 | 3 |
| R2 | 7 | 5 |
| G2 | 16 | 6 |
| B2 | 15 | 7 |
| A | 18 | 9 |
| B | 8 | 10 |
| C | 3 | 11 |
| D | 42 | 12 |
| CLK | 41 | 13 |
| LAT | 40 | 14 |
| OE | 2 | 15 |
| GND | GND | 4, 8, 16 |

A ribbon cable maps straight through (wire N = pin N; pin 1 is marked with a triangle). If you
see flicker, buffer the signals through 74HCT245s powered from 5V.

## Troubleshooting

| Symptom | Fix |
|---|---|
| Panel dark | Try `PANEL_DRIVER HUB75_I2S_CFG::SHIFTREG` and `PANEL_CLKPHASE true` in `config.h` |
| Wrong colors (yellow looks magenta) | Swap the G and B pins in `config.h` |
| Rows doubled or shuffled | A/B/C/D wiring (generic boards only) |
| "No data" | Wi-Fi down or data source unreachable: open **Diagnostics** on the settings page for the last error |
| Route never shows | The route database doesn't know that callsign; the registration is shown instead |
| Board boot-loops after flashing | Flash/PSRAM mode mismatch: check the `opi_opi` lines in `platformio.ini` |

## Data sources and attribution

Overhead doesn't run a server; each display queries these public services directly. Their
terms apply to the data, separately from this project's license:

- **[adsb.fi](https://adsb.fi)** (default): live aircraft positions. Free for **personal,
  non-commercial use**, with attribution and a link to adsb.fi;
  [terms](https://github.com/adsbfi/opendata). Contact them for commercial use.
- **[adsb.lol](https://adsb.lol)**: live aircraft positions, available under the
  [Open Database License (ODbL)](https://opendatacommons.org/licenses/odbl/1-0/).
- **[adsbdb](https://www.adsbdb.com)**: callsign → route lookups. The route data is the work of
  David Taylor and Jim Mason and may not be copied or republished without permission; see
  [the adsbdb project](https://github.com/mrjackwills/adsbdb).
- **[OneBusAway](https://onebusaway.org) Puget Sound** (Seattle transit): real-time arrivals,
  subject to Sound Transit's Transit Data Terms of Use (accepted when you request a key).
- **[MTA](https://www.mta.info/developers)** (NYC subway GTFS-realtime, MTA Bus Time): free to
  use under the MTA's developer terms. `src/providers/nyc_stations.h` (station names and
  locations) comes from the MTA's static GTFS.
- **[OpenFlights](https://openflights.org/data)**: `src/iata_codes.h` (IATA → ICAO airline codes)
  is derived from the OpenFlights airline database, available under the ODbL. That file is
  distributed under the ODbL.
- **Airline logos**: trademarks of their respective owners; not included. Suggested source:
  [Jxck-S/airline-logos](https://github.com/Jxck-S/airline-logos).
- **[Open-Meteo](https://open-meteo.com)**: weather, free for non-commercial use under
  [CC BY 4.0](https://open-meteo.com/en/licence) (attribution required).
- **[CelesTrak](https://celestrak.org)**: satellite orbit data (fetched at most twice a day).
- **Globe land outline**: 5-degree land mask made with
  [global-land-mask](https://github.com/toddkarin/global-land-mask) (MIT), from NOAA's GLOBE data.
- **[Citi Bike](https://citibikenyc.com/system-data)** GBFS feeds, under the Citi Bike data license
  agreement.
- **[WSDOT Traveler API](https://wsdot.wa.gov/traffic/api/)**: Washington State Ferries schedules.
- **Geocoding** on the settings page: [OpenStreetMap Nominatim](https://nominatim.org/)
  (data © OpenStreetMap contributors, ODbL), called from your browser.

Built on these libraries:
[ESP32-HUB75-MatrixPanel-DMA](https://github.com/mrcodetastic/ESP32-HUB75-MatrixPanel-DMA),
[Adafruit GFX](https://github.com/adafruit/Adafruit-GFX-Library),
[ArduinoJson](https://arduinojson.org/),
[WiFiManager](https://github.com/tzapu/WiFiManager) and
[Sgp4](https://github.com/Hopperpop/Sgp4-Library).

## License

The code is under the [MIT License](LICENSE), except `src/iata_codes.h` (ODbL, see above).
The license covers the code only, not the third-party data the display fetches or any logos
you add.

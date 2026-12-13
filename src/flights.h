#pragma once
#include <Arduino.h>

// Nearest candidates kept per fetch (more than the screen shows, so filters
// that drop some still leave enough to display).
constexpr int MAX_FLIGHTS = 10;

struct Flight {
  char     callsign[10];
  char     type[6];      // ICAO type, e.g. B39M
  char     reg[12];      // registration, e.g. N123AB
  char     origin[5];    // IATA (or ICAO) code, empty if unknown
  char     dest[5];
  int32_t  altFt;
  float    gsKt;
  float    track;
  int32_t  vrateFpm;
  float    distKm;
  char     squawk[5];    // transponder code, e.g. 7700 (emergency); "" if not sent
};

struct FlightList {
  Flight items[MAX_FLIGHTS];  // nearest first
  int    count = 0;           // how many are in items
  int    totalInRange = 0;    // how many matched the filters overall
  bool   ok = false;          // last fetch succeeded
};

// Pull aircraft near settings.lat/lon. Returns false on network/API error.
bool fetchFlights(FlightList &out);

// Airline callsigns are normally ICAO style, 3 letters + a digit (ASA123), but
// some transponders send the 2-character IATA code instead (AS123). Private
// planes fly under their registration (N55AB, CGYLY), which matches neither.
//
// airlineIcao: if `callsign` is an airline callsign, writes the 3-letter ICAO
// code to `icao` and returns how many characters the prefix used (3 or 2).
// Returns 0 for non-airline callsigns.
int airlineIcao(const char *callsign, char icao[4]);
inline bool isAirlineCallsign(const char *callsign) {
  char icao[4];
  return airlineIcao(callsign, icao) > 0;
}

// Fill in origin/dest for the flights in the list (cached, rate-limited).
void resolveRoutes(FlightList &list, int maxLookups);

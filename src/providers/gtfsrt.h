#pragma once
// Minimal streaming decoder for GTFS-realtime TripUpdate feeds (protobuf), small
// enough for a microcontroller: it reads the feed byte by byte and never holds
// more than one trip in memory. Only the fields needed for arrival boards are
// read; everything else (vehicle positions, alerts, NYCT extensions) is skipped.
// No Arduino dependencies, so it can be unit-tested on a PC.
#include <stdint.h>
#include <stddef.h>

struct ByteSource {
  virtual ~ByteSource() {}
  virtual int read() = 0;  // next byte 0-255, or -1 at end of data
};

struct GtfsRtArrival {
  char    route[8];     // route_id, e.g. "A", "6X", "GS"
  char    stopId[8];    // the matched stop, e.g. "A27N"
  char    lastStop[8];  // last stop of the trip in the feed (its destination)
  int64_t time;         // arrival (or departure) time, unix seconds
  int16_t stopsAway;    // stops the train still makes before this one (0 = this is its next stop)
};

// Return true if this stop_id is one we want arrivals for.
typedef bool (*GtfsRtStopMatcher)(const char *stopId, void *ctx);
// Called once per matching (trip, stop).
typedef void (*GtfsRtArrivalSink)(const GtfsRtArrival &arrival, void *ctx);

// Optional: called once per trip that matched at least one stop, with every
// stop it still has to make, in order (used to draw the route's shape).
typedef void (*GtfsRtTripSink)(const char *route, const char (*stops)[8], int n, void *ctx);
constexpr int GTFSRT_MAX_TRIP_STOPS = 96;

// One service alert (GTFS-rt Alert), reduced to what a ticker needs.
constexpr int GTFSRT_ALERT_ROUTES = 8;
struct GtfsRtAlert {
  char routes[GTFSRT_ALERT_ROUTES][8];  // route_ids it applies to
  int  nroutes;
  char header[160];                     // English header text
};
typedef void (*GtfsRtAlertSink)(const GtfsRtAlert &alert, void *ctx);

// Decodes an alerts FeedMessage, calling `sink` for each alert that names at
// least one route and is active at the feed's own timestamp (or has no active
// periods). Returns false if the data was malformed or cut off.
bool gtfsrtDecodeAlerts(ByteSource &src, GtfsRtAlertSink sink, void *ctx);

// Decodes a whole FeedMessage. headerTime receives the feed's timestamp (unix
// seconds). Returns false if the data was malformed or cut off mid-message.
bool gtfsrtDecode(ByteSource &src, GtfsRtStopMatcher match, GtfsRtArrivalSink sink, void *ctx,
                  uint64_t &headerTime, GtfsRtTripSink tripSink = nullptr);

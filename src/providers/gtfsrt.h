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
};

// Return true if this stop_id is one we want arrivals for.
typedef bool (*GtfsRtStopMatcher)(const char *stopId, void *ctx);
// Called once per matching (trip, stop).
typedef void (*GtfsRtArrivalSink)(const GtfsRtArrival &arrival, void *ctx);

// Decodes a whole FeedMessage. headerTime receives the feed's timestamp (unix
// seconds). Returns false if the data was malformed or cut off mid-message.
bool gtfsrtDecode(ByteSource &src, GtfsRtStopMatcher match, GtfsRtArrivalSink sink, void *ctx,
                  uint64_t &headerTime);

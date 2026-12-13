#include "gtfsrt.h"
#include <string.h>

namespace {

struct Reader {
  ByteSource &src;
  uint64_t pos = 0;
  bool eof = false;

  explicit Reader(ByteSource &s) : src(s) {}

  bool byte(uint8_t &b) {
    int c = src.read();
    if (c < 0) { eof = true; return false; }
    b = (uint8_t)c;
    pos++;
    return true;
  }
  bool varint(uint64_t &v) {
    v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
      uint8_t b;
      if (!byte(b)) return false;
      v |= (uint64_t)(b & 0x7F) << shift;
      if (!(b & 0x80)) return true;
    }
    return false;
  }
  bool skip(uint64_t n) {
    uint8_t b;
    while (n--) if (!byte(b)) return false;
    return true;
  }
  bool str(char *out, size_t cap, uint64_t len) {
    size_t i = 0;
    uint8_t b;
    while (len--) {
      if (!byte(b)) return false;
      if (i + 1 < cap) out[i++] = (char)b;
    }
    if (cap) out[i] = 0;
    return true;
  }
  bool skipField(uint32_t wireType) {
    uint64_t v;
    switch (wireType) {
      case 0: return varint(v);
      case 1: return skip(8);
      case 2: return varint(v) && skip(v);
      case 5: return skip(4);
      default: return false;  // groups (3/4) are not used by GTFS-rt
    }
  }
};

// Reads the next field key inside [.., end). Returns false at end of message.
bool nextField(Reader &r, uint64_t end, uint32_t &field, uint32_t &wt, bool &ok) {
  if (r.pos >= end) return false;
  uint64_t key;
  if (!r.varint(key)) { ok = false; return false; }
  field = (uint32_t)(key >> 3);
  wt = (uint32_t)(key & 7);
  return true;
}

// StopTimeEvent { optional int64 time = 2; }
bool parseEvent(Reader &r, uint64_t end, int64_t &time) {
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 2 && wt == 0) {
      uint64_t v;
      if (!r.varint(v)) return false;
      time = (int64_t)v;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

// StopTimeUpdate { arrival = 2; departure = 3; stop_id = 4; }
bool parseStopTime(Reader &r, uint64_t end, char *stopId, size_t cap, int64_t &time) {
  int64_t arr = 0, dep = 0;
  stopId[0] = 0;
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    uint64_t len;
    if ((f == 2 || f == 3) && wt == 2) {
      if (!r.varint(len)) return false;
      if (!parseEvent(r, r.pos + len, f == 2 ? arr : dep)) return false;
    } else if (f == 4 && wt == 2) {
      if (!r.varint(len) || !r.str(stopId, cap, len)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  time = arr ? arr : dep;
  return ok && r.pos == end;
}

// TripDescriptor { route_id = 5; }
bool parseTrip(Reader &r, uint64_t end, char *route, size_t cap) {
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 5 && wt == 2) {
      uint64_t len;
      if (!r.varint(len) || !r.str(route, cap, len)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

struct Pending {
  char stopId[8];
  int64_t time;
  int16_t index;  // position in the trip's list of remaining stops
};
const int MAX_PENDING = 8;  // matched stops per trip (a trip passes each stop once)

// TripUpdate { trip = 1; stop_time_update = 2; }
char tripStops[GTFSRT_MAX_TRIP_STOPS][8];  // one trip at a time, so one shared buffer

bool parseTripUpdate(Reader &r, uint64_t end, GtfsRtStopMatcher match, GtfsRtArrivalSink sink,
                     GtfsRtTripSink tripSink, void *ctx) {
  GtfsRtArrival a;
  memset(&a, 0, sizeof(a));
  Pending pending[MAX_PENDING];
  int npending = 0;
  int16_t stopIndex = 0;  // remaining stops are listed in order, next stop first

  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    uint64_t len;
    if (f == 1 && wt == 2) {
      if (!r.varint(len) || !parseTrip(r, r.pos + len, a.route, sizeof(a.route))) return false;
    } else if (f == 2 && wt == 2) {
      char stop[8];
      int64_t t = 0;
      if (!r.varint(len) || !parseStopTime(r, r.pos + len, stop, sizeof(stop), t)) return false;
      if (stop[0]) memcpy(a.lastStop, stop, sizeof(a.lastStop));  // last one listed = destination
      if (tripSink && stop[0] && stopIndex < GTFSRT_MAX_TRIP_STOPS) memcpy(tripStops[stopIndex], stop, 8);
      if (stop[0] && t && npending < MAX_PENDING && match(stop, ctx)) {
        memcpy(pending[npending].stopId, stop, sizeof(stop));
        pending[npending].time = t;
        pending[npending].index = stopIndex;
        npending++;
      }
      stopIndex++;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  if (!ok || r.pos != end) return false;

  if (tripSink && npending) tripSink(a.route, tripStops, stopIndex < GTFSRT_MAX_TRIP_STOPS ? stopIndex : GTFSRT_MAX_TRIP_STOPS, ctx);
  for (int i = 0; i < npending; i++) {
    memcpy(a.stopId, pending[i].stopId, sizeof(a.stopId));
    a.time = pending[i].time;
    a.stopsAway = pending[i].index;
    sink(a, ctx);
  }
  return true;
}

// FeedEntity { trip_update = 3; }
bool parseEntity(Reader &r, uint64_t end, GtfsRtStopMatcher match, GtfsRtArrivalSink sink,
                 GtfsRtTripSink tripSink, void *ctx) {
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 3 && wt == 2) {
      uint64_t len;
      if (!r.varint(len) || !parseTripUpdate(r, r.pos + len, match, sink, tripSink, ctx)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

// FeedHeader { timestamp = 3; }
bool parseHeader(Reader &r, uint64_t end, uint64_t &timestamp) {
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 3 && wt == 0) {
      if (!r.varint(timestamp)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

// ---------------------------------------------------------------------------
// Alerts
// ---------------------------------------------------------------------------

// TimeRange { start = 1; end = 2; }
bool parseRange(Reader &r, uint64_t end, uint64_t &start, uint64_t &stop) {
  uint32_t f, wt;
  bool ok = true;
  start = stop = 0;
  while (nextField(r, end, f, wt, ok)) {
    if ((f == 1 || f == 2) && wt == 0) {
      if (!r.varint(f == 1 ? start : stop)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

// EntitySelector { route_id = 2; }
bool parseSelector(Reader &r, uint64_t end, char *route, size_t cap) {
  uint32_t f, wt;
  bool ok = true;
  route[0] = 0;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 2 && wt == 2) {
      uint64_t len;
      if (!r.varint(len) || !r.str(route, cap, len)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

// TranslatedString { repeated Translation translation = 1; } with
// Translation { text = 1; language = 2; }. Keeps the English (or untagged) text.
char textBuf[160];
bool parseTranslated(Reader &r, uint64_t end, char *out, size_t cap) {
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 1 && wt == 2) {
      uint64_t len;
      if (!r.varint(len)) return false;
      uint64_t tend = r.pos + len;
      char lang[8] = "";
      textBuf[0] = 0;
      uint32_t tf, twt;
      bool tok = true;
      while (nextField(r, tend, tf, twt, tok)) {
        uint64_t l2;
        if (tf == 1 && twt == 2) {
          if (!r.varint(l2) || !r.str(textBuf, sizeof(textBuf), l2)) return false;
        } else if (tf == 2 && twt == 2) {
          if (!r.varint(l2) || !r.str(lang, sizeof(lang), l2)) return false;
        } else if (!r.skipField(twt)) {
          return false;
        }
      }
      if (!tok || r.pos != tend) return false;
      bool english = !lang[0] || !strcmp(lang, "en") || !strcmp(lang, "EN");
      if (english && !out[0]) strncpy(out, textBuf, cap - 1), out[cap - 1] = 0;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

// Alert { active_period = 1; informed_entity = 5; header_text = 10; }
bool parseAlert(Reader &r, uint64_t end, uint64_t now, GtfsRtAlertSink sink, void *ctx) {
  GtfsRtAlert a;
  memset(&a, 0, sizeof(a));
  bool anyPeriod = false, active = false;
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    uint64_t len;
    if (f == 1 && wt == 2) {
      uint64_t s, e;
      if (!r.varint(len) || !parseRange(r, r.pos + len, s, e)) return false;
      anyPeriod = true;
      if ((!s || s <= now) && (!e || now <= e)) active = true;
    } else if (f == 5 && wt == 2) {
      char route[8];
      if (!r.varint(len) || !parseSelector(r, r.pos + len, route, sizeof(route))) return false;
      if (!route[0]) continue;
      bool dup = false;
      for (int i = 0; i < a.nroutes; i++) dup |= !strcmp(a.routes[i], route);
      if (!dup && a.nroutes < GTFSRT_ALERT_ROUTES) memcpy(a.routes[a.nroutes++], route, 8);
    } else if (f == 10 && wt == 2) {
      if (!r.varint(len) || !parseTranslated(r, r.pos + len, a.header, sizeof(a.header))) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  if (!ok || r.pos != end) return false;
  if ((active || !anyPeriod || !now) && a.nroutes && a.header[0]) sink(a, ctx);
  return true;
}

// FeedEntity { alert = 5; }
bool parseAlertEntity(Reader &r, uint64_t end, uint64_t now, GtfsRtAlertSink sink, void *ctx) {
  uint32_t f, wt;
  bool ok = true;
  while (nextField(r, end, f, wt, ok)) {
    if (f == 5 && wt == 2) {
      uint64_t len;
      if (!r.varint(len) || !parseAlert(r, r.pos + len, now, sink, ctx)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
  return ok && r.pos == end;
}

}  // namespace

bool gtfsrtDecodeAlerts(ByteSource &src, GtfsRtAlertSink sink, void *ctx) {
  Reader r(src);
  uint64_t now = 0;
  // The header comes first in practice, so `now` is known before any alert.
  while (true) {
    uint64_t key;
    if (!r.varint(key)) return r.eof;
    uint32_t f = (uint32_t)(key >> 3), wt = (uint32_t)(key & 7);
    uint64_t len;
    if (f == 1 && wt == 2) {
      if (!r.varint(len) || !parseHeader(r, r.pos + len, now)) return false;
    } else if (f == 2 && wt == 2) {
      if (!r.varint(len) || !parseAlertEntity(r, r.pos + len, now, sink, ctx)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
}

bool gtfsrtDecode(ByteSource &src, GtfsRtStopMatcher match, GtfsRtArrivalSink sink, void *ctx,
                  uint64_t &headerTime, GtfsRtTripSink tripSink) {
  Reader r(src);
  headerTime = 0;
  // FeedMessage { header = 1; entity = 2; } read until the data ends.
  while (true) {
    uint64_t key;
    if (!r.varint(key)) return r.eof && headerTime != 0;  // clean end between fields
    uint32_t f = (uint32_t)(key >> 3), wt = (uint32_t)(key & 7);
    uint64_t len;
    if (f == 1 && wt == 2) {
      if (!r.varint(len) || !parseHeader(r, r.pos + len, headerTime)) return false;
    } else if (f == 2 && wt == 2) {
      if (!r.varint(len) || !parseEntity(r, r.pos + len, match, sink, tripSink, ctx)) return false;
    } else if (!r.skipField(wt)) {
      return false;
    }
  }
}

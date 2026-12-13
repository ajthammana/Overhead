"""Builds GTFS-rt feeds with Google's bindings, decodes them with the firmware's
decoder (gtfsrt_harness) and checks it found exactly what was put in."""
import random
import subprocess
import sys
import tempfile
from pathlib import Path

from google.transit import gtfs_realtime_pb2 as rt

HARNESS = sys.argv[1]
NOW = 1796900000
failures = 0


def check(cond, msg):
    global failures
    if not cond:
        failures += 1
        print("FAIL", msg)


def run(mode, path, limit=None):
    args = [HARNESS, mode, str(path)] + ([str(limit)] if limit is not None else [])
    out = subprocess.run(args, capture_output=True, text=True, check=True).stdout.splitlines()
    return [l for l in out if not l.startswith("ok=")], out[-1] == "ok=1"


def trips_feed(path):
    random.seed(1)
    f = rt.FeedMessage()
    f.header.gtfs_realtime_version = "1.0"
    f.header.timestamp = NOW
    expected = []
    for i in range(300):
        e = f.entity.add()
        e.id = str(i)
        if i % 7 == 0:  # vehicle positions are skipped
            e.vehicle.trip.trip_id = "x"
            e.vehicle.current_stop_sequence = 3
            continue
        if i % 11 == 0:  # so are alerts in a trips feed
            e.alert.header_text.translation.add().text = "hello"
            continue
        tu = e.trip_update
        tu.trip.trip_id = f"t{i}"
        tu.trip.route_id = random.choice(["A", "C", "E", "H"])
        # An unknown extension field (like NYCT's 1001) must be skipped cleanly.
        raw = tu.trip.SerializeToString() + bytes([0xCA, 0x3E, 0x04, 0x0A, 0x02, 0x30, 0x31])
        tu.trip.Clear()
        tu.trip.MergeFromString(raw)
        stops = random.sample(["A27", "A28", "A31", "A32", "A24", "A15", "A09", "H11"], k=4)
        d = random.choice("NS")
        t = NOW + random.randint(-60, 3600)
        for j, s in enumerate(stops):
            st = tu.stop_time_update.add()
            st.stop_id = s + d
            if j == 0 and random.random() < 0.5:
                st.departure.time = t  # first stop: departure only
            else:
                st.arrival.time = t
                st.departure.time = t + 30
            if s == "A27":
                expected.append(f"{tu.trip.route_id} {s}{d} {stops[-1]}{d} {t} {j}")
            t += random.randint(60, 300)
    data = f.SerializeToString()
    path.write_bytes(data)
    return sorted(expected), len(data)


def alerts_feed(path):
    f = rt.FeedMessage()
    f.header.gtfs_realtime_version = "1.0"
    f.header.timestamp = NOW

    def alert(routes, text, periods=(), spanish=True, html=True):
        a = f.entity.add(id=str(len(f.entity))).alert
        for s, e in periods:
            p = a.active_period.add()
            if s:
                p.start = s
            if e:
                p.end = e
        for r in routes:
            a.informed_entity.add(route_id=r)
        a.informed_entity.add(stop_id="A27N")  # stop-only selector: no route
        if spanish:
            a.header_text.translation.add(text="Retrasos", language="es")
        if html:
            a.header_text.translation.add(text="<p>html</p>", language="en-html")
        a.header_text.translation.add(text=text, language="en")
        a.description_text.translation.add(text="long description " * 20, language="en")

    alert(["A", "C"], "[A][C] Delays", periods=[(NOW - 60, NOW + 600)])
    alert(["E"], "Future work", periods=[(NOW + 3600, NOW + 7200)])         # not active yet
    alert(["F"], "Past work", periods=[(NOW - 7200, NOW - 3600)])           # over
    alert(["G"], "Two windows", periods=[(NOW - 7200, NOW - 3600), (NOW - 10, 0)])
    alert(["1", "1", "2"], "No period", spanish=False, html=False)         # duplicate route listed once
    alert([], "No route")                                                   # skipped: names no route
    expected = ["A,C|[A][C] Delays", "G|Two windows", "1,2|No period"]
    path.write_bytes(f.SerializeToString())
    return expected


with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    expected, size = trips_feed(tmp / "trips.pb")
    got, ok = run("trips", tmp / "trips.pb")
    check(ok, "trips feed: decoder reported failure")
    check(sorted(got) == expected, f"trips: expected {len(expected)} arrivals, got {len(got)}")

    got, ok = run("trips", tmp / "trips.pb", size // 2)
    check(not ok, "truncated feed should report failure")
    check(0 < len(got) < len(expected), "truncated feed should still give the arrivals before the cut")

    expected = alerts_feed(tmp / "alerts.pb")
    got, ok = run("alerts", tmp / "alerts.pb")
    check(ok, "alerts feed: decoder reported failure")
    check(got == expected, f"alerts: expected {expected}, got {got}")

print("gtfsrt: ok" if not failures else f"gtfsrt: {failures} failure(s)")
sys.exit(1 if failures else 0)

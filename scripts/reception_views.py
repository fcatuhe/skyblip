"""The second-by-second, binned and drop views reception_check.py prints on request.

Each view reads the seconds reception_check.seconds_of() builds, whose counts are already the
difference between two records, so a row never spans a gap, a boot or a hole in time.
"""
import statistics

FRAME_BINS = (0, 100, 600, 900, 1200, 1500)
DROP_AIRCRAFT = 6
DROP_WINDOW_S = 10

SECOND_COLUMNS = (
    ("trk", lambda second: second.reception.get("tracked", 0)),
    ("acft", lambda second: second.reception.get("aircraft", 0)),
    ("frm", lambda second: second.counts.get("frames", 0)),
    ("sq", lambda second: second.counts.get("squitters", 0)),
    ("pos", lambda second: second.counts.get("positions", 0)),
    ("fold", lambda second: second.counts.get("folded", 0)),
    ("crc", lambda second: second.counts.get("crc", 0)),
    ("imp", lambda second: second.counts.get("impossible_formats", 0)),
    ("one", lambda second: second.counts.get("one_bit_errors", 0)),
    ("two", lambda second: second.counts.get("two_bit_errors", 0)),
    ("allc", lambda second: second.counts.get("all_calls", 0)),
    ("repl", lambda second: second.counts.get("replies", 0)),
    ("noise", lambda second: second.receiver.get("noise_dbm", "")),
    ("thr", lambda second: second.receiver.get("threshold_dbm", "")),
    ("fifo", lambda second: (second.screening or {}).get("fifo_peak_frames", "")),
    ("q", lambda second: (second.screening or {}).get("queue_peak_frames", "")),
    ("busy", lambda second: second.counts.get("drain_busy_ms", 0)),
    ("wake", lambda second: second.counts.get("drains", 0)),
    ("irqw", lambda second: second.counts.get("irq_wakes", 0)),
    ("spi", lambda second: second.counts.get("transactions", 0)),
    ("poll", lambda second: second.counts.get("poll_ms", 0)),
    ("bwait", lambda second: second.counts.get("busy_wait_ms", 0)),
    ("passus", lambda second: (second.loop or {}).get("worst_pass_us", "")),
    ("service", lambda second: (second.loop or {}).get("worst_service", "")),
)


def per_second(seconds, stamp):
    lines = ["%-19s " % "utc" + " ".join("%6s" % name for name, _ in SECOND_COLUMNS)]
    for second in seconds:
        lines.append("%-19s " % stamp(second) +
                     " ".join("%6s" % value(second) for _, value in SECOND_COLUMNS))
    return lines


def binned(seconds):
    lines = ["%-10s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s" % (
        "frames/s", "secs", "sq/s", "pos/s", "imp/s", "repl/s", "p10", "p50", "p90", "spi/s",
        "pollms", "trk")]
    edges = FRAME_BINS + (None,)
    for low, high in zip(edges, edges[1:]):
        inside = [second for second in seconds if low <= rate(second, "frames")
                  and (high is None or rate(second, "frames") < high)]
        if not inside:
            continue
        noise = sorted(second.receiver["noise_dbm"] for second in inside
                       if "noise_dbm" in second.receiver)
        lines.append("%-10s %6d %6.1f %6.1f %6.0f %6.0f %6s %6s %6s %6.0f %6.0f %6.1f" % (
            "%d-%s" % (low, high if high is not None else ""), len(inside),
            mean(inside, "squitters"), mean(inside, "positions"),
            mean(inside, "impossible_formats"), mean(inside, "replies"),
            quantile(noise, 0.1), quantile(noise, 0.5), quantile(noise, 0.9),
            mean(inside, "transactions"), mean(inside, "poll_ms"),
            statistics.mean(second.reception.get("tracked", 0) for second in inside)))
    return lines


def drops(seconds, stamp):
    found = []
    last_end = None
    for index, second in enumerate(seconds):
        if last_end is not None and second.at_s <= last_end:
            continue
        window = [later for later in seconds[index:] if later.stretch == second.stretch
                  and later.at_s - second.at_s <= DROP_WINDOW_S]
        before = second.reception.get("tracked", 0)
        lowest = min(window, key=lambda later: later.reception.get("tracked", 0))
        if before - lowest.reception.get("tracked", 0) < DROP_AIRCRAFT:
            continue
        lead = [earlier for earlier in seconds if earlier.stretch == second.stretch
                and 0 <= lowest.at_s - earlier.at_s < DROP_WINDOW_S]
        found.append("%s tracked %d -> %d by %s, the %d s up to it: %d frames/s, "
                     "%.1f squitters/s" % (
            stamp(second), before, lowest.reception.get("tracked", 0), stamp(lowest), len(lead),
            statistics.mean(rate(earlier, "frames") for earlier in lead),
            statistics.mean(rate(earlier, "squitters") for earlier in lead)))
        last_end = lowest.at_s
    return ["%d drops of %d tracked aircraft or more within %d s" % (
        len(found), DROP_AIRCRAFT, DROP_WINDOW_S)] + ["  " + line for line in found]


def rate(second, field):
    return second.counts.get(field, 0) / second.elapsed_s


def mean(seconds, field):
    return statistics.mean(rate(second, field) for second in seconds)


def quantile(values, fraction):
    return values[int(fraction * (len(values) - 1))] if values else ""

#!/usr/bin/env python3
import argparse
import collections
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import blip_ndjson as ndjson  # noqa: E402

WRAP = 1 << 16

DUTY_MAX_PERIOD_S = 60

ELAPSED = ("elapsed", None, 0)

Consumer = collections.namedtuple("Consumer", "name milliamps counter cited source fitted",
                                  defaults=(None,))

Board = collections.namedtuple("Board", "name curve consumers")

INCLINOMETER = 1 << 14
ADSB_RECEIVER = 1 << 15


def on_ms(field):
    return ("ms", field, 0)


def events(field, each_ms):
    return ("count", field, each_ms)


PROCESSOR = Consumer("nRF52840, flash, rails", 3.5, ELAPSED, False,
                     "10 ms service pass, UARTE at 115200, no CONFIG_PM")
BLUETOOTH = Consumer("Bluetooth connected", 1.5, on_ms("ble_connected_ms"), False,
                     "three connections at a 498-byte MTU")
ANNUNCIATOR = Consumer("buzzer and haptic", 40.0, on_ms("annunciator_ms"), False,
                       "a motor and a magnet nobody has metered")

T_ECHO = Board("T-Echo", "one unit's runs per pack in boards/lilygo/t_echo_plus/pack.h", (
    Consumer("GNSS receiver", 29.0, ELAPSED, True,
             "L76K hardware design V1.0 table 2, tracking"),
    PROCESSOR,
    Consumer("IMU hub", 0.6, ELAPSED, False,
             "BHI260AP accelerometer only, the gyroscope is never read", INCLINOMETER),
    Consumer("barometer, lamp, divider", 0.4, ELAPSED, False,
             "BME280 forced 4/s, IIR 4, our driver, non-blocking"),
    Consumer("868 MHz receive", 4.8, on_ms("rx_armed_ms"), True,
             "SX1262 DS 1.2 table 3-5, Rx boosted FSK on the DC-DC"),
    Consumer("radio TCXO", 2.0, on_ms("rx_armed_ms"), False,
             "DS 1.2 excludes the TCXO from every figure it gives"),
    Consumer("868 MHz transmit", 90.0, on_ms("tx_keyed_ms"), True,
             "DS 1.2 table 3-6, +14 dBm through the +22 dBm PA config sx1262.h writes"),
    Consumer("panel partial refresh", 8.0, events("panel_partial_refreshes", 460), False,
             "460 ms is GxEPD2's D67 partial settle, ssd1681.h"),
    Consumer("panel full refresh", 8.0, events("panel_full_refreshes", 2500), False,
             "2.5 s full settle, ssd1681.h and shutdown.h kParkSettleMs"),
    Consumer("backlight", 20.0, on_ms("backlight_ms"), False, "an LED nobody has metered"),
    BLUETOOTH,
    ANNUNCIATOR,
))

MESHTRACKER_X1 = Board("MeshTracker X1", "one unit's run in boards/seeed/meshtracker_x1/pack.h", (
    Consumer("GNSS receiver", 23.0, ELAPSED, True,
             "LC29H specification V1.7 key features table, the AG3335 on L1 and L5, tracking"),
    PROCESSOR,
    Consumer("barometer, lamp, divider", 0.4, ELAPSED, False,
             "SPA06 triggered once a second, our driver, non-blocking"),
    Consumer("1090 MHz receive", 7.9, on_ms("rx_armed_ms"), True,
             "LR2021 DS 2.1 table 3-6, MSK 2 Mbps on the LF path, nearest the OOK lr2021.h asks"),
    Consumer("radio TCXO", 2.0, on_ms("rx_armed_ms"), False,
             "DS 2.1 takes every current on a crystal"),
    BLUETOOTH,
    ANNUNCIATOR,
))


def board_of(capabilities):
    if capabilities is not None and capabilities & ADSB_RECEIVER:
        return MESHTRACKER_X1
    return T_ECHO


AIRBORNE_KEYED_MS_PER_MINUTE = 160

FLIGHT_RUN_UNSENT_BURSTS_PER_MINUTE = 54
BURST_KEYED_MS = 5

PARKED, AIRBORNE, SIMULATED = "parked", "airborne", "simulated flight"

FULL_PERCENT = 99


class Run:

    def __init__(self, session):
        self.session = session
        self.notes = []
        self.records = []

    @property
    def profile(self):
        for record in self.records:
            if record["type"] == "boot" and "profile" in record:
                return record["profile"]
        return None

    @property
    def duty(self):
        return [record for record in self.records if record["type"] == "duty"]

    @property
    def capabilities(self):
        boots = [record for record in self.records if record["type"] == "boot"]
        return boots[0]["capabilities"] if boots else None

    @property
    def board(self):
        return board_of(self.capabilities)

    @property
    def listening_uncounted(self):
        return self.board is MESHTRACKER_X1 and all(
            record["rx_armed_ms"] == 0 for record in self.duty)

    @property
    def gaps(self):
        return [record for record in self.records if record["type"] == "gap"]

    @property
    def unreadable(self):
        return [record for record in self.records if record.get("error")]


def read(path):
    runs = {}
    order = []
    for line in ndjson.read_ndjson(path):
        if line.get("log") not in (None, "diagnostics"):
            continue
        if line.get("store") not in (None, "diagnostics"):
            continue
        number = line.get("session")
        if number is None:
            continue
        if number not in runs:
            runs[number] = Run(number)
            order.append(number)
        if ndjson.is_note(line):
            runs[number].notes.append(line)
        elif "index" in line:
            runs[number].records.append(line)
    for run in runs.values():
        run.records.sort(key=lambda record: record["index"])
    return [runs[number] for number in order]


def stamp(record):
    phase = record["into_ms"] / 1000.0 if record.get("phase_valid") else 0.0
    return record["at_s"] + phase


def delta(before, after, field):
    return (after[field] - before[field]) % WRAP


def on_battery_alone(power):
    return not (power["external_power"] or power["charging"])


def refused(before, after, between):
    if after["index"] - before["index"] - 1 > len(between):
        return "indices are missing inside the interval"
    if any(record.get("error") for record in between):
        return "a slot inside the interval is unreadable"
    if any(record["type"] == "gap" for record in between):
        return "the ring refused records inside the interval"
    if any(record["type"] == "boot" for record in between):
        return "the ring recycled under the session inside the interval"
    if before["utc_dated"] != after["utc_dated"]:
        return "the clock became UTC-dated inside the interval"
    if stamp(after) <= stamp(before):
        return "the interval does not move forwards"
    if stamp(after) - stamp(before) > DUTY_MAX_PERIOD_S:
        return "the interval is longer than the %d s a counter can span" % DUTY_MAX_PERIOD_S
    if not all(on_battery_alone(record) for record in between if record["type"] == "power"):
        return "the cell was on external power or charging"
    return None


def superseded(duty, following):
    return duty["utc_dated"] == following["utc_dated"] and stamp(duty) == stamp(following)


def duty_pairs(run):
    at = [position for position, record in enumerate(run.records) if record["type"] == "duty"]
    at = [current for current, following in zip(at, at[1:])
          if not superseded(run.records[current], run.records[following])] + at[-1:]
    for start, end in zip(at, at[1:]):
        yield run.records[start], run.records[end], run.records[start + 1:end]


def fitted(consumer, capabilities):
    return consumer.fitted is None or capabilities is None or bool(capabilities & consumer.fitted)


def interval_charge(before, after, seconds, capabilities=None, listening_uncounted=False):
    charge = {}
    for consumer in board_of(capabilities).consumers:
        if not fitted(consumer, capabilities):
            charge[consumer.name] = 0.0
            continue
        kind, field, each_ms = consumer.counter
        if kind == "elapsed" or (listening_uncounted and field == "rx_armed_ms"):
            on_seconds = seconds
        elif kind == "ms":
            on_seconds = delta(before, after, field) / 1000.0
        else:
            on_seconds = delta(before, after, field) * each_ms / 1000.0
        charge[consumer.name] = consumer.milliamps * on_seconds
    return charge


def posture(before, after, seconds, simulating=False):
    keyed_per_minute = delta(before, after, "tx_keyed_ms") * 60.0 / seconds
    if keyed_per_minute >= AIRBORNE_KEYED_MS_PER_MINUTE:
        return AIRBORNE
    return SIMULATED if simulating else PARKED


def unsent_transmit_milliamps(board, simulated_s, seconds):
    transmit = next((consumer for consumer in board.consumers
                     if consumer.counter == on_ms("tx_keyed_ms")), None)
    if transmit is None:
        return None
    keyed_share = FLIGHT_RUN_UNSENT_BURSTS_PER_MINUTE * BURST_KEYED_MS / 60000.0
    return transmit.milliamps * keyed_share * simulated_s / seconds


def model(run):
    charge = {consumer.name: 0.0 for consumer in run.board.consumers}
    held = {AIRBORNE: 0.0, PARKED: 0.0, SIMULATED: 0.0}
    simulating = run.profile == "flight_run"
    seconds = 0.0
    skipped = []
    for before, after, between in duty_pairs(run):
        reason = refused(before, after, between)
        if reason:
            skipped.append(reason)
            continue
        span = stamp(after) - stamp(before)
        for name, spent in interval_charge(before, after, span, run.capabilities,
                                           run.listening_uncounted).items():
            charge[name] += spent
        held[posture(before, after, span, simulating)] += span
        seconds += span
    return charge, seconds, held, skipped


def discharge(run):
    stretch = []
    for power in (record for record in run.records if record["type"] == "power"):
        if not on_battery_alone(power):
            stretch = []
        elif stretch and stretch[-1]["utc_dated"] != power["utc_dated"]:
            stretch = [power]
        else:
            stretch.append(power)
    return stretch


def short_of_whole(stretch):
    readings = [record for record in stretch if record["battery_valid"]]
    if not readings:
        return "no believable reading on battery alone"
    if stretch[-1]["power_level"] != "flat":
        return "it did not end at cutoff, the last level read %s" % stretch[-1]["power_level"]
    if readings[0]["percent"] < FULL_PERCENT:
        return "it did not start full, the first reading on battery alone is %d%%" % (
            readings[0]["percent"])
    return None


def measure(run, pack_mah):
    if pack_mah is None:
        return None, "pass --pack-mah, the device cannot know the pack it runs on"
    stretch = discharge(run)
    readings = [record for record in stretch if record["battery_valid"]]
    whole = short_of_whole(stretch) is None
    if len(readings) < 2 and not whole:
        return None, "fewer than two believable readings on battery alone"
    first = readings[0]
    last = stretch[-1] if whole else readings[-1]
    hours = (stamp(last) - stamp(first)) / 3600.0
    if hours <= 0:
        return None, "the readings on battery alone span no time"
    points = first["percent"] - last["percent"]
    if not whole and points <= 0:
        return None, "the gauge did not fall, %d%% to %d%%" % (first["percent"], last["percent"])
    spent_mah = pack_mah if whole else pack_mah * points / 100.0
    return {
        "hours": hours,
        "mah": spent_mah,
        "milliamps": spent_mah / hours,
        "whole": whole,
        "points": points,
        "from_mv": first["cell_mv"],
        "to_mv": readings[-1]["cell_mv"],
        "from_level": first["power_level"],
        "to_level": last["power_level"],
    }, None


def clock(seconds):
    return "%dh %02dm" % (int(seconds) // 3600, int(seconds) % 3600 // 60)


def caveats(run, skipped, out):
    out("caveats")
    for line in ndjson.caveat_lines(run.notes, run.records):
        out("  " + line)
    for line in ndjson.missing_index_lines(run.records):
        out("  " + line)
    for bad in run.unreadable:
        out("  unreadable at index %d: %s" % (bad["index"], bad["error"]))
    for gap in run.gaps:
        out("  a gap record: %d records the ring had to refuse, over %.1f s"
            % (gap["dropped"], gap["span_ms"] / 1000.0))
    if run.capabilities is None:
        out("  no boot record: every row is charged as if the unit were a T-Echo with every part")
    if run.listening_uncounted:
        out("  a build that counts no 1090 MHz listening: the receiver is charged for every interval")
    shortfall = short_of_whole(discharge(run))
    if shortfall:
        out("  not a whole run: %s" % shortfall)
    for reason in dict.fromkeys(skipped):
        out("  %d intervals dropped: %s" % (skipped.count(reason), reason))
    consumers = run.board.consumers
    cited = sum(1 for consumer in consumers if consumer.cited)
    out("  no current in the table was metered on this board: %d of %d cite a datasheet, "
        "%d are estimates" % (cited, len(consumers), len(consumers) - cited))


def report(run, pack_mah, out):
    charge, seconds, held, skipped = model(run)
    cell, unmeasured = measure(run, pack_mah)

    out("run %d, %d records" % (run.session, len(run.records)))
    out("")
    caveats(run, skipped, out)
    if not seconds:
        out("")
        out("no interval this corpus can vouch for: nothing to budget")
        return
    out("")

    out("board     %s" % run.board.name)
    out("span      %s of Duty intervals" % clock(seconds))
    if cell:
        out("cell      %s   %d -> %d mV   %s -> %s"
            % (clock(cell["hours"] * 3600), cell["from_mv"], cell["to_mv"],
               cell["from_level"], cell["to_level"]))
    out("posture   airborne %s, parked %s" % (clock(held[AIRBORNE]), clock(held[PARKED])))
    if held[SIMULATED]:
        out("          simulated flight %s: the glass flew, the air and the flight log stayed on "
            "the ground" % clock(held[SIMULATED]))
    out("")

    modelled_mas = sum(charge.values())
    out("%-26s %8s %7s %6s  %s" % ("consumer", "mAh", "mA", "share", "milliamps from"))
    for consumer in run.board.consumers:
        charge_mas = charge[consumer.name]
        if charge_mas <= 0:
            continue
        out("%-26s %8.1f %7.2f %5.0f%%  %s%s"
            % (consumer.name, charge_mas / 3600.0, charge_mas / seconds, 100.0 * charge_mas / modelled_mas,
               "" if consumer.cited else "(est) ", consumer.source))
    out("%-26s %8.1f %7.2f %5.0f%%" % ("modelled", modelled_mas / 3600.0,
                                       modelled_mas / seconds, 100.0))
    unsent = unsent_transmit_milliamps(run.board, held[SIMULATED], seconds)
    if held[SIMULATED] and unsent is not None:
        out("%-26s %8s %+7.2f         %d bursts a minute a flier keys and a grounded unit may not"
            % ("transmit not sent", "", unsent, FLIGHT_RUN_UNSENT_BURSTS_PER_MINUTE))

    if not cell:
        out("")
        out("no measured draw: %s" % unmeasured)
        return
    out("%-26s %8.1f %7.2f         %s"
        % ("measured", cell["mah"], cell["milliamps"],
           "%g mAh pack, full to cutoff" % pack_mah if cell["whole"]
           else "%g mAh pack, %d points of the gauge's own curve" % (pack_mah, cell["points"])))
    modelled_ma = modelled_mas / seconds
    out("%-26s %8s %+7.2f         the table explains %.0f%% of what the cell lost"
        % ("residual", "", modelled_ma - cell["milliamps"],
           100.0 * modelled_ma / cell["milliamps"]))
    if not cell["whole"]:
        out("")
        out("that measured figure leans on the gauge's discharge curve, %s," % run.board.curve)
        out("and not on this pack: only a run from full to cutoff measures the capacity instead of")
        out("assuming it")


def capacity(text):
    pack_mah = float(text)
    if not pack_mah > 0:
        raise argparse.ArgumentTypeError("a pack holds more than zero mAh, not %s" % text)
    return pack_mah


def main(argv=None):
    parser = argparse.ArgumentParser()
    parser.add_argument("capture", help="NDJSON from blip.py fetch --log diagnostics")
    parser.add_argument("--pack-mah", type=capacity, default=None,
                        help="the cell's rated capacity, which the device cannot know")
    parser.add_argument("--session", type=int, default=None, help="one session, not every one")
    args = parser.parse_args(argv)

    runs = [run for run in read(args.capture)
            if args.session is None or run.session == args.session]
    if not runs:
        print("no diagnostics session in %s" % args.capture)
        return 1
    for at, run in enumerate(runs):
        if at:
            print("")
        report(run, args.pack_mah, print)
    return 0


if __name__ == "__main__":
    sys.exit(main())

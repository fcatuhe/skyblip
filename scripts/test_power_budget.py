#!/usr/bin/env python3
import contextlib
import io
import json
import pathlib
import re
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import blip_ndjson as ndjson  # noqa: E402
import blip_records as records  # noqa: E402
import power_budget  # noqa: E402

FIRMWARE = pathlib.Path(__file__).resolve().parents[1] / "firmware"
PAYLOAD_H = FIRMWARE / "core" / "diagnostics" / "payload.h"
CAPABILITIES_H = FIRMWARE / "ports" / "capabilities.h"
TRANSMIT_H = FIRMWARE / "protocols" / "adsl" / "transmit.h"

BOOT = 1
POWER = 8
GAP = 16
END = 17
DUTY = 18

PHASE_VALID = 0x01
UTC_DATED = 0x02
PROFILE_RECORDED = 0x04
CHARGING = 0x04
EXTERNAL_POWER = 0x08
GAUGE_VALID = 0x10

FIX_DATED_AT = 1_700_000_000

FULLY_FITTED = 32767
PLAIN_T_ECHO = 12239
BRAVO_ON_X1 = 49146

ERASED = b"\xff" * 24

LEVELS = {name: code for code, name in enumerate(records.POWER_LEVEL)}


def slot(type_id, payload, flags, at_s, into_ms=0):
    raw = bytearray(24)
    raw[0] = type_id
    raw[1] = flags
    raw[2:4] = into_ms.to_bytes(2, "little")
    raw[4:8] = at_s.to_bytes(4, "little")
    raw[8:8 + len(payload)] = payload
    return bytes(raw)


def duty(at_s, partial=0, full=0, backlight_ms=0, rx_armed_ms=0, tx_keyed_ms=0,
         ble_connected_ms=0, annunciator_ms=0, flags=PHASE_VALID):
    counters = (partial, full, backlight_ms, rx_armed_ms, tx_keyed_ms, ble_connected_ms,
                annunciator_ms)
    payload = b"".join((value % power_budget.WRAP).to_bytes(2, "little") for value in counters)
    return slot(DUTY, payload, flags, at_s)


def power(at_s, cell_mv=4187, percent=100, level="normal", flags=PHASE_VALID | GAUGE_VALID):
    payload = bytearray(16)
    payload[0:2] = cell_mv.to_bytes(2, "little")
    payload[10] = percent
    payload[11] = LEVELS[level]
    return slot(POWER, bytes(payload), flags, at_s)


def gap(at_s, dropped=12, span_ms=360000):
    payload = bytearray(16)
    payload[0:4] = dropped.to_bytes(4, "little")
    payload[4:8] = span_ms.to_bytes(4, "little")
    return slot(GAP, bytes(payload), PHASE_VALID, at_s)


def boot(at_s, capabilities=FULLY_FITTED, profile=None):
    payload = bytearray(capabilities.to_bytes(4, "little") + bytes(12))
    if profile is None:
        return slot(BOOT, bytes(payload), PHASE_VALID, at_s)
    payload[14] = records.ENUMS["profile"].index(profile)
    return slot(BOOT, bytes(payload), PHASE_VALID | PROFILE_RECORDED, at_s)


def end(at_s, flags=PHASE_VALID):
    return slot(END, bytes(16), flags, at_s)


def discharging(seconds, from_percent=100, to_percent=0, closing_level="flat", rx_share=0.0,
                start_s=0, clock=0, period_s=30):
    raw_records = []
    for at in list(range(0, seconds, period_s)) + [seconds]:
        percent = round(from_percent + (to_percent - from_percent) * at / seconds)
        level = closing_level if at == seconds else "normal" if percent > 20 else "low"
        raw_records.append(power(start_s + at, cell_mv=4187 - 986 * at // seconds, percent=percent,
                          level=level, flags=PHASE_VALID | GAUGE_VALID | clock))
        raw_records.append(duty(start_s + at, rx_armed_ms=int(rx_share * at * 1000),
                         flags=PHASE_VALID | clock))
    return raw_records


def whole_run(seconds, **kwargs):
    return [boot(0)] + discharging(seconds, **kwargs) + [end(seconds)]


def session_lines(raw_records, session=1, closed=True, truncated=False, missing=()):
    raw = b"".join(raw_records)
    decoded = records.decode_chunk("diagnostics", raw, 0, 0)
    lines = []
    sink = ndjson.SessionSink("diagnostics", {"session": session, "records": len(raw_records),
                                               "closed": closed, "truncated": truncated},
                               lines.append)
    for record in decoded:
        if record["index"] not in missing:
            sink.write(record)
    sink.finish(complete=True)
    return lines


class Case(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name)

    def capture(self, lines):
        path = self.folder / "capture.ndjson"
        path.write_text("".join(json.dumps(line) + "\n" for line in lines), encoding="utf-8")
        return str(path)

    def only_run(self, raw_records, **kwargs):
        runs = power_budget.read(self.capture(session_lines(raw_records, **kwargs)))
        self.assertEqual(len(runs), 1)
        return runs[0]

    def text(self, run, pack_mah=None):
        lines = []
        power_budget.report(run, pack_mah, lines.append)
        return "\n".join(lines)


class Deltas(Case):
    def test_a_counter_that_wrapped_gives_the_movement_and_not_a_negative(self):
        before = self.only_run([duty(0, rx_armed_ms=65500)]).duty[0]
        after = self.only_run([duty(30, rx_armed_ms=100)]).duty[0]
        self.assertEqual(power_budget.delta(before, after, "rx_armed_ms"), 136)

    def test_the_dwell_map_reads_as_the_receiver_being_armed_most_of_the_second(self):
        run = self.only_run([duty(0), duty(30, rx_armed_ms=29670)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertEqual(seconds, 30)
        self.assertAlmostEqual(charge["868 MHz receive"], 4.8 * 29.67, places=3)

    def test_a_panel_refresh_costs_its_waveform_and_not_the_whole_interval(self):
        run = self.only_run([duty(0), duty(30, partial=2, full=1)])
        charge, _, _, _ = power_budget.model(run)
        self.assertAlmostEqual(charge["panel partial refresh"], 8.0 * 2 * 0.460, places=3)
        self.assertAlmostEqual(charge["panel full refresh"], 8.0 * 2.5, places=3)

    def test_the_whole_budget_of_one_flying_interval(self):
        run = self.only_run([duty(0), duty(30, partial=1, rx_armed_ms=29670, tx_keyed_ms=159)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertAlmostEqual(sum(charge.values()) / seconds, 40.825, places=3)


class Capabilities(Case):
    def test_a_unit_without_an_inclinometer_is_not_charged_for_the_imu_hub(self):
        run = self.only_run([boot(0, PLAIN_T_ECHO), duty(0), duty(30)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertEqual(charge["IMU hub"], 0)
        self.assertAlmostEqual(charge["GNSS receiver"], 29.0 * seconds, places=6)
        self.assertNotIn("IMU hub", self.text(run))

    def test_a_unit_with_an_inclinometer_is_charged_for_the_imu_hub(self):
        run = self.only_run([boot(0, FULLY_FITTED), duty(0), duty(30)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertAlmostEqual(charge["IMU hub"], 0.6 * seconds, places=6)

    def test_a_run_whose_boot_record_is_gone_is_charged_everything_and_says_so(self):
        run = self.only_run([duty(0), duty(30)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertAlmostEqual(charge["IMU hub"], 0.6 * seconds, places=6)
        self.assertIn("no boot record: every row is charged as if the unit were a T-Echo with "
                      "every part", self.text(run))


class Boards(Case):
    def test_a_unit_with_an_adsb_receiver_is_charged_as_a_meshtracker_x1(self):
        run = self.only_run([boot(0, BRAVO_ON_X1), duty(0), duty(30)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertAlmostEqual(charge["GNSS receiver"], 23.0 * seconds, places=6)
        self.assertNotIn("868 MHz receive", charge)
        self.assertIn("board     MeshTracker X1", self.text(run))

    def test_bravo_charges_its_receiver_for_the_time_the_duty_says_it_listened(self):
        run = self.only_run([boot(0, BRAVO_ON_X1), duty(0, rx_armed_ms=500),
                             duty(30, rx_armed_ms=20500)])
        charge, _, _, _ = power_budget.model(run)
        self.assertAlmostEqual(charge["1090 MHz receive"], 7.9 * 20, places=6)
        self.assertAlmostEqual(charge["radio TCXO"], 2.0 * 20, places=6)
        self.assertNotIn("counts no 1090 MHz listening", self.text(run))

    def test_a_bravo_build_that_counts_no_listening_is_charged_for_the_whole_run_and_says_so(self):
        run = self.only_run([boot(0, BRAVO_ON_X1), duty(0), duty(30)])
        charge, seconds, _, _ = power_budget.model(run)
        self.assertAlmostEqual(charge["1090 MHz receive"], 7.9 * seconds, places=6)
        self.assertAlmostEqual(charge["radio TCXO"], 2.0 * seconds, places=6)
        gnss, processor, barometer, receive, tcxo = 23.0, 3.5, 0.4, 7.9, 2.0
        self.assertAlmostEqual(sum(charge.values()) / seconds,
                               gnss + processor + barometer + receive + tcxo, places=6)
        self.assertIn("a build that counts no 1090 MHz listening: the receiver is charged for "
                      "every interval", self.text(run))

    def test_a_t_echo_that_never_armed_its_receiver_is_charged_nothing_for_it(self):
        run = self.only_run([boot(0, PLAIN_T_ECHO), duty(0), duty(30)])
        charge, _, _, _ = power_budget.model(run)
        self.assertEqual(charge["868 MHz receive"], 0)

    def test_a_bravo_flight_run_has_no_transmit_it_could_not_send(self):
        run = self.only_run([boot(0, BRAVO_ON_X1, profile="flight_run"), duty(0), duty(60)])
        report = self.text(run)
        self.assertIn("simulated flight 0h 01m", report)
        self.assertNotIn("transmit not sent", report)

    def test_a_partial_bravo_run_leans_on_the_x1_curve(self):
        raw_records = whole_run(3600, from_percent=80, to_percent=60, closing_level="normal")
        raw_records[0] = boot(0, BRAVO_ON_X1)
        report = self.text(self.only_run(raw_records), 1100)
        self.assertIn("one unit's run in boards/seeed/meshtracker_x1/pack.h", report)

    def test_every_curve_the_report_names_is_a_file_in_the_firmware(self):
        for board in (power_budget.T_ECHO, power_budget.MESHTRACKER_X1):
            path = board.curve.split(" in ")[-1]
            self.assertTrue((FIRMWARE / path).is_file(), path)

    def test_a_t_echo_keeps_the_t_echo_table(self):
        run = self.only_run([boot(0, PLAIN_T_ECHO), duty(0), duty(30)])
        self.assertIs(run.board, power_budget.T_ECHO)
        self.assertIn("board     T-Echo", self.text(run))


class Postures(Case):
    def test_keying_just_under_the_threshold_reads_parked(self):
        run = self.only_run([duty(0), duty(60, tx_keyed_ms=159)])
        _, _, held, _ = power_budget.model(run)
        self.assertEqual(held["parked"], 60)
        self.assertEqual(held["airborne"], 0)

    def test_keying_at_the_threshold_reads_airborne(self):
        run = self.only_run([duty(0), duty(60, tx_keyed_ms=160)])
        _, _, held, _ = power_budget.model(run)
        self.assertEqual(held["airborne"], 60)
        self.assertEqual(held["parked"], 0)


class FlightRuns(Case):
    def test_a_flight_run_keyed_as_parked_reads_as_simulated_flight_not_parked(self):
        run = self.only_run([boot(0, profile="flight_run"), duty(0), duty(60, tx_keyed_ms=58)])
        _, _, held, _ = power_budget.model(run)
        self.assertEqual(held["simulated flight"], 60)
        self.assertEqual(held["parked"], 0)

    def test_a_flight_run_actually_flown_still_reads_airborne(self):
        run = self.only_run([boot(0, profile="flight_run"), duty(0), duty(60, tx_keyed_ms=318)])
        _, _, held, _ = power_budget.model(run)
        self.assertEqual(held["airborne"], 60)

    def test_a_boot_older_than_the_profile_byte_reads_parked_as_before(self):
        run = self.only_run([boot(0), duty(0), duty(60, tx_keyed_ms=58)])
        self.assertIsNone(run.profile)
        _, _, held, _ = power_budget.model(run)
        self.assertEqual(held["parked"], 60)

    def test_a_power_run_keyed_as_parked_reads_parked(self):
        run = self.only_run([boot(0, profile="power_run"), duty(0), duty(60, tx_keyed_ms=58)])
        _, _, held, _ = power_budget.model(run)
        self.assertEqual(held["parked"], 60)

    def test_the_transmit_a_flight_run_could_not_send_is_printed_beside_the_model(self):
        report = self.text(self.only_run([boot(0, profile="flight_run"), duty(0),
                                          duty(60, tx_keyed_ms=58)]))
        self.assertIn("simulated flight 0h 01m", report)
        self.assertIn("transmit not sent", report)
        self.assertIn("+0.40", report)
        self.assertAlmostEqual(
            power_budget.unsent_transmit_milliamps(power_budget.T_ECHO, 60, 60), 0.405)

    def test_a_burst_keys_for_the_air_time_the_firmware_books(self):
        booked = re.search(r"kAirTimeMs = (\d+);", TRANSMIT_H.read_text(encoding="utf-8"))
        self.assertIsNotNone(booked, "kAirTimeMs moved out of %s" % TRANSMIT_H)
        self.assertEqual(power_budget.BURST_KEYED_MS, int(booked.group(1)))


class Holes(Case):
    def refusal(self, raw_records, **kwargs):
        charge, seconds, _, skipped = power_budget.model(self.only_run(raw_records, **kwargs))
        self.assertEqual(seconds, 0)
        self.assertEqual(sum(charge.values()), 0)
        return skipped

    def test_an_interval_the_ring_refused_records_inside_is_not_budgeted(self):
        self.assertEqual(self.refusal([duty(0), gap(15), duty(30, rx_armed_ms=29670)]),
                         ["the ring refused records inside the interval"])

    def test_a_gap_is_named_before_any_number_is_printed(self):
        report = self.text(self.only_run([duty(0), gap(15, dropped=412), duty(30)]))
        self.assertIn("412 records the ring had to refuse", report)
        self.assertIn("nothing to budget", report)

    def test_the_interval_a_fix_dated_mid_run_cannot_be_subtracted(self):
        dated = duty(FIX_DATED_AT, flags=PHASE_VALID | UTC_DATED)
        self.assertEqual(self.refusal([duty(10), dated]),
                         ["the clock became UTC-dated inside the interval"])

    def test_an_interval_with_an_index_missing_inside_is_not_budgeted(self):
        run = self.only_run([duty(0), power(15), duty(30, rx_armed_ms=100)], missing=(1,))
        _, seconds, _, skipped = power_budget.model(run)
        self.assertEqual(seconds, 0)
        self.assertEqual(skipped, ["indices are missing inside the interval"])
        self.assertIn("missing indices 1..1", self.text(run))

    def test_an_interval_with_an_unreadable_slot_inside_is_not_budgeted(self):
        run = self.only_run([duty(0), ERASED, duty(30, rx_armed_ms=100)])
        _, seconds, _, skipped = power_budget.model(run)
        self.assertEqual(seconds, 0)
        self.assertEqual(skipped, ["a slot inside the interval is unreadable"])
        self.assertIn("unreadable at index 1: erased", self.text(run))

    def test_an_interval_with_a_boot_record_inside_is_not_budgeted(self):
        self.assertEqual(self.refusal([duty(0), boot(10), duty(30)]),
                         ["the ring recycled under the session inside the interval"])

    def test_two_duty_records_further_apart_than_a_counter_can_span_are_not_subtracted(self):
        self.assertEqual(self.refusal([duty(0), duty(61, rx_armed_ms=100)]),
                         ["the interval is longer than the 60 s a counter can span"])

    def test_an_interval_on_usb_is_not_budgeted_as_drain(self):
        self.assertEqual(
            self.refusal([duty(0), power(30, flags=PHASE_VALID | GAUGE_VALID | EXTERNAL_POWER),
                          duty(30)]),
            ["the cell was on external power or charging"])

    def test_a_park_pair_on_the_instant_of_the_last_regular_pair_drops_no_interval(self):
        raw_records = whole_run(3600)
        raw_records[-3:-3] = [power(3600, percent=0, level="low"), duty(3600)]
        run = self.only_run(raw_records)
        _, seconds, _, skipped = power_budget.model(run)
        self.assertEqual(skipped, [])
        self.assertEqual(seconds, 3600)
        self.assertTrue(power_budget.measure(run, 2400)[0]["whole"])

    def test_a_park_pair_in_the_same_second_keeps_what_the_counters_moved_since(self):
        run = self.only_run([duty(0, flags=0), duty(30, rx_armed_ms=1000, flags=0),
                             duty(30, rx_armed_ms=1400, flags=0)])
        charge, seconds, _, skipped = power_budget.model(run)
        self.assertEqual(skipped, [])
        self.assertEqual(seconds, 30)
        self.assertAlmostEqual(charge["868 MHz receive"], 4.8 * 1.4, places=6)

    def test_a_park_that_writes_a_gap_after_its_pair_still_ends_on_it(self):
        raw_records = whole_run(3600)
        raw_records[-1:-1] = [gap(3600)]
        run = self.only_run(raw_records)
        _, seconds, _, skipped = power_budget.model(run)
        self.assertEqual((seconds, skipped), (3600, []))
        self.assertTrue(power_budget.measure(run, 2400)[0]["whole"])

    def test_two_sessions_are_never_subtracted_across(self):
        path = self.capture(session_lines([duty(0)], session=1)
                            + session_lines([duty(30, rx_armed_ms=100)], session=2))
        for run in power_budget.read(path):
            self.assertEqual(power_budget.model(run)[1], 0)

    def test_a_session_the_device_did_not_close_says_so_and_names_the_dropped_tail(self):
        report = self.text(self.only_run([duty(0), duty(30), duty(60)], closed=False))
        self.assertIn("session 1: not closed", report)
        self.assertIn("session 1: index 2 dropped", report)

    def test_a_run_whose_first_sector_was_recycled_says_so(self):
        report = self.text(self.only_run([duty(0), duty(30)], truncated=True))
        self.assertIn("session 1: truncated", report)


class Measured(Case):
    def measure(self, raw_records, pack_mah=2400):
        return power_budget.measure(self.only_run(raw_records), pack_mah)

    def test_a_run_from_full_to_cutoff_spends_the_pack_and_needs_no_curve(self):
        cell, _ = self.measure(whole_run(7200))
        self.assertTrue(cell["whole"])
        self.assertAlmostEqual(cell["mah"], 2400)
        self.assertAlmostEqual(cell["milliamps"], 1200)

    def test_a_run_a_fix_dated_after_it_started_is_timed_on_the_clock_it_ended_on(self):
        head = [boot(0), power(0), duty(0), power(30), duty(30)]
        tail = discharging(7200, start_s=FIX_DATED_AT, clock=UTC_DATED)
        cell, _ = self.measure(head + tail + [end(FIX_DATED_AT + 7200, flags=UTC_DATED)])
        self.assertTrue(cell["whole"])
        self.assertAlmostEqual(cell["hours"], 2)
        self.assertAlmostEqual(cell["milliamps"], 1200)

    def test_a_cutoff_whose_reading_failed_the_sanity_floor_still_ends_a_whole_run(self):
        raw_records = whole_run(7200)
        raw_records[-3] = power(7200, cell_mv=2100, percent=0, level="flat", flags=PHASE_VALID)
        cell, _ = self.measure(raw_records)
        self.assertTrue(cell["whole"])
        self.assertAlmostEqual(cell["milliamps"], 1200)

    def test_a_run_that_did_not_end_at_cutoff_says_it_is_not_a_whole_run(self):
        run = self.only_run(whole_run(7200, to_percent=40, closing_level="normal"))
        cell, _ = power_budget.measure(run, 2400)
        self.assertFalse(cell["whole"])
        self.assertIn("not a whole run: it did not end at cutoff, the last level read normal",
                      self.text(run, 2400))

    def test_a_run_that_did_not_start_full_says_it_is_not_a_whole_run(self):
        run = self.only_run(whole_run(7200, from_percent=70))
        self.assertIn("not a whole run: it did not start full", self.text(run, 2400))

    def test_a_partial_run_is_read_off_the_gauge_and_says_that_it_was(self):
        run = self.only_run(whole_run(3600, from_percent=80, to_percent=60, closing_level="normal"))
        cell, _ = power_budget.measure(run, 2400)
        self.assertFalse(cell["whole"])
        self.assertAlmostEqual(cell["mah"], 480)
        report = self.text(run, 2400)
        self.assertIn("points of the gauge's own curve", report)
        self.assertIn("one unit's runs per pack in boards/lilygo/t_echo_plus/pack.h", report)

    def test_a_gauge_that_did_not_fall_is_no_measurement_and_says_so(self):
        run = self.only_run(whole_run(3600, from_percent=80, to_percent=80, closing_level="normal"))
        cell, why = power_budget.measure(run, 2400)
        self.assertIsNone(cell)
        self.assertEqual(why, "the gauge did not fall, 80% to 80%")
        self.assertIn("no measured draw: the gauge did not fall", self.text(run, 2400))

    def test_a_gauge_that_rose_is_no_measurement_and_never_a_negative_draw(self):
        cell, why = self.measure(whole_run(3600, from_percent=60, to_percent=65,
                                           closing_level="normal"))
        self.assertIsNone(cell)
        self.assertEqual(why, "the gauge did not fall, 60% to 65%")

    def test_a_run_on_the_charger_throughout_is_no_measurement(self):
        raw_records = [power(at, percent=40 + at // 90, flags=PHASE_VALID | GAUGE_VALID | CHARGING)
                for at in range(0, 3600, 30)]
        cell, why = self.measure(raw_records)
        self.assertIsNone(cell)
        self.assertEqual(why, "fewer than two believable readings on battery alone")

    def test_a_run_unplugged_after_an_hour_is_measured_from_the_unplug(self):
        plugged = [power(at, percent=100, flags=PHASE_VALID | GAUGE_VALID | EXTERNAL_POWER)
                   for at in range(0, 3600, 30)]
        cell, _ = self.measure([boot(0)] + plugged + discharging(7200, start_s=3600))
        self.assertTrue(cell["whole"])
        self.assertAlmostEqual(cell["hours"], 2)

    def test_a_run_the_ring_recycled_under_is_measured_across_the_rotation(self):
        raw_records = whole_run(3600, from_percent=80, to_percent=60, closing_level="normal")
        raw_records[121:121] = [gap(1800), boot(1800)]
        cell, _ = self.measure(raw_records)
        self.assertAlmostEqual(cell["hours"], 1)
        self.assertAlmostEqual(cell["mah"], 480)

    def test_a_reading_the_sanity_floor_threw_away_is_not_a_measurement(self):
        run = self.only_run([power(0, flags=PHASE_VALID), duty(0),
                             power(30, flags=PHASE_VALID), duty(30)])
        self.assertIsNone(power_budget.measure(run, 2400)[0])
        self.assertIn("no measured draw", self.text(run, 2400))

    def test_the_residual_is_what_the_table_does_not_explain(self):
        run = self.only_run(whole_run(3600, rx_share=0.5))
        charge, seconds, _, _ = power_budget.model(run)
        self.assertAlmostEqual(sum(charge.values()) / seconds, 36.9, places=6)
        self.assertAlmostEqual(power_budget.measure(run, 40.0)[0]["milliamps"], 40.0)
        report = self.text(run, 40.0)
        self.assertRegex(report, r"residual +-3\.10 +the table explains 92% of what the cell lost")


class Caveats(Case):
    def test_every_uncited_current_is_counted_out_loud(self):
        report = self.text(self.only_run([duty(0), duty(30)]))
        self.assertIn("no current in the table was metered on this board: 3 of 12 cite a "
                      "datasheet, 9 are estimates", report)
        report = self.text(self.only_run([boot(0, BRAVO_ON_X1), duty(0), duty(30)]))
        self.assertIn("no current in the table was metered on this board: 2 of 7 cite a "
                      "datasheet, 5 are estimates", report)

    def test_a_row_citing_a_datasheet_names_the_table_it_came_from(self):
        for board in (power_budget.T_ECHO, power_budget.MESHTRACKER_X1):
            for consumer in board.consumers:
                self.assertGreater(consumer.milliamps, 0, consumer.name)
                self.assertTrue(consumer.source, consumer.name)
                if consumer.cited:
                    self.assertIn("table", consumer.source.lower(), consumer.name)

    def test_a_file_with_no_diagnostics_session_is_an_error_and_not_an_empty_budget(self):
        empty = self.capture([])
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(power_budget.main([empty]), 1)

    def test_a_pack_of_no_capacity_is_refused_at_the_command_line(self):
        path = self.capture(session_lines(whole_run(3600)))
        for pack_mah in ("0", "-2400", "nan"):
            with self.assertRaises(SystemExit) as refused, \
                    contextlib.redirect_stderr(io.StringIO()):
                power_budget.main([path, "--pack-mah", pack_mah])
            self.assertEqual(refused.exception.code, 2, pack_mah)


class Fields(Case):
    def test_every_duty_field_the_budget_reads_is_a_field_the_decoder_decodes(self):
        decoded = records.decode_diagnostics_record(duty(0))
        for board in (power_budget.T_ECHO, power_budget.MESHTRACKER_X1):
            for consumer in board.consumers:
                kind, field, _ = consumer.counter
                if kind != "elapsed":
                    self.assertIn(field, decoded)

    def test_the_inclinometer_bit_is_the_firmwares(self):
        bit = re.search(r"Inclinometer = 1u << (\d+),", CAPABILITIES_H.read_text(encoding="utf-8"))
        self.assertIsNotNone(bit, "Inclinometer moved out of %s" % CAPABILITIES_H)
        self.assertEqual(power_budget.INCLINOMETER, 1 << int(bit.group(1)))

    def test_the_adsb_receiver_bit_is_the_firmwares(self):
        bit = re.search(r"AdsbReceiver = 1u << (\d+),", CAPABILITIES_H.read_text(encoding="utf-8"))
        self.assertIsNotNone(bit, "AdsbReceiver moved out of %s" % CAPABILITIES_H)
        self.assertEqual(power_budget.ADSB_RECEIVER, 1 << int(bit.group(1)))

    def test_the_longest_interval_the_budget_subtracts_is_the_firmwares_bound(self):
        bound = re.search(r"kDutyPeriodCeilingMs = (\d+);", PAYLOAD_H.read_text(encoding="utf-8"))
        self.assertIsNotNone(bound, "kDutyPeriodCeilingMs moved out of %s" % PAYLOAD_H)
        self.assertEqual(power_budget.DUTY_MAX_PERIOD_S * 1000, int(bound.group(1)))


if __name__ == "__main__":
    unittest.main(verbosity=2)

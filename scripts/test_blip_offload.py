#!/usr/bin/env python3
"""The log endpoint conversation and the NDJSON a fetch writes it into.

    python3 scripts/test_blip_offload.py

No radio, no network, no sleeps: the endpoint below answers a list and a read the way
core/comms/log_link.cpp does, and fails a host that asks for a frame it did not send or
sends a command while a reply of the last one is still queued.
"""
import argparse
import asyncio
import contextlib
import gzip
import io
import json
import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import blip  # noqa: E402
import blip_fetch  # noqa: E402
import blip_frames as frames  # noqa: E402
import blip_ndjson as ndjson  # noqa: E402
import blip_records as records  # noqa: E402

RECORDS_PER_CHUNK = 19
SLOTS_PER_SECTOR = 170
DEVICE_CHUNKS_MAX = 8
PPS_TYPE = 4
INTERVAL_US_AT = records.PAYLOAD_OFFSET


def slot_naming_its_index(index):
    raw = bytearray(records.RECORD_BYTES)
    raw[0] = PPS_TYPE
    raw[4:8] = (1_700_000_000 + index).to_bytes(4, "little")
    raw[INTERVAL_US_AT:INTERVAL_US_AT + 4] = index.to_bytes(4, "little")
    return bytes(raw)


def flight_slot(index):
    raw = bytearray(records.RECORD_BYTES)
    raw[0:2] = index.to_bytes(2, "little")
    raw[22:24] = records.crc16_ccitt(raw[:22]).to_bytes(2, "little")
    return bytes(raw)


END_TYPE = 17


def end_slot(session_records, dropped=0):
    raw = bytearray(records.RECORD_BYTES)
    raw[0] = END_TYPE
    raw[records.PAYLOAD_OFFSET:records.PAYLOAD_OFFSET + 4] = session_records.to_bytes(4, "little")
    raw[records.PAYLOAD_OFFSET + 4:records.PAYLOAD_OFFSET + 8] = dropped.to_bytes(4, "little")
    return bytes(raw)


def slots_closed_with_end(count, dropped=0):
    """A clean stop: count - 1 pps records, then the end marker that closes the session."""
    return [slot_naming_its_index(index) for index in range(count - 1)] + [end_slot(count, dropped)]


def session_reply(count, closed=True, **extra):
    return dict({"command": "session", "index": 0, "of": 1, "session": 1_700_000_000,
                 "records": count, "closed": closed}, **extra)


def device_clamp(count):
    """clamped_chunk_count in log_link.cpp: absent or zero is one chunk, past eight is eight."""
    if count is None or count <= 0:
        return 1
    return min(count, DEVICE_CHUNKS_MAX)


class LogEndpoint:
    """A device that is only its log dialect: it plans a window, cuts chunks, marks the last one."""

    def __init__(self, count, log="diagnostics", closed=True, slot=slot_naming_its_index,
                 per_chunk=RECORDS_PER_CHUNK, slots=None, first=0, **session_fields):
        self.log = log
        if first:
            session_fields["first"] = first
        self.session = session_reply(count, closed=closed, log=log, **session_fields)
        self.first = first
        self.slots = slots if slots is not None else [slot(first + i) for i in range(count)]
        self.per_chunk = per_chunk
        self.pending = []
        self.counts_asked = []

    async def write(self, body):
        if self.pending:
            raise AssertionError("a read went out with %d replies of the last one unread"
                                 % len(self.pending))
        body = frames.decode_frame(frames.encode_frame(body))
        if body["command"] == "list":
            self.pending = [self.listing(body.get("index"))]
            return
        self.counts_asked.append(body.get("count"))
        self.pending = self.window_from(body["from"], device_clamp(body.get("count")))

    def listing(self, index):
        if index is None:
            return {"command": "log", "log": self.log, "acknowledge": True, "sessions": 1}
        return self.session

    async def frame(self, timeout):
        if not self.pending:
            raise AssertionError("the host waited for a frame the device never sent")
        return frames.decode_frame(frames.encode_frame(self.pending.pop(0)))

    def end(self):
        return self.first + len(self.slots)

    def recycle_one_sector(self):
        self.slots = self.slots[SLOTS_PER_SECTOR:]
        self.first += SLOTS_PER_SECTOR

    def window_from(self, start, chunks):
        start = max(start, self.first)
        left = max(self.end() - start, 0)
        to_the_end = (left + self.per_chunk - 1) // self.per_chunk
        planned = min(chunks, to_the_end)
        if planned == 0:
            return [self.chunk(start, 0)]
        return [self.chunk(start + index * self.per_chunk,
                           min(self.per_chunk, self.end() - start - index * self.per_chunk))
                for index in range(planned)]

    def chunk(self, start, count):
        at = start - self.first
        blob = b"".join(self.slots[at:at + count])
        return {"command": "chunk", "log": self.log, "session": self.session["session"],
                "from": start, "ends_session": start + count >= self.end(), "records": blob}


class RotatingEndpoint(LogEndpoint):
    """The ring recycles the session's oldest sector once the first window has gone out."""

    async def write(self, body):
        if body["command"] == "read" and self.counts_asked:
            if self.first == 0:
                self.recycle_one_sector()
        await super().write(body)


class RefusingEndpoint(LogEndpoint):
    async def write(self, body):
        self.pending = [{"command": "log", "acknowledge": False, "reason": "in_flight"}]


def fetch(endpoint, out=None, **overrides):
    settings = dict(log=endpoint.log, window=DEVICE_CHUNKS_MAX, timeout=1.0)
    settings.update(overrides)
    args = argparse.Namespace(**settings)
    with contextlib.redirect_stdout(io.StringIO()) as printed:
        asyncio.run(blip_fetch.fetch_session(endpoint, args, endpoint.session, 0, out))
    return printed.getvalue()


def fetched_lines(endpoint, **overrides):
    out = io.StringIO()
    fetch(endpoint, out, **overrides)
    return [json.loads(line) for line in out.getvalue().splitlines()]


def of_type(lines, name):
    return [line for line in lines if line.get("type") == name]


class WindowedRead(unittest.TestCase):
    def test_a_window_is_chunks_and_the_default_is_the_eight_the_device_allows(self):
        endpoint = LogEndpoint(200)
        fetch(endpoint)
        self.assertEqual(endpoint.counts_asked, [8, 8])

    def test_a_window_the_device_would_clamp_is_asked_for_already_clamped(self):
        endpoint = LogEndpoint(200)
        fetch(endpoint, window=60)
        self.assertEqual(endpoint.counts_asked, [8, 8])

    def test_no_reply_is_left_queued_once_a_session_has_been_fetched(self):
        endpoint = LogEndpoint(100)
        fetch(endpoint)
        self.assertEqual(endpoint.pending, [])

    def test_a_window_of_zero_asks_for_one_chunk_at_a_time(self):
        endpoint = LogEndpoint(100)
        fetch(endpoint, window=0)
        self.assertEqual(endpoint.counts_asked, [1] * 6)

    def test_a_read_that_runs_past_the_end_stops_where_the_session_ends_and_not_on_the_count(self):
        endpoint = LogEndpoint(20)
        fetch(endpoint)
        self.assertEqual(endpoint.counts_asked, [8])

    def test_the_host_clamps_a_count_the_way_log_link_clamps_it(self):
        self.assertEqual([blip_fetch.chunks_per_read(n) for n in (-3, 0, 1, 3, 8, 9, 4000)],
                         [1, 1, 1, 3, 8, 8, 8])

    def test_every_record_arrives_once_and_in_the_order_it_was_written(self):
        lines = of_type(fetched_lines(LogEndpoint(100)), "pps")
        self.assertEqual([line["index"] for line in lines], list(range(100)))
        self.assertEqual([line["interval_us"] for line in lines], list(range(100)))

    def test_a_session_of_exactly_one_window_ends_on_its_eighth_chunk(self):
        endpoint = LogEndpoint(8 * RECORDS_PER_CHUNK)
        lines = of_type(fetched_lines(endpoint), "pps")
        self.assertEqual(len(lines), 8 * RECORDS_PER_CHUNK)
        self.assertEqual(endpoint.counts_asked, [8])

    def test_a_refusal_in_place_of_a_chunk_stops_the_fetch_with_the_reason_given(self):
        with self.assertRaises(SystemExit) as caught:
            fetch(RefusingEndpoint(24))
        self.assertIn("in_flight", str(caught.exception))


class TornTail(unittest.TestCase):
    def test_the_last_record_of_an_unclosed_diagnostics_session_is_not_written(self):
        lines = of_type(fetched_lines(LogEndpoint(5, closed=False)), "pps")
        self.assertEqual([line["index"] for line in lines], [0, 1, 2, 3])

    def test_the_ndjson_says_which_index_was_dropped_and_why(self):
        note, = of_type(fetched_lines(LogEndpoint(5, closed=False)), "torn")
        self.assertEqual(note["index"], 4)
        self.assertEqual(note["session"], 1_700_000_000)
        self.assertIn("torn write", note["reason"])

    def test_a_closed_session_keeps_its_last_record(self):
        lines = fetched_lines(LogEndpoint(5))
        self.assertEqual([line["index"] for line in of_type(lines, "pps")], [0, 1, 2, 3, 4])
        self.assertEqual(of_type(lines, "torn"), [])

    def test_a_flights_session_keeps_its_tail_because_every_record_carries_a_crc(self):
        lines = fetched_lines(LogEndpoint(5, log="flights", closed=False, slot=flight_slot))
        self.assertEqual(len(of_type(lines, "fix")), 5)
        self.assertEqual(of_type(lines, "torn"), [])

    def test_a_fetch_that_stopped_short_of_the_end_keeps_the_last_record_it_got(self):
        written = []
        sink = ndjson.SessionSink("diagnostics", session_reply(5, closed=False), written.append)
        sink.write({"index": 0, "type": "pps"})
        sink.finish(complete=False)
        self.assertEqual([line["type"] for line in written], ["session", "pps"])
        self.assertIsNone(sink.torn)

    def test_the_dropped_tail_is_counted_as_neither_kept_nor_unreadable(self):
        printed = fetch(LogEndpoint(5, closed=False))
        self.assertIn("4 records kept, 0 unreadable", printed)
        self.assertIn("index 4 dropped", printed)

    def test_the_summary_names_the_dropped_tail(self):
        summary = ndjson.summarise(fetched_lines(LogEndpoint(5, closed=False)))
        self.assertTrue(any("index 4 dropped" in line for line in summary), summary)

    def test_the_summary_counts_only_the_records_and_not_the_notes(self):
        summary = ndjson.summarise(fetched_lines(LogEndpoint(5, closed=False)))
        self.assertIn("4 records", summary)

    def test_a_closed_session_ends_with_the_end_marker_and_keeps_it(self):
        endpoint = LogEndpoint(5, slots=slots_closed_with_end(5, dropped=2))
        lines = fetched_lines(endpoint)
        self.assertEqual([line["type"] for line in of_type(lines, "pps")], ["pps"] * 4)
        end, = of_type(lines, "end")
        self.assertEqual(end["index"], 4)
        self.assertEqual(end["records"], 5)
        self.assertEqual(end["dropped"], 2)
        self.assertEqual(of_type(lines, "torn"), [])

    def test_the_summary_names_the_devices_own_account_from_the_end_marker(self):
        endpoint = LogEndpoint(5, slots=slots_closed_with_end(5, dropped=2))
        summary = ndjson.summarise(fetched_lines(endpoint))
        self.assertTrue(any("5 records written, 2 dropped" in line for line in summary), summary)

    def test_a_dropped_tail_is_not_where_the_next_fetch_resumes(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            out = io.StringIO()
            fetch(LogEndpoint(5, closed=False), out)
            path.write_text(out.getvalue(), encoding="utf-8")
            self.assertEqual(ndjson.last_kept(str(path))["index"], 3)


LINK_TYPE = 12


def link_slot(connection):
    raw = bytearray(records.RECORD_BYTES)
    raw[0] = LINK_TYPE
    raw[records.PAYLOAD_OFFSET:records.PAYLOAD_OFFSET + 2] = connection.to_bytes(2, "little")
    return bytes(raw)


def fetch_into(endpoint, path):
    args = argparse.Namespace(log=endpoint.log, session=None, all=True, list=False, out=str(path),
                              restart=False, window=DEVICE_CHUNKS_MAX, timeout=1.0)
    with contextlib.redirect_stdout(io.StringIO()) as printed:
        asyncio.run(blip_fetch.fetch_log(endpoint, args))
    return printed.getvalue()


def kept_indices(path):
    return [line["index"] for line in ndjson.read_ndjson(str(path)) if not ndjson.is_note(line)]


class ResumedFetch(unittest.TestCase):
    # the resume started after the torn note, so every fetch of the trial in #366 lost the record it dropped
    def test_two_fetches_of_an_open_session_keep_every_record_once(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(5, closed=False), path)
            fetch_into(LogEndpoint(9, closed=False), path)
            self.assertEqual(kept_indices(path), list(range(8)))

    def test_the_summary_of_a_resumed_file_does_not_call_a_record_it_fetched_again_dropped(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(5, closed=False), path)
            fetch_into(LogEndpoint(9, closed=False), path)
            summary = ndjson.summarise(list(ndjson.read_ndjson(str(path))))
        self.assertFalse(any("index 4 dropped" in line for line in summary), summary)
        self.assertTrue(any("index 8 dropped" in line for line in summary), summary)

    # The bench captures under docs/bench/data/ are kept gzipped.
    def test_a_gzipped_capture_reads_as_the_capture_it_holds(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(5), path)
            zipped = pathlib.Path(directory) / "capture.ndjson.gz"
            zipped.write_bytes(gzip.compress(path.read_bytes()))
            self.assertEqual(list(ndjson.read_ndjson(str(zipped))), list(ndjson.read_ndjson(str(path))))

    def test_a_resume_once_the_session_closed_keeps_the_record_it_dropped_as_torn(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(5, closed=False), path)
            fetch_into(LogEndpoint(5), path)
            self.assertEqual(kept_indices(path), list(range(5)))

    # the ring wrapped between two fetches and the device numbered what was left from 0, so the resume of #367 skipped 359 s
    def test_a_resume_into_a_session_renumbered_since_is_refused_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(400, closed=False), path)
            before = path.read_text(encoding="utf-8")
            renumbered = LogEndpoint(400, closed=False, slots=[
                slot_naming_its_index(index) for index in range(170, 570)])
            with self.assertRaises(SystemExit) as caught:
                fetch_into(renumbered, path)
            self.assertIn("index 398", str(caught.exception))
            self.assertEqual(path.read_text(encoding="utf-8"), before)

    # the second fetch of #367 found its resume point past the renumbered end and printed nothing to fetch
    def test_a_resume_past_the_end_of_a_renumbered_session_is_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(400, closed=False), path)
            renumbered = LogEndpoint(300, closed=False, slots=[
                slot_naming_its_index(index) for index in range(170, 470)])
            with self.assertRaises(SystemExit) as caught:
                fetch_into(renumbered, path)
            self.assertIn("renumbered", str(caught.exception))

    def test_a_resume_into_a_session_the_ring_rotated_since_keeps_every_record_once(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(400, closed=False), path)
            fetch_into(LogEndpoint(430, closed=False, first=SLOTS_PER_SECTOR), path)
            self.assertEqual(kept_indices(path), list(range(599)))

    def test_a_resume_whose_last_record_the_ring_recycled_since_is_refused(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(160, closed=False), path)
            with self.assertRaises(SystemExit):
                fetch_into(LogEndpoint(300, closed=False, first=SLOTS_PER_SECTOR), path)

    def test_an_open_session_that_wrote_nothing_since_is_not_fetched_again(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(5, closed=False), path)
            before = path.read_text(encoding="utf-8")
            printed = fetch_into(LogEndpoint(5, closed=False), path)
            self.assertIn("nothing to fetch", printed)
            self.assertEqual(path.read_text(encoding="utf-8"), before)


class RecordingSession(unittest.TestCase):
    # the trial of #293 read a capture still recording as a power cut and dropped its last record as torn
    def test_a_session_the_unit_is_still_recording_keeps_its_last_record(self):
        lines = fetched_lines(LogEndpoint(5, closed=False, recording=True))
        self.assertEqual([line["index"] for line in of_type(lines, "pps")], [0, 1, 2, 3, 4])
        self.assertEqual(of_type(lines, "torn"), [])

    def test_the_listing_says_recording_rather_than_power_cut(self):
        text = ndjson.session_text(session_reply(24, closed=False, recording=True))
        self.assertEqual(text, "session 1700000000  24 records  recording")

    def test_the_header_line_and_the_summary_say_the_session_was_still_recording(self):
        lines = fetched_lines(LogEndpoint(5, closed=False, recording=True))
        self.assertTrue(of_type(lines, "session")[0]["recording"])
        summary = ndjson.summarise(lines)
        self.assertIn("session 1700000000: still recording when fetched", summary)
        self.assertFalse(any("stopped without ending it" in line for line in summary), summary)

    def test_two_fetches_of_a_recording_session_keep_every_record_once(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(5, closed=False, recording=True), path)
            fetch_into(LogEndpoint(9, closed=False, recording=True), path)
            self.assertEqual(kept_indices(path), list(range(9)))


class RotatedSession(unittest.TestCase):
    def test_a_truncated_session_is_fetched_from_the_first_record_it_holds(self):
        endpoint = LogEndpoint(300, first=SLOTS_PER_SECTOR, truncated=True)
        lines = of_type(fetched_lines(endpoint), "pps")
        self.assertEqual([line["index"] for line in lines], list(range(170, 470)))
        self.assertEqual([line["interval_us"] for line in lines], list(range(170, 470)))

    def test_a_full_fetch_starts_a_truncated_session_at_its_first_record(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            fetch_into(LogEndpoint(300, first=SLOTS_PER_SECTOR, truncated=True), path)
            self.assertEqual(kept_indices(path), list(range(170, 470)))

    # the ring can recycle the oldest records between two reads of one fetch, and they are gone
    def test_records_the_ring_recycled_before_they_were_read_are_skipped_and_named(self):
        out = io.StringIO()
        printed = fetch(RotatingEndpoint(400), out)
        indices = [json.loads(line)["index"] for line in out.getvalue().splitlines()
                   if json.loads(line)["type"] == "pps"]
        self.assertEqual(indices, list(range(152)) + list(range(170, 400)))
        self.assertIn("indices 152..169 recycled before they were read", printed)

    def test_the_listing_says_where_a_truncated_session_starts(self):
        text = ndjson.session_text(session_reply(300, truncated=True, first=SLOTS_PER_SECTOR))
        self.assertEqual(text, "session 1700000000  300 records from index 170  closed, truncated")


class LinkRecord(unittest.TestCase):
    # the link record's connection id was once named session, and every capture with a connection in it crashed the fetch
    def test_a_capture_holding_a_link_record_keeps_the_store_session_and_the_connection(self):
        endpoint = LogEndpoint(2, slots=[link_slot(3), end_slot(2)])
        link, = of_type(fetched_lines(endpoint), "link")
        self.assertEqual(link["session"], 1_700_000_000)
        self.assertEqual(link["link_session"], 3)


class TruncatedSession(unittest.TestCase):
    def header_of(self, **fields):
        lines = fetched_lines(LogEndpoint(24, **fields))
        return of_type(lines, "session")[0]

    def test_the_header_line_carries_the_truncated_flag_the_device_gave(self):
        header = self.header_of(truncated=True)
        self.assertTrue(header["truncated"])
        self.assertEqual(header["records"], 24)
        self.assertEqual(header["log"], "diagnostics")

    def test_a_session_reply_that_does_not_mention_truncation_is_not_truncated(self):
        self.assertFalse(self.header_of()["truncated"])

    def test_the_summary_says_a_truncated_session_lost_the_boot_and_config_it_opened_on(self):
        summary = ndjson.summarise([ndjson.session_note(
            "diagnostics", session_reply(24, truncated=True))])
        self.assertTrue(any("truncated" in line and "boot and config it opened on" in line for line in summary),
                        summary)

    def test_the_listing_marks_a_truncated_session_that_was_also_cut_short(self):
        text = ndjson.session_text(session_reply(24, closed=False, truncated=True))
        self.assertEqual(text, "session 1700000000  24 records  power cut, truncated")

    def test_a_type_filter_does_not_hide_the_caveats_the_corpus_came_with(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.ndjson"
            out = io.StringIO()
            fetch(LogEndpoint(5, closed=False, truncated=True), out)
            path.write_text(out.getvalue(), encoding="utf-8")
            args = argparse.Namespace(path=str(path), summary=True, type="gnss")
            with contextlib.redirect_stdout(io.StringIO()) as printed:
                blip.run_decode(args)
        self.assertIn("truncated", printed.getvalue())
        self.assertIn("index 4 dropped", printed.getvalue())


if __name__ == "__main__":
    unittest.main(verbosity=2)

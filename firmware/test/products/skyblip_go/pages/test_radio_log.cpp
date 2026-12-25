#include <cstring>

#include "core/model/aircraft.h"
#include "core/model/band.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/radio_log.h"
#include "test/support/glass_text.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

constexpr int kFirstRowY = 27;
constexpr int kLineHeight = 10;

int ink_in_row(const Glass& canvas, int index) {
    const int y0 = kFirstRowY + index * kLineHeight;
    int count = 0;
    for (int y = y0; y < y0 + 8; y++)
        for (int x = 0; x < Glass::kWidth; x++)
            if (canvas.get_pixel(x, y)) count++;
    return count;
}

radio::Entry entry_of(radio::Verdict verdict) {
    radio::Entry entry{};
    entry.verdict = verdict;
    entry.band = model::Band::M;
    entry.at_s = 45296;
    entry.into_ms = 462;
    entry.phase_valid = true;
    entry.utc_dated = true;
    return entry;
}

radio::Entry received(uint32_t address, int8_t rssi_dbm) {
    radio::Entry entry = entry_of(radio::Verdict::Received);
    entry.source = model::Source::AdslDirect;
    entry.address = address;
    entry.address_valid = true;
    entry.rssi_dbm = rssi_dbm;
    entry.rssi_valid = true;
    return entry;
}

RadioLogSnapshot with(const radio::Log& log) {
    RadioLogSnapshot snapshot;
    snapshot.gnss.fix_valid = true;
    snapshot.gnss.satellites = 9;
    snapshot.gnss.pps = PpsState::Lock;
    snapshot.rx_noise = 42;
    snapshot.noise_dbm = -109;
    snapshot.row_count = log.count();
    snapshot.log = &log;
    return snapshot;
}

}

TEST_CASE("radio log page: a received frame shows when, from whom, and how loud" *
          doctest::test_suite("main")) {
    radio::Log log;
    log.record(received(0x3FA21C, -87));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4, kFirstRowY, "34:56.462"));
    CHECK(reads_at(canvas, 4 + 10 * 6, kFirstRowY, "RX"));
    CHECK(reads_at(canvas, 4 + 13 * 6, kFirstRowY, "M0"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "ADS-L"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "3FA21C"));
    CHECK(reads_at(canvas, 4 + 29 * 6, kFirstRowY, "-87"));
}

TEST_CASE("radio log page: the phase a burst landed at is printed to the millisecond") {
    radio::Log log;
    radio::Entry entry = received(0x3FA21C, -87);
    entry.into_ms = 7;
    log.record(entry);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4, kFirstRowY, "34:56.007"));
}

TEST_CASE("radio log page: a burst with no phase measured shows the second alone") {
    radio::Log log;
    radio::Entry entry = received(0x3FA21C, -87);
    entry.phase_valid = false;
    log.record(entry);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4, kFirstRowY, "34:56"));
    CHECK_FALSE(reads_at(canvas, 4, kFirstRowY, "34:56."));
}

TEST_CASE("radio log page: the M band's two channels read apart, and the O band has none") {
    radio::Log log;
    radio::Entry second = received(0x3FA21C, -87);
    second.channel = 1;
    log.record(second);
    radio::Entry uplink = received(0x3FA21C, -87);
    uplink.band = model::Band::O;
    log.record(uplink);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 13 * 6, kFirstRowY, "O"));
    CHECK_FALSE(reads_at(canvas, 4 + 13 * 6, kFirstRowY, "O0"));
    CHECK(reads_at(canvas, 4 + 13 * 6, kFirstRowY + kLineHeight, "M1"));
}

TEST_CASE("radio log page: a transmission that worked prints no verdict at all") {
    radio::Log log;
    radio::Entry entry = entry_of(radio::Verdict::Transmitted);
    entry.tx_keyed_us = 1523;
    entry.tx_span_us = 6344;
    entry.tx_span_valid = true;
    log.record(entry);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 10 * 6, kFirstRowY, "TX"));
    CHECK_FALSE(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "SENT"));
    CHECK_FALSE(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "1523"));
    CHECK_FALSE(reads_at(canvas, 4 + 25 * 6, kFirstRowY, "6344"));
}

TEST_CASE("radio log page: a sent burst names the schedule it went out on") {
    radio::Log log;
    log.record(entry_of(radio::Verdict::Transmitted));
    radio::Entry flying = entry_of(radio::Verdict::Transmitted);
    flying.airborne = true;
    log.record(flying);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "AIR"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY + kLineHeight, "GROUND"));
}

TEST_CASE("radio log page: own-ship's callsign burst says so where its schedule is printed") {
    radio::Log log;
    radio::Entry named = entry_of(radio::Verdict::Transmitted);
    named.airborne = true;
    named.callsign = true;
    log.record(named);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 10 * 6, kFirstRowY, "TX"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "CALLSIGN"));
    CHECK_FALSE(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "AIR"));
    CHECK_FALSE(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "CALLSIGN"));
}

TEST_CASE("radio log page: own-ship's Status burst says so where its schedule is printed") {
    radio::Log log;
    radio::Entry status = entry_of(radio::Verdict::Transmitted);
    status.status = true;
    log.record(status);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 10 * 6, kFirstRowY, "TX"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "STATUS"));
    CHECK_FALSE(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "GROUND"));
}

TEST_CASE("radio log page: a received registration says it named its sender, and who") {
    radio::Log log;
    radio::Entry named = received(0x3FA21C, -87);
    named.verdict = radio::Verdict::Named;
    log.record(named);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "NAMED"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "3FA21C"));
}

TEST_CASE("radio log page: a burst that never framed says so instead of naming an aircraft") {
    radio::Log log;
    radio::Entry bad = entry_of(radio::Verdict::BadCrc);
    bad.rssi_dbm = -101;
    bad.rssi_valid = true;
    bad.address = 0x3FA21C;
    log.record(bad);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "CRC"));
    CHECK_FALSE(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "3FA21C"));
}

TEST_CASE("radio log page: the hour's refusal reads apart from a burst that never left") {
    radio::Log log;
    log.record(entry_of(radio::Verdict::Held));
    log.record(entry_of(radio::Verdict::Unarmed));
    log.record(entry_of(radio::Verdict::Lost));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "LOST"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + kLineHeight, "LOST"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + 2 * kLineHeight, "HELD"));
}

TEST_CASE("radio log page: an integrity failure and an undecodable frame read apart") {
    radio::Log log;
    log.record(entry_of(radio::Verdict::Undecoded));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "DEC"));
}

TEST_CASE("radio log page: the three things that are not a decode read apart") {
    radio::Log log;
    log.record(entry_of(radio::Verdict::Undecoded));
    log.record(entry_of(radio::Verdict::Unsupported));
    log.record(entry_of(radio::Verdict::Unattempted));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "WAIT"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + kLineHeight, "TYPE"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + 2 * kLineHeight, "DEC"));
}

TEST_CASE("radio log page: a burst that framed as neither system reads apart from a refusal") {
    radio::Log log;
    log.record(entry_of(radio::Verdict::Undecoded));
    log.record(entry_of(radio::Verdict::Unframed));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "SYNC"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + kLineHeight, "DEC"));
}

TEST_CASE("radio log page: a frame keyed on another second prints the offset it wanted") {
    radio::Log log;
    radio::Entry ahead = entry_of(radio::Verdict::Miskeyed);
    ahead.key_offset_s = 18;
    log.record(ahead);
    radio::Entry behind = entry_of(radio::Verdict::Miskeyed);
    behind.key_offset_s = -2;
    log.record(behind);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "KEY-2"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + kLineHeight, "KEY+18"));
}

TEST_CASE("radio log page: a reception that worked names the system it framed as") {
    radio::Log log;
    radio::Entry flarm = received(0x4C11A0, -93);
    flarm.source = model::Source::Alptas;
    radio::Entry relayed = received(0, -101);
    relayed.source = model::Source::AdslUplink;
    relayed.address_valid = false;
    log.record(flarm);
    log.record(relayed);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "UPLINK"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY + kLineHeight, "FLARM"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY + kLineHeight, "4C11A0"));
}

TEST_CASE("radio log page: a refused frame whose CRC held still names who sent it") {
    radio::Log log;
    radio::Entry refused = entry_of(radio::Verdict::Miskeyed);
    refused.key_offset_s = 18;
    refused.source = model::Source::Alptas;
    refused.address = 0xED4838;
    refused.address_valid = true;
    log.record(refused);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "KEY+18"));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "ED4838"));
}

TEST_CASE("radio log page: a failed burst spends no column on the length every burst has") {
    radio::Log log;
    radio::Entry bad = entry_of(radio::Verdict::BadCrc);
    bad.bytes = 58;
    log.record(bad);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK_FALSE(reads_at(canvas, 4 + 20 * 6, kFirstRowY, "58B"));
}

TEST_CASE("radio log page: own-ship's outcomes read apart, and all read as TX") {
    struct Case {
        radio::Verdict verdict;
        const char* reads;
    };
    const Case cases[] = {{radio::Verdict::Lost, "LOST"},    {radio::Verdict::Held, "HELD"},
                          {radio::Verdict::Unarmed, "LOST"}, {radio::Verdict::Deferred, "DEFER"},
                          {radio::Verdict::Forced, "FORCE"}, {radio::Verdict::Busy, "BUSY"}};
    for (const Case& example : cases) {
        radio::Log log;
        log.record(entry_of(example.verdict));
        Glass canvas;
        draw_radio_log(canvas, with(log));
        CHECK(reads_at(canvas, 4 + 10 * 6, kFirstRowY, "TX"));
        CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, example.reads));
    }
}

TEST_CASE("radio log page: a burst with no level reported shows none") {
    radio::Log log;
    log.record(entry_of(radio::Verdict::BadCrc));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK_FALSE(reads_at(canvas, 4 + 29 * 6, kFirstRowY, "+0"));
    CHECK(reads_at(canvas, 4 + 16 * 6, kFirstRowY, "CRC"));
}

TEST_CASE("radio log page: the newest burst is the top row and the rest fall away") {
    radio::Log log;
    for (int i = 0; i < radio::Log::kMaxEntries + 3; i++)
        log.record(received(static_cast<uint32_t>(0xA00000 + i), -80));

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4 + 22 * 6, kFirstRowY, "A00012"));
    CHECK(ink_in_row(canvas, kRadioLogRows - 1) > 0);
    CHECK(ink_in_row(canvas, kRadioLogRows) == 0);
}

TEST_CASE("radio log page: without UTC the stamp counts from boot") {
    radio::Log log;
    radio::Entry entry = received(0x3FA21C, -87);
    entry.utc_dated = false;
    entry.at_s = 412;
    log.record(entry);

    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4, kFirstRowY, "T+412"));
}

TEST_CASE("radio log page: the second line is the fix, the edge and the band") {
    radio::Log log;
    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4, 13, "3D 9SV"));
    CHECK(reads_at(canvas, 4 + 10 * 6, 13, "PPS LOCK"));
    CHECK(reads_at(canvas, 196 - 9 * 6, 13, "BAND -109"));
}

TEST_CASE("radio log page: an edge that stopped arriving reads as holdover, with its age") {
    radio::Log log;
    RadioLogSnapshot snapshot = with(log);
    snapshot.gnss.pps = PpsState::Holdover;
    snapshot.gnss.pps_age_s = 12;

    Glass canvas;
    draw_radio_log(canvas, snapshot);
    CHECK(reads_at(canvas, 4 + 10 * 6, 13, "PPS HOLD 12"));
}

TEST_CASE("radio log page: no edge at all is stated rather than left blank") {
    radio::Log log;
    RadioLogSnapshot snapshot = with(log);
    snapshot.gnss.pps = PpsState::None;

    Glass canvas;
    draw_radio_log(canvas, snapshot);
    CHECK(reads_at(canvas, 4 + 10 * 6, 13, "PPS NONE"));
}

TEST_CASE("radio log page: without a fix the GNSS stage is stated rather than left blank") {
    radio::Log log;
    RadioLogSnapshot snapshot = with(log);
    snapshot.gnss.fix_valid = false;
    snapshot.gnss.satellites = 0;

    Glass solving;
    draw_radio_log(solving, snapshot);
    CHECK(reads_at(solving, 4, 13, "NO FIX"));

    snapshot.gnss.stage = gnss::Stage::Blind;
    Glass blind;
    draw_radio_log(blind, snapshot);
    CHECK(reads_at(blind, 4, 13, "NO SIGNAL"));
    CHECK(reads_at(blind, 4 + 10 * 6, 13, "PPS LOCK"));

    snapshot.gnss.stage = gnss::Stage::Silent;
    Glass silent;
    draw_radio_log(silent, snapshot);
    CHECK(reads_at(silent, 4, 13, "GPS OFF"));
}

TEST_CASE("radio log page: the bursts the band's own noise framed are counted, not listed") {
    radio::Log log;
    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 196 - 18 * 6, 2, "RX 0 TX 0 NOISE 42"));
}

TEST_CASE("radio log page: the largest counters print whole") {
    radio::Log log;
    RadioLogSnapshot snapshot = with(log);
    snapshot.rx_ok = UINT32_MAX;
    snapshot.tx_ok = UINT32_MAX;
    snapshot.rx_noise = UINT32_MAX;
    Glass canvas;
    draw_radio_log(canvas, snapshot);
    CHECK(reads_at(canvas, 196 - 16 * 6, 2, "NOISE 4294967295"));
}

TEST_CASE("radio log page: a silent band says so rather than showing an empty grid") {
    radio::Log log;
    Glass canvas;
    draw_radio_log(canvas, with(log));
    CHECK(reads_at(canvas, 4, kFirstRowY + kLineHeight, "NO RADIO DATA"));
}

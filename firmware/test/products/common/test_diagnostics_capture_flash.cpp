#include <cstring>
#include <string>
#include <vector>

#include "core/diagnostics/payload.h"
#include "core/events/link.h"
#include "core/store/sector.h"
#include "doctest/doctest.h"
#include "products/common/services/capture.h"
#include "products/common/services/flight_log.h"
#include "test/support/capture_rig.h"
#include "test/support/config_frame.h"
#include "test/support/diagnostics_read.h"
#include "test/support/glass_text.h"
#include "test/support/product_rig.h"
#include "test/support/small_pool_rig.h"

using namespace skyblip;
using skyblip::reads_in;

TEST_CASE("capture: a flights session claims a diagnostics sector, and the capture keeps going") {
    Rig rig;
    const uint32_t count = platform::host::FlashRegion::kSectorCount;
    const uint32_t floor_sectors =
        store::flights_floor_sectors(flight::log_seconds_per_sector(flight::kLogSlotsPerSector));
    for (uint32_t sector = 0; sector < count; sector++)
        label_sector(
            rig.platform.log_flash(), sector,
            sector < count - 40 ? store::SectorOwner::Flights : store::SectorOwner::Diagnostics,
            sector + 1, sector < count - 40 ? 4000 : 9000);
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    taxi(rig, 5);
    arm_over_the_link(rig);
    taxi(rig, 5);
    const uint32_t captured = rig.product.capture().records_written();
    REQUIRE(captured > 0);

    fly(rig, 30);
    CHECK(rig.product.flight_log().recording());
    CHECK(rig.product.flight_log().records_written() > 0);
    CHECK(rig.product.flight_log().records_dropped() == 0);
    CHECK(rig.product.flight_log().sectors_owned() >= floor_sectors);
    CHECK(rig.product.capture().capturing());
    CHECK(rig.product.capture().records_written() > captured);
    CHECK(rig.product.capture().stopped() == bus::CaptureStop::None);
}

TEST_CASE("capture: the capture takes flights sectors down to the floor and no further" *
          doctest::test_suite("main")) {
    Rig rig;
    const uint32_t count = platform::host::FlashRegion::kSectorCount;
    const uint32_t floor_sectors =
        store::flights_floor_sectors(flight::log_seconds_per_sector(flight::kLogSlotsPerSector));
    for (uint32_t sector = 0; sector < count; sector++)
        label_sector(rig.platform.log_flash(), sector, store::SectorOwner::Flights, sector + 1,
                     4000 + sector / 4);
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    taxi(rig, 2);
    arm_over_the_link(rig);
    CHECK(rig.state().capture.evicted_flights > 0);

    feed(rig, flight::kLogSlotsPerSector * 6);
    CHECK(rig.product.capture().capturing());
    CHECK(rig.product.capture().sectors_owned() >= 5);

    const uint32_t flights_left = count - rig.product.capture().sectors_owned();
    CHECK(flights_left >= floor_sectors);
}

TEST_CASE("capture: the floor refuses a sector, the refusal reaches the flash, the capture stops") {
    SmallPoolRig rig;
    const uint32_t floor_sectors =
        store::flights_floor_sectors(flight::log_seconds_per_sector(flight::kLogSlotsPerSector));
    REQUIRE(floor_sectors == SmallPoolRig::kSectors - 1);
    for (uint32_t sector = 0; sector < floor_sectors; sector++)
        rig.label(sector, store::SectorOwner::Flights, sector + 1, 4000);
    rig.setup();

    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    REQUIRE(rig.capture.capturing());
    REQUIRE(rig.capture.sectors_owned() == 1);

    rig.feed_until_stopped(flight::kLogSlotsPerSector * 3);
    CHECK_FALSE(rig.capture.capturing());
    CHECK_FALSE(rig.recorder.armed());
    CHECK(rig.capture.stopped() == bus::CaptureStop::NoSectors);
    CHECK(rig.pool.allocator().owned(store::SectorOwner::Flights) == floor_sectors);
    CHECK(rig.capture.sectors_owned() == 1);

    uint8_t raw[diagnostics::kRecordBytes];
    const uint32_t last = rig.capture.records_written() - 1;
    REQUIRE(rig.pool.read_slot(floor_sectors, last, raw));
    diagnostics::Record ended{};
    REQUIRE(diagnostics::decode_record(raw, ended) == Status::Ok);
    CHECK(ended.type == diagnostics::Type::End);

    REQUIRE(rig.pool.read_slot(floor_sectors, last - 1, raw));
    diagnostics::Record record{};
    REQUIRE(diagnostics::decode_record(raw, record) == Status::Ok);
    CHECK(record.type == diagnostics::Type::Gap);
    diagnostics::Gap gap{};
    REQUIRE(diagnostics::read(record, gap));
    CHECK(gap.dropped > 0);
}

TEST_CASE("capture: a rolling capture writes the hole it made and names the build again") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 1};
    rig.fill_flights_to_the_floor();
    rig.setup();

    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    REQUIRE(rig.capture.capturing());
    const uint32_t session = rig.capture.session_id();

    feed_gently(rig, flight::kLogSlotsPerSector * 3 + flight::kLogSlotsPerSector / 2);
    CHECK(rig.capture.capturing());
    CHECK(rig.capture.stopped() == bus::CaptureStop::None);
    CHECK(rig.pool.allocator().owned(store::SectorOwner::Flights) ==
          store::flights_floor_sectors(flight::log_seconds_per_sector(flight::kLogSlotsPerSector)));

    const CaptureWalk walk = walk_sectors(rig, session);
    CHECK(walk.gaps >= 1);
    CHECK(walk.biggest_gap == flight::kLogSlotsPerSector);
    CHECK(walk.boots_after_gap >= 1);
    CHECK(walk.configs_after_gap >= 1);
}

TEST_CASE("capture: each rotation's gap totals every record recycled since arming") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 3};
    rig.fill_flights_to_the_floor();
    rig.setup();
    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    const uint32_t session = rig.capture.session_id();

    feed_gently(rig, flight::kLogSlotsPerSector * 8);
    const CaptureWalk walk = walk_sectors(rig, session);
    REQUIRE(walk.gaps >= 2);
    CHECK(walk.totals_grow);
    CHECK(walk.last_total >= walk.biggest_gap * static_cast<uint32_t>(walk.gaps));
}

TEST_CASE("capture: a rotation's Gap has Boot and Config right behind it, past a queued backlog") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 3};
    rig.fill_flights_to_the_floor();
    rig.setup();
    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    const uint32_t session = rig.capture.session_id();

    uint32_t pushed = 0;
    while (pushed < flight::kLogSlotsPerSector * 8 && rig.capture.capturing()) {
        for (int i = 0; i < 14; i++)
            if (rig.recorder.record(bench_record(kBaseUtcS + pushed))) pushed++;
        rig.capture.tick(rig.now_ms);
        rig.now_ms += 50;
    }

    std::vector<diagnostics::Type> types;
    uint32_t sector = 0;
    for (uint32_t index = 0; rig.pool.allocator().session_sector(store::SectorOwner::Diagnostics,
                                                                 session, index, sector);
         index++) {
        for (uint32_t slot = 0; slot < rig.pool.slots_per_sector(); slot++) {
            uint8_t raw[diagnostics::kRecordBytes];
            diagnostics::Record record{};
            if (!rig.pool.read_slot(sector, slot, raw) ||
                diagnostics::decode_record(raw, record) != Status::Ok)
                break;
            types.push_back(record.type);
        }
    }
    int rotations = 0;
    int marked = 0;
    for (size_t i = 0; i + 2 < types.size(); i++) {
        if (types[i] != diagnostics::Type::Gap) continue;
        rotations++;
        if (types[i + 1] == diagnostics::Type::Boot && types[i + 2] == diagnostics::Type::Config)
            marked++;
    }
    REQUIRE(rotations >= 2);
    CHECK(marked == rotations);
}

TEST_CASE("capture: a second capture counts its own records and not the first one's") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 1};
    rig.fill_flights_to_the_floor();
    rig.setup();

    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    feed_gently(rig, 200);
    rig.recorder.disarm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    const uint32_t first = rig.capture.records_written();
    REQUIRE(first > 100);
    REQUIRE_FALSE(rig.capture.capturing());

    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    REQUIRE(rig.capture.capturing());
    feed_gently(rig, 20);
    CHECK(rig.capture.records_written() > 0);
    CHECK(rig.capture.records_written() < first);
}

namespace {

constexpr uint32_t kArmedAtUptimeMs = 10'000;

void arm_before_a_fix(SmallPoolRig& rig) {
    rig.state.own.utc_valid = false;
    rig.setup();
    rig.now_ms = kArmedAtUptimeMs;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    REQUIRE(rig.capture.capturing());
}

void stop(SmallPoolRig& rig) {
    rig.recorder.disarm();
    rig.capture.tick(rig.now_ms);
    rig.now_ms += 50;
    REQUIRE_FALSE(rig.capture.capturing());
}

}

TEST_CASE("capture: a capture named as a session the ring recycled since boot has lost nothing") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 3};
    rig.fill_flights_to_the_floor();
    const uint32_t floor_sectors = SmallPoolRig::kSectors - 1;
    const uint32_t recycled = 20;
    rig.label(floor_sectors, store::SectorOwner::Diagnostics, floor_sectors + 1, recycled);
    rig.label(floor_sectors + 1, store::SectorOwner::Diagnostics, floor_sectors + 2, recycled);
    arm_before_a_fix(rig);
    feed_gently(rig, flight::kLogSlotsPerSector * 2);
    stop(rig);
    REQUIRE(rig.pool.allocator().recycled_sectors(store::SectorOwner::Diagnostics, recycled) == 2);
    rig.flights.begin_erase();
    while (rig.flights.erasing()) rig.flights.step_erase(rig.now_ms += 50);

    rig.now_ms = recycled * 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.session_id() == recycled);
    feed_gently(rig, 20);
    CHECK(rig.pool.allocator().recycled_sectors(store::SectorOwner::Diagnostics, recycled) == 0);
}

TEST_CASE("capture: one pass writes at most the drain ceiling, however deep the queue is") {
    SmallPoolRig rig;
    rig.setup();
    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.capturing());

    for (int i = 0; i < diagnostics::Recorder::kMaxRecords; i++)
        REQUIRE(rig.recorder.record(bench_record(kBaseUtcS)));
    const int queued = rig.recorder.queued();
    rig.capture.tick(rig.now_ms += 50);
    CHECK(rig.recorder.queued() ==
          queued - static_cast<int>(common::CaptureService::kDrainCeilingRecords));
}

namespace {

constexpr uint32_t kRecordsPerPage =
    platform::host::FlashRegion::kPageBytes / static_cast<uint32_t>(diagnostics::kRecordBytes);

uint32_t frontier_slot(SmallPoolRig& rig) {
    return rig.pool.slots_per_sector() - rig.capture_store.slots_left();
}

uint32_t frontier_sector(SmallPoolRig& rig) {
    uint32_t sector = 0;
    uint32_t sequence = 0;
    REQUIRE(rig.pool.allocator().frontier(store::SectorOwner::Diagnostics, sector, sequence));
    return sector;
}

SmallPoolRig& armed(SmallPoolRig& rig) {
    rig.setup();
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.capturing());
    return rig;
}

void drain_to_slot(SmallPoolRig& rig, uint32_t slot) {
    while (frontier_slot(rig) < slot) {
        REQUIRE(rig.recorder.record(bench_record(kBaseUtcS)));
        rig.capture.tick(rig.now_ms += 50);
    }
    REQUIRE(frontier_slot(rig) == slot);
}

diagnostics::Record numbered(uint32_t i) { return bench_record(kBaseUtcS + 1000 + i); }

void queue_numbered(SmallPoolRig& rig, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) REQUIRE(rig.recorder.record(numbered(i)));
}

void check_numbered(SmallPoolRig& rig, uint32_t sector, uint32_t slot, uint32_t from,
                    uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint8_t want[diagnostics::kRecordBytes];
        diagnostics::encode_record(numbered(from + i), want);
        uint8_t got[diagnostics::kRecordBytes];
        REQUIRE(rig.pool.read_slot(sector, slot + i, got));
        CHECK(std::memcmp(got, want, sizeof(want)) == 0);
    }
}

void check_erased(SmallPoolRig& rig, uint32_t sector, uint32_t slot, uint32_t count) {
    for (uint32_t i = 0; i < count; i++) {
        uint8_t got[diagnostics::kRecordBytes];
        REQUIRE(rig.pool.read_slot(sector, slot + i, got));
        CHECK(store::erased(got, sizeof(got)));
    }
}

void leave_room_for_one_page_program(SmallPoolRig& rig) {
    constexpr int kPhaseMs = timing::dwell_of(timing::kUplinkWindowMs).end_ms -
                             timing::kSwitchRetuneMs - static_cast<int>(store::kSlotWriteCostMs) -
                             1;
    rig.now_ms = 20'000 + kPhaseMs;
    timing::ClockState anchored{};
    anchored.utc_valid = true;
    anchored.pps_locked = true;
    rig.state.rf.plan = timing::Scheduler::plan(kPhaseMs, anchored);
    rig.state.rf.dwell = timing::DwellPhase{rig.now_ms, kPhaseMs, true, false};
    rig.clock.set_milliseconds(rig.now_ms);
}

}

TEST_CASE("capture: a drained second costs one flash write per NOR page, not one per record") {
    SmallPoolRig rig;
    rig.now_ms = 1000;
    armed(rig);
    drain_to_slot(rig, kRecordsPerPage);
    const uint32_t sector = frontier_sector(rig);
    const uint32_t writes = rig.flash.writes;
    const uint32_t programs = rig.flash.programs;

    const uint32_t second = diagnostics::Recorder::kPeriodicRecordsPerSecond;
    queue_numbered(rig, second);
    rig.capture.tick(rig.now_ms += 50);

    CHECK(rig.recorder.queued() == 0);
    CHECK(rig.flash.writes - writes == (second + kRecordsPerPage - 1) / kRecordsPerPage);
    CHECK(rig.flash.programs - programs == 3);
    check_numbered(rig, sector, kRecordsPerPage, 0, second);
}

TEST_CASE("capture: a write stops at the sector's end, and the next sector opens with its claim") {
    SmallPoolRig rig;
    rig.now_ms = 1000;
    armed(rig);
    const uint32_t slots = rig.pool.slots_per_sector();
    drain_to_slot(rig, slots - 5);
    const uint32_t first = frontier_sector(rig);
    const uint32_t writes = rig.flash.writes;

    queue_numbered(rig, 10);
    rig.capture.tick(rig.now_ms += 50);

    CHECK(rig.recorder.queued() == 0);
    const uint32_t second = frontier_sector(rig);
    REQUIRE(second != first);
    CHECK(rig.flash.writes - writes == 4);
    check_numbered(rig, first, slots - 5, 0, 5);
    check_numbered(rig, second, 0, 5, 5);
    check_erased(rig, second, 5, 1);
}

TEST_CASE("capture: a window that closes mid-drain commits only the records the flash took") {
    SmallPoolRig rig;
    rig.now_ms = 1000;
    armed(rig);
    drain_to_slot(rig, kRecordsPerPage);
    const uint32_t sector = frontier_sector(rig);
    const uint32_t written = rig.capture.records_written();
    queue_numbered(rig, 15);

    leave_room_for_one_page_program(rig);
    rig.capture.tick(rig.now_ms);

    CHECK(rig.recorder.queued() == 5);
    CHECK(rig.capture.records_written() == written + kRecordsPerPage);
    check_numbered(rig, sector, kRecordsPerPage, 0, kRecordsPerPage);
    check_erased(rig, sector, 2 * kRecordsPerPage, 5);

    rig.state.rf.dwell = timing::DwellPhase{};
    rig.capture.tick(rig.now_ms += 1000);
    CHECK(rig.recorder.queued() == 0);
    check_numbered(rig, sector, kRecordsPerPage, 0, 15);
}

TEST_CASE("capture: a refused capture whose End waits a pass still ends on its End") {
    SmallPoolRig rig;
    rig.fill_flights_to_the_floor();
    rig.now_ms = 1000;
    armed(rig);
    const uint32_t slots = rig.pool.slots_per_sector();
    drain_to_slot(rig, slots - common::CaptureService::kTailSlotsReserved);
    const uint32_t sector = frontier_sector(rig);

    queue_numbered(rig, 1);
    leave_room_for_one_page_program(rig);
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.capturing());
    REQUIRE(rig.capture.stopped() == bus::CaptureStop::NoSectors);

    rig.state.rf.dwell = timing::DwellPhase{};
    rig.capture.tick(rig.now_ms += 1000);
    CHECK_FALSE(rig.capture.capturing());
    uint8_t raw[diagnostics::kRecordBytes];
    diagnostics::Record record{};
    REQUIRE(rig.pool.read_slot(sector, slots - 2, raw));
    REQUIRE(diagnostics::decode_record(raw, record) == Status::Ok);
    CHECK(record.type == diagnostics::Type::Gap);
    REQUIRE(rig.pool.read_slot(sector, slots - 1, raw));
    REQUIRE(diagnostics::decode_record(raw, record) == Status::Ok);
    CHECK(record.type == diagnostics::Type::End);
}

TEST_CASE("capture: stopping a capture does not prepare a spare or evict an intact sector") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 1};
    const uint32_t floor_sectors = SmallPoolRig::kSectors - 1;
    for (uint32_t sector = 0; sector <= floor_sectors; sector++)
        rig.label(sector, store::SectorOwner::Flights, sector + 1, 4000 + sector);
    rig.now_ms = 1000;
    rig.setup();
    rig.recorder.arm();
    const int claim_phase_ms =
        timing::dwell_of(timing::kUplinkWindowMs).end_ms - timing::kSwitchRetuneMs -
        static_cast<int>(store::kSectorEraseCostMs + 2 * store::kSlotWriteCostMs) - 10;
    rig.now_ms = 20'000 + claim_phase_ms;
    timing::ClockState anchored{};
    anchored.utc_valid = true;
    anchored.pps_locked = true;
    rig.state.rf.plan = timing::Scheduler::plan(claim_phase_ms, anchored);
    rig.state.rf.dwell = timing::DwellPhase{rig.now_ms, claim_phase_ms, true, false};
    rig.clock.set_milliseconds(rig.now_ms);
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.capturing());
    REQUIRE(rig.capture.sectors_owned() == 1);
    REQUIRE(rig.pool.allocator().owned(store::SectorOwner::Flights) == floor_sectors + 1);
    REQUIRE_FALSE(rig.capture_store.spare_ready());

    rig.state.rf.dwell = timing::DwellPhase{};
    rig.recorder.disarm();
    rig.capture.tick(rig.now_ms += 50);
    CHECK_FALSE(rig.capture.capturing());
    CHECK(rig.pool.allocator().owned(store::SectorOwner::Flights) == floor_sectors + 1);
    CHECK_FALSE(rig.capture_store.spare_ready());
}

TEST_CASE("capture: closing a capture after a rotation writes Gap, Boot and Config before End") {
    SmallPoolRig rig{SmallPoolRig::kSectors + 1};
    rig.fill_flights_to_the_floor();
    rig.now_ms = 1000;
    armed(rig);
    const uint32_t session = rig.capture.session_id();
    const uint32_t slots = rig.pool.slots_per_sector();

    feed_gently(rig, slots - 2);
    REQUIRE(rig.capture.sectors_owned() == 1);
    REQUIRE(rig.capture_store.slots_left() == 0);
    REQUIRE(rig.recorder.record(bench_record(kBaseUtcS + 5000)));
    rig.capture.tick(rig.now_ms += 50);
    REQUIRE(rig.capture.capturing());
    REQUIRE(rig.capture.sectors_owned() == 1);
    REQUIRE(rig.capture_store.spare_ready());

    rig.recorder.disarm();
    for (int i = 0; i < 10 && rig.capture.capturing(); i++) rig.capture.tick(rig.now_ms += 50);
    REQUIRE_FALSE(rig.capture.capturing());

    std::vector<diagnostics::Type> types;
    uint32_t sector = 0;
    for (uint32_t index = 0; rig.pool.allocator().session_sector(store::SectorOwner::Diagnostics,
                                                                 session, index, sector);
         index++) {
        for (uint32_t slot = 0; slot < slots; slot++) {
            uint8_t raw[diagnostics::kRecordBytes];
            diagnostics::Record record{};
            if (!rig.pool.read_slot(sector, slot, raw) ||
                diagnostics::decode_record(raw, record) != Status::Ok)
                break;
            types.push_back(record.type);
        }
    }
    REQUIRE(types.size() >= 4);
    CHECK(types[types.size() - 4] == diagnostics::Type::Gap);
    CHECK(types[types.size() - 3] == diagnostics::Type::Boot);
    CHECK(types[types.size() - 2] == diagnostics::Type::Config);
    CHECK(types[types.size() - 1] == diagnostics::Type::End);
}

TEST_CASE("capture: announcing a rotation leaves the tail slots for a refusal Gap and End") {
    SmallPoolRig rig{SmallPoolRig::kSectors};
    const uint32_t floor_sectors = SmallPoolRig::kSectors - 1;
    for (uint32_t sector = 0; sector + 1 < floor_sectors; sector++)
        rig.label(sector, store::SectorOwner::Flights, sector + 1, 4000);
    rig.now_ms = 1000;
    armed(rig);
    const uint32_t slots = rig.pool.slots_per_sector();

    feed_gently(rig, slots - 2);
    REQUIRE(rig.capture.sectors_owned() == 1);
    REQUIRE(rig.capture_store.slots_left() == 0);
    REQUIRE(rig.capture_store.spare_ready());

    constexpr int kWriteOnlyPhaseMs =
        timing::dwell_of(timing::kUplinkWindowMs).end_ms - timing::kSwitchRetuneMs - 10;
    auto write_only_dwell = [&](uint32_t step) {
        rig.now_ms = 20'000 + step * 1000 + kWriteOnlyPhaseMs;
        timing::ClockState anchored{};
        anchored.utc_valid = true;
        anchored.pps_locked = true;
        rig.state.rf.plan = timing::Scheduler::plan(kWriteOnlyPhaseMs, anchored);
        rig.state.rf.dwell = timing::DwellPhase{rig.now_ms, kWriteOnlyPhaseMs, true, false};
        rig.clock.set_milliseconds(rig.now_ms);
    };

    REQUIRE(rig.recorder.record(bench_record(kBaseUtcS + 1000)));
    write_only_dwell(0);
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.sectors_owned() == 2);
    REQUIRE(rig.capture_store.slots_left() == slots - 1);
    REQUIRE_FALSE(rig.capture_store.spare_ready());

    for (uint32_t i = 0; i < slots - 5; i++) {
        REQUIRE(rig.recorder.record(bench_record(kBaseUtcS + 2000 + i)));
        write_only_dwell(i + 1);
        rig.capture.tick(rig.now_ms);
    }
    REQUIRE(rig.capture.sectors_owned() == 2);
    REQUIRE(rig.capture_store.slots_left() == 4);
    REQUIRE_FALSE(rig.capture_store.spare_ready());

    rig.flights.begin_session(kBaseUtcS);
    uint8_t flight_raw[common::kStoreRecordBytes]{};
    flight_raw[0] = 1;
    rig.state.rf.dwell = timing::DwellPhase{};
    REQUIRE(rig.flights.append(flight_raw, rig.now_ms) == common::Append::Ok);
    REQUIRE(rig.pool.allocator().owned(store::SectorOwner::Flights) == floor_sectors);
    REQUIRE(rig.capture.sectors_owned() == 1);

    const uint32_t sector = frontier_sector(rig);
    REQUIRE(rig.recorder.record(bench_record(kBaseUtcS + 5000)));
    rig.capture.tick(rig.now_ms += 50);
    REQUIRE(rig.recorder.record(bench_record(kBaseUtcS + 5001)));
    REQUIRE(rig.recorder.record(bench_record(kBaseUtcS + 5002)));
    for (int i = 0; i < 10 && rig.capture.capturing(); i++) rig.capture.tick(rig.now_ms += 50);

    CHECK_FALSE(rig.capture.capturing());
    CHECK(rig.capture.stopped() == bus::CaptureStop::NoSectors);
    uint8_t raw[diagnostics::kRecordBytes];
    diagnostics::Record record{};
    REQUIRE(rig.pool.read_slot(sector, slots - 2, raw));
    REQUIRE(diagnostics::decode_record(raw, record) == Status::Ok);
    CHECK(record.type == diagnostics::Type::Gap);
    REQUIRE(rig.pool.read_slot(sector, slots - 1, raw));
    REQUIRE(diagnostics::decode_record(raw, record) == Status::Ok);
    CHECK(record.type == diagnostics::Type::End);
}

TEST_CASE("capture: nothing reaches the flash in the slot own-ship may be keying the PA in") {
    SmallPoolRig rig;
    rig.setup();
    rig.now_ms = 1000;
    rig.recorder.arm();
    rig.capture.tick(rig.now_ms);
    REQUIRE(rig.capture.capturing());

    rig.state.rf.plan.tx_allowed = true;
    for (int i = 0; i < 10; i++) REQUIRE(rig.recorder.record(bench_record(kBaseUtcS)));
    const uint32_t writes = rig.flash.writes;
    rig.capture.tick(rig.now_ms += 50);
    CHECK(rig.flash.writes == writes);
    CHECK(rig.recorder.queued() == 10);

    rig.state.rf.plan.tx_allowed = false;
    rig.capture.tick(rig.now_ms += 50);
    CHECK(rig.flash.writes > writes);
    CHECK(rig.recorder.queued() == 0);
}

TEST_CASE("log: a store this build has no service for is refused by name, never in silence") {
    SmallPoolRig rig;
    rig.setup();
    common::FlightLogService log{rig.context, rig.flights, nullptr, rig.config};

    events::RxFrame list = link_frame(events::Endpoint::Log, rig.link.session_id(),
                                      "{\"command\":\"list\",\"log\":\"diagnostics\"}");
    list.connection = rig.link.connection(list.session_id);
    rig.bus.log_rx.push(list);
    log.tick(0);

    REQUIRE_FALSE(rig.link.sent.empty());
    const std::string answer = link_text(rig.link.sent.back().bytes);
    CHECK(answer.find("diagnostics") != std::string::npos);
    CHECK(answer.find("no_diagnostics") != std::string::npos);
}

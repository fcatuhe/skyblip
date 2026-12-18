#include <string>
#include <vector>

#include "core/events/link.h"
#include "core/flight/log_record.h"
#include "core/store/sector.h"
#include "doctest/doctest.h"
#include "ports/link.h"
#include "test/support/log_event_read.h"
#include "test/support/log_record_write.h"
#include "test/support/log_transfer.h"
#include "test/support/product_rig.h"
#include "test/support/rig_moves.h"
#include "test/support/traffic_scene.h"

using namespace skyblip;

namespace {

struct Offload {
    uint32_t records{0};
    uint32_t events{0};
    std::vector<flight::LogEvent> event_log{};
    int chunks{0};
    int widest_frame{0};
    int most_records_in_a_chunk{0};
    bool ends_session{false};
    bool ordered{true};
    bool decoded{true};
};

void label_sector(Rig& rig, uint32_t sector, store::SectorOwner owner, uint32_t sequence,
                  uint32_t session) {
    store::SectorHeader header{};
    header.owner = owner;
    header.sequence = sequence;
    header.session_id = session;
    header.record_bytes = static_cast<uint8_t>(flight::kLogRecordBytes);
    uint8_t raw[store::kSectorHeaderBytes];
    store::encode_sector_header(header, raw);
    REQUIRE(is_ok(rig.platform.log_flash().write(sector * platform::host::FlashRegion::kSectorBytes,
                                                 raw, sizeof(raw))));
}

void write_records(Rig& rig, uint32_t sector, uint32_t session, uint32_t first_utc_s,
                   uint32_t count, bool closes) {
    for (uint32_t i = 0; i < count; i++) {
        flight::LogRecord record{};
        record.utc_s = first_utc_s + i * 4;
        record.latitude_1e7 = 485000000;
        record.longitude_1e7 = 85000000;
        record.fix_valid = true;
        record.utc_valid = true;
        record.session_end = closes && i + 1 == count;
        uint8_t raw[flight::kLogRecordBytes];
        flight::encode_log_record(record, session, raw);
        REQUIRE(is_ok(rig.platform.log_flash().write(
            sector * platform::host::FlashRegion::kSectorBytes + flight::log_record_offset(i), raw,
            sizeof(raw))));
    }
}

Offload offload(Rig& rig, uint32_t session) {
    Offload walk{};
    uint32_t from = 0;
    uint32_t last_utc_s = 0;
    while (!walk.ends_session && walk.chunks < 400) {
        char command[96];
        std::snprintf(command, sizeof(command), "{\"command\":\"read\",\"session\":%u,\"from\":%u}",
                      session, from);
        rig.platform.link().clear();
        rig.send_log(command);
        rig.run_for(100);
        const platform::host::Link::Frame* frame = last_log_frame(rig);
        const std::string chunk = frame == nullptr ? "" : link_text(frame->bytes);
        if (chunk.find("\"command\":\"chunk\"") == std::string::npos) {
            walk.decoded = false;
            return walk;
        }
        if (static_cast<int>(frame->bytes.size()) > walk.widest_frame)
            walk.widest_frame = static_cast<int>(frame->bytes.size());

        uint8_t raw[comms::kLogChunkRawBytes];
        const int bytes = chunk_records(frame->bytes, raw, sizeof(raw));
        if (bytes < 0 || bytes % static_cast<int>(flight::kLogRecordBytes) != 0)
            walk.decoded = false;
        const int records = bytes / static_cast<int>(flight::kLogRecordBytes);
        if (records > walk.most_records_in_a_chunk) walk.most_records_in_a_chunk = records;

        for (int i = 0; i < records; i++) {
            const uint8_t* slot = raw + i * flight::kLogRecordBytes;
            flight::LogRecord record{};
            flight::LogEvent event{};
            const Status fix = flight::decode_log_record(slot, session, record);
            if (fix == Status::Unsupported &&
                flight::decode_log_event(slot, session, event) == Status::Ok) {
                walk.events++;
                walk.event_log.push_back(event);
            } else if (fix != Status::Ok) {
                walk.decoded = false;
                return walk;
            } else {
                if (record.utc_s < last_utc_s) walk.ordered = false;
                last_utc_s = record.utc_s;
            }
            walk.records++;
        }
        from += static_cast<uint32_t>(records);
        walk.ends_session = field(chunk, "ends_session") == "true";
        walk.chunks++;
    }
    return walk;
}

void fly_past(Rig& rig, int north_m, bool no_track = false) {
    fly(rig, 1);
    const model::Ownship& own = rig.state().own;
    model::AircraftObservation glider = target_at(own, north_m, 0, 0, 0, 0, rig.now_ms);
    glider.address = 0xDD5EED;
    glider.no_track = no_track;
    const uint32_t now_s = rig.state().traffic_now_s(rig.now_ms);
    glider.received.at_s = now_s;
    rig.state().traffic.update(glider, now_s);
}

const flight::LogEvent* first_of(const Offload& walk, flight::LogKind kind) {
    for (const flight::LogEvent& event : walk.event_log)
        if (event.kind == kind) return &event;
    return nullptr;
}

}

TEST_CASE("flight log: a neighbour's alarm and closest pass, and the cell, ride in the flight") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 20);
    for (int i = 0; i <= 38; i++) fly_past(rig, i <= 19 ? 4000 - 200 * i : 200 * (i - 18));
    fly(rig, 20);
    taxi(rig, 40);
    REQUIRE_FALSE(rig.product.flight_log().recording());

    const Offload walk = offload(rig, rig.product.flight_log().session_id());
    CHECK(walk.ends_session);
    CHECK(walk.decoded);
    CHECK(walk.ordered);
    CHECK(walk.records == rig.product.flight_log().records_written());
    CHECK(rig.product.flight_log().events_dropped() == 0);

    const flight::LogEvent* status = first_of(walk, flight::LogKind::Status);
    REQUIRE(status != nullptr);
    CHECK(status->utc_s >= rig.product.flight_log().session_id());

    const flight::LogEvent* alarm = first_of(walk, flight::LogKind::Alarm);
    REQUIRE(alarm != nullptr);
    CHECK(alarm->target.address == 0xDD5EED);
    CHECK(alarm->target.alarm == traffic::to_number(traffic::Level::Advisory));
    CHECK(alarm->target.distance_m <= traffic::kAdvisoryDistanceM);

    const flight::LogEvent* pass = first_of(walk, flight::LogKind::Encounter);
    REQUIRE(pass != nullptr);
    CHECK(pass->target.address == 0xDD5EED);
    CHECK(pass->target.alarm == traffic::to_number(traffic::Level::Advisory));
    CHECK(pass->target.distance_m < 300);
    CHECK(pass->target.heard_s >= 30);
}

TEST_CASE("flight log: a no-track neighbour close enough to alarm is never written to the flight") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 20);
    for (int i = 0; i <= 38; i++) fly_past(rig, i <= 19 ? 4000 - 200 * i : 200 * (i - 18), true);
    fly(rig, 20);
    taxi(rig, 40);

    const Offload walk = offload(rig, rig.product.flight_log().session_id());
    CHECK(walk.decoded);
    CHECK(first_of(walk, flight::LogKind::Alarm) == nullptr);
    CHECK(first_of(walk, flight::LogKind::Encounter) == nullptr);
    CHECK(first_of(walk, flight::LogKind::Status) != nullptr);
}

TEST_CASE("flight log: the tablet lists a flight and reads it back nine records at a time" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 80);
    taxi(rig, 40);
    const uint32_t session = rig.product.flight_log().session_id();
    const uint32_t written = rig.product.flight_log().records_written();

    CHECK(field(list_count(rig), "sessions") == "1");
    const std::string listed = list_session(rig, 0);
    CHECK(field(listed, "records") == std::to_string(written));
    CHECK(field(listed, "closed") == "true");

    const int per_chunk = comms::log_records_per_chunk(rig.platform.link().payload_bytes());
    CHECK(per_chunk == 9);

    const Offload walk = offload(rig, session);
    CHECK(walk.ends_session);
    CHECK(walk.decoded);
    CHECK(walk.ordered);
    CHECK(walk.records == written);
    CHECK(walk.most_records_in_a_chunk == per_chunk);
    CHECK(walk.chunks == static_cast<int>((written + per_chunk - 1) / per_chunk));
    CHECK(rig.product.flight_log().link_drops() == 0);
}

TEST_CASE(
    "flight log: the offload completes on an iPhone's payload, and in a third the frames on"
    " a large one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 80);
    taxi(rig, 40);
    const uint32_t session = rig.product.flight_log().session_id();
    const uint32_t written = rig.product.flight_log().records_written();
    REQUIRE(written > 20);

    rig.platform.link().declare_payload_bytes(comms::kSmallestSupportedPayloadBytes);
    const Offload small = offload(rig, session);
    CHECK(small.ends_session);
    CHECK(small.decoded);
    CHECK(small.records == written);
    CHECK(small.widest_frame <= comms::kSmallestSupportedPayloadBytes);
    CHECK(small.most_records_in_a_chunk == 6);
    CHECK(small.chunks == static_cast<int>((written + 5) / 6));

    rig.platform.link().declare_payload_bytes(495);
    const Offload large = offload(rig, session);
    CHECK(large.ends_session);
    CHECK(large.decoded);
    CHECK(large.records == written);
    CHECK(large.widest_frame <= 495);
    CHECK(large.most_records_in_a_chunk == comms::kMaxLogRecordsPerChunk);
    CHECK(large.chunks == static_cast<int>((written + comms::kMaxLogRecordsPerChunk - 1) /
                                           comms::kMaxLogRecordsPerChunk));
    CHECK(large.chunks <= small.chunks / 3 + 1);

    CHECK(rig.product.flight_log().link_drops() == 0);
    CHECK(rig.platform.link().refused_oversize == 0);

    rig.platform.link().declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    const uint32_t drops_before = rig.product.flight_log().link_drops();
    rig.platform.link().clear();
    char command[96];
    std::snprintf(command, sizeof(command), "{\"command\":\"read\",\"session\":%u,\"from\":0}",
                  session);
    rig.send_log(command);
    rig.run(rig.now_ms, rig.now_ms + 100);
    REQUIRE(last_log_frame(rig) != nullptr);
    CHECK(link_text(last_log_frame(rig)->bytes) ==
          "{\"command\":\"log\",\"acknowledge\":false,\"reason\":\"small_mtu\"}");
    CHECK(rig.product.flight_log().link_drops() == drops_before);
    CHECK(rig.platform.link().refused_oversize == 0);
}

TEST_CASE("flight log: a reply wider than the asking link carries is answered small_mtu, counted") {
    Rig rig;
    const uint32_t session = kBaseUtcS - 7200;
    const uint32_t slots = flight::kLogSlotsPerSector;
    label_sector(rig, 0, store::SectorOwner::Flights, 1, session);
    write_records(rig, 0, session, session, slots, false);
    label_sector(rig, 1, store::SectorOwner::Flights, 2, session);
    write_records(rig, 1, session, session + slots * 4, slots, true);
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    REQUIRE(field(list_session(rig, 0), "records") == std::to_string(2 * slots));

    rig.platform.link().declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    rig.platform.link().clear();
    rig.send_log("{\"command\":\"list\",\"index\":0}");
    rig.run(rig.now_ms, rig.now_ms + 100);
    REQUIRE(last_log_frame(rig) != nullptr);
    CHECK(link_text(last_log_frame(rig)->bytes) ==
          "{\"command\":\"log\",\"acknowledge\":false,\"reason\":\"small_mtu\"}");
    CHECK(last_log_frame(rig)->bytes.size() == 8);
    CHECK(rig.product.flight_log().link_drops() == 1);
    CHECK(rig.platform.link().refused_oversize == 0);
}

TEST_CASE("flight log: eight chunks over a link that takes four at a time arrive whole") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 200);
    taxi(rig, 40);
    const uint32_t session = rig.product.flight_log().session_id();
    REQUIRE(rig.product.flight_log().records_written() > 8 * 5);

    rig.platform.link().hold_after(4);
    rig.platform.link().clear();
    char command[96];
    std::snprintf(command, sizeof(command),
                  "{\"command\":\"read\",\"session\":%u,\"from\":0,\"count\":8}", session);
    rig.send_log(command);
    rig.send_log("{\"command\":\"list\"}");
    rig.run_for(100);
    CHECK(rig.platform.link().count_on(events::Endpoint::Log) <= 4);
    for (int served = 0; served < 20 && rig.platform.link().count_on(events::Endpoint::Log) < 9;
         served++) {
        rig.platform.link().serve();
        rig.run_for(100);
    }

    std::vector<std::string> sent;
    for (const auto& frame : rig.platform.link().sent)
        if (frame.endpoint == events::Endpoint::Log) sent.push_back(frame.bytes);
    REQUIRE(sent.size() == 9);
    uint32_t from = 0;
    for (size_t i = 0; i < 8 && i < sent.size(); i++) {
        const std::string chunk = link_text(sent[i]);
        CHECK(field(chunk, "command") == "chunk");
        CHECK(field(chunk, "from") == std::to_string(from));
        uint8_t raw[comms::kLogChunkRawBytes];
        from += static_cast<uint32_t>(chunk_records(sent[i], raw, sizeof(raw)) /
                                      static_cast<int>(flight::kLogRecordBytes));
    }
    CHECK(field(link_text(sent.back()), "sessions") == "1");
    CHECK(rig.product.flight_log().link_drops() == 0);
}

TEST_CASE("flight log: a session whose middle sector went to diagnostics still reads back whole") {
    Rig rig;
    const uint32_t session = kBaseUtcS - 7200;
    const uint32_t slots = flight::kLogSlotsPerSector;
    const uint32_t tail = 5;
    const uint32_t last = platform::host::FlashRegion::kSectorCount - 1;

    label_sector(rig, last - 1, store::SectorOwner::Flights, 1, session);
    write_records(rig, last - 1, session, session, slots, false);
    label_sector(rig, 0, store::SectorOwner::Flights, 3, session);
    write_records(rig, 0, session, session + 2 * slots * 4, tail, true);
    label_sector(rig, last, store::SectorOwner::Diagnostics, 4, 77);
    REQUIRE(rig.setup() == Status::Ok);

    taxi(rig, 20);
    CHECK(field(list_count(rig), "sessions") == "1");
    const std::string listed = list_session(rig, 0);
    CHECK(field(listed, "session") == std::to_string(session));
    CHECK(field(listed, "records") == std::to_string(slots + tail));
    CHECK(field(listed, "closed") == "true");

    const Offload walk = offload(rig, session);
    CHECK(walk.ends_session);
    CHECK(walk.decoded);
    CHECK(walk.ordered);
    CHECK(walk.records == slots + tail);
    CHECK(rig.product.flight_log().link_drops() == 0);
}

TEST_CASE("flight log: an offload is refused in the air, on the same gate a settings change is") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 60);
    REQUIRE(rig.product.config_link().config().flight_state() == flight::FlightState::Airborne);

    rig.platform.link().clear();
    rig.send_log("{\"command\":\"list\"}");
    rig.run_for(200);
    const auto* refused = last_log_frame(rig);
    REQUIRE(refused != nullptr);
    CHECK(link_text(refused->bytes).find("in_flight") != std::string::npos);

    rig.platform.link().clear();
    rig.send_log("{\"command\":\"erase\"}");
    rig.run_for(200);
    CHECK(link_text(last_log_frame(rig)->bytes).find("in_flight") != std::string::npos);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);

    CHECK(rig.product.flight_log().recording());
}

TEST_CASE("flight log: a unit with no fix since boot lists its flights") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.config_link().config().flight_state() == flight::FlightState::Unknown);

    rig.send_log("{\"command\":\"list\"}");
    rig.run(0, 200);
    const auto* listed = last_log_frame(rig);
    REQUIRE(listed != nullptr);
    CHECK(link_text(listed->bytes).find("in_flight") == std::string::npos);
}

TEST_CASE("flight log: erasing every flight takes the button, not just the phone" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 60);
    taxi(rig, 40);
    REQUIRE(rig.product.flight_log().records_written() > 0);

    rig.send_log("{\"command\":\"erase\"}");
    rig.run_for(3000);
    CHECK(rig.product.config_link().config().pending() == common::Pending::EraseLog);
    CHECK(rig.product.screen().prompt() == common::Pending::EraseLog);
    CHECK(rig.product.flight_log().sessions_on_flash() >= 1);

    rig.tap();
    rig.run_for(1200);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
    CHECK_FALSE(rig.product.flight_log().erasing());

    rig.send_log("{\"command\":\"erase\"}");
    rig.run_for(3000);
    CHECK(rig.last_on(events::Endpoint::Config).find("refused_on_device") != std::string::npos);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);

    rig.drop_link();
    rig.run_for(200);
    rig.send_log("{\"command\":\"erase\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::EraseLog);
    rig.press();
    rig.run_for(100);
    CHECK(rig.product.flight_log().erasing());

    rig.platform.link().clear();
    rig.run_for(60000, 50);
    CHECK_FALSE(rig.product.flight_log().erasing());
    CHECK(rig.product.flight_log().records_written() == 0);

    CHECK(field(list_count(rig), "sessions") == "0");
}

TEST_CASE("flight log: with no storage the device flies and logs nothing") {
    constexpr ports::Capabilities kNoStorage = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Storage));
    Rig rig{kNoStorage};
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(ports::has(rig.product.capabilities(), ports::Capability::Storage));
    CHECK_FALSE(rig.product.flight_log().available());

    taxi(rig, 20);
    fly(rig, 60);
    CHECK(rig.state().own.flight_state == static_cast<uint8_t>(flight::FlightState::Airborne));
    CHECK(rig.product.flight_log().records_written() == 0);

    taxi(rig, 40);
    rig.platform.link().clear();
    rig.send_log("{\"command\":\"list\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(link_text(last_log_frame(rig)->bytes).find("no_storage") != std::string::npos);
}

TEST_CASE("flight log: a reply held for a phone that left never reaches the next one on its id") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    rig.raise_link(1);
    rig.run_for(200);

    rig.platform.link().clear();
    rig.platform.link().force_status(Status::WouldBlock, false);
    rig.send_log_from(1, "{\"command\":\"list\"}");
    rig.run_for(100);
    REQUIRE(rig.platform.link().count_to(1, events::Endpoint::Log) == 0);

    rig.drop_link(1);
    rig.raise_link(1);
    rig.platform.link().force_status(Status::Ok);
    rig.platform.link().clear();
    rig.run(rig.now_ms, rig.now_ms + ports::kReplyWaitCeilingMs + 500);
    CHECK(rig.platform.link().count_to(1, events::Endpoint::Log) == 0);
}

TEST_CASE("flight log: a read a slow link left half sent stops when its phone leaves") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 200);
    taxi(rig, 40);
    const uint32_t session = rig.product.flight_log().session_id();
    REQUIRE(rig.product.flight_log().records_written() > 8 * 5);

    rig.raise_link(1);
    rig.platform.link().hold_after(4);
    char command[96];
    std::snprintf(command, sizeof(command),
                  "{\"command\":\"read\",\"session\":%u,\"from\":0,\"count\":8}", session);
    rig.platform.link().clear();
    rig.platform.link().serve();
    rig.send_log_from(1, command);
    rig.run_for(100);
    const int sent_before_leaving = rig.platform.link().count_to(1, events::Endpoint::Log);
    REQUIRE(sent_before_leaving > 0);
    REQUIRE(sent_before_leaving < 8);

    rig.drop_link(1);
    rig.raise_link(1);
    rig.platform.link().clear();
    for (int served = 0; served < 10; served++) {
        rig.platform.link().serve();
        rig.run_for(100);
    }
    CHECK(rig.platform.link().count_to(1, events::Endpoint::Log) == 0);
}

TEST_CASE("flight log: the erase verdict for a phone that left never reaches the next one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 60);
    taxi(rig, 40);

    rig.raise_link(1);
    rig.send_log_from(1, "{\"command\":\"erase\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::EraseLog);
    rig.press();
    rig.run_for(100);
    REQUIRE(rig.product.flight_log().erasing());

    rig.drop_link(1);
    rig.raise_link(1);
    rig.platform.link().clear();
    rig.send_log_from(1, "{\"command\":\"list\"}");
    rig.run(rig.now_ms, rig.now_ms + 60000);
    REQUIRE_FALSE(rig.product.flight_log().erasing());
    int erased = 0;
    for (const auto& frame : rig.platform.link().sent)
        if (frame.endpoint == events::Endpoint::Log &&
            field(link_text(frame.bytes), "reason") == "erased")
            erased++;
    CHECK(erased == 0);
    CHECK(field(rig.last_on(events::Endpoint::Log), "reason") == "busy");
}

TEST_CASE("flight log: the erase verdict answers the phone that asked, whoever asks meanwhile") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 60);
    taxi(rig, 40);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_log_from(1, "{\"command\":\"erase\"}");
    rig.run_for(3000);
    rig.press();
    rig.run_for(100);
    REQUIRE(rig.product.flight_log().erasing());

    rig.platform.link().clear();
    rig.send_log_from(2, "{\"command\":\"list\"}");
    rig.run(rig.now_ms, rig.now_ms + 60000);
    REQUIRE_FALSE(rig.product.flight_log().erasing());
    std::string to_holder;
    std::string to_other;
    for (const auto& frame : rig.platform.link().sent) {
        if (frame.endpoint != events::Endpoint::Log) continue;
        (frame.session == 1 ? to_holder : to_other) += link_text(frame.bytes);
    }
    CHECK(to_holder.find("\"reason\":\"erased\"") != std::string::npos);
    CHECK(to_other.find("\"reason\":\"claimed\"") != std::string::npos);
    CHECK(to_other.find("\"reason\":\"erased\"") == std::string::npos);
}

TEST_CASE("flight log: the erase verdict waits when another reply is held on the link") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 60);
    taxi(rig, 40);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_log_from(1, "{\"command\":\"erase\"}");
    rig.run_for(3000);
    rig.press();
    rig.run_for(100);
    REQUIRE(rig.product.flight_log().erasing());

    const uint32_t before = rig.platform.log_flash().erases;
    const uint32_t sectors = rig.platform.log_flash().sector_count();
    while (rig.product.flight_log().erasing() &&
           rig.platform.log_flash().erases - before + common::kEraseCeilingSectors < sectors)
        rig.run_for(50);
    REQUIRE(rig.product.flight_log().erasing());

    rig.platform.link().clear();
    rig.platform.link().force_status(Status::WouldBlock, false);
    rig.send_log_from(2, "{\"command\":\"list\"}");
    while (rig.product.flight_log().erasing()) rig.run_for(50);

    rig.platform.link().force_status(Status::Ok);
    rig.run_for(500);

    std::string to_holder;
    std::string to_other;
    for (const auto& frame : rig.platform.link().sent) {
        if (frame.endpoint != events::Endpoint::Log) continue;
        (frame.session == 1 ? to_holder : to_other) += link_text(frame.bytes);
    }
    CHECK(to_other.find("\"reason\":\"claimed\"") != std::string::npos);
    CHECK(to_holder.find("\"reason\":\"erased\"") != std::string::npos);
    CHECK(to_other.find("\"reason\":\"erased\"") == std::string::npos);
}

TEST_CASE("flight log: a held erase verdict never reaches a new phone on the same session id") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    fly(rig, 60);
    taxi(rig, 40);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_log_from(1, "{\"command\":\"erase\"}");
    rig.run_for(3000);
    rig.press();
    rig.run_for(100);
    REQUIRE(rig.product.flight_log().erasing());

    const uint32_t before = rig.platform.log_flash().erases;
    const uint32_t sectors = rig.platform.log_flash().sector_count();
    while (rig.product.flight_log().erasing() &&
           rig.platform.log_flash().erases - before + common::kEraseCeilingSectors < sectors)
        rig.run_for(50);
    REQUIRE(rig.product.flight_log().erasing());

    rig.platform.link().clear();
    rig.platform.link().force_status(Status::WouldBlock, false);
    rig.send_log_from(2, "{\"command\":\"list\"}");
    while (rig.product.flight_log().erasing()) rig.run_for(50);

    rig.drop_link(1);
    rig.raise_link(1);
    rig.platform.link().force_status(Status::Ok);
    rig.run_for(500);

    int erased = 0;
    for (const auto& frame : rig.platform.link().sent)
        if (frame.endpoint == events::Endpoint::Log && frame.session == 1 &&
            field(link_text(frame.bytes), "reason") == "erased")
            erased++;
    CHECK(erased == 0);
}

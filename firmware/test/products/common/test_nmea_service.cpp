#include <string>
#include <vector>

#include "core/events/link.h"
#include "core/events/rf.h"
#include "core/flight/atmosphere.h"
#include "core/model/ownship.h"
#include "core/protocol/adsl.h"
#include "core/protocol/air.h"
#include "core/protocol/callsign.h"
#include "core/timing/slot.h"
#include "core/units/units.h"
#include "doctest/doctest.h"
#include "hardware/parts/sx1262/model.h"
#include "hardware/platform/host/clock.h"
#include "hardware/platform/host/link.h"
#include "hardware/platform/host/random.h"
#include "ports/null.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/nmea_checksum.h"
#include "test/support/nmea_stream.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

void hear(Rig& rig, uint32_t address, int32_t north_m, int32_t east_m, int32_t up_m,
          uint16_t track_c9 = 256) {
    model::Ownship transmitter = rig.state().own;
    transmitter.latitude_1e7 +=
        static_cast<int32_t>(static_cast<int64_t>(north_m) * 1000000 / 11132);
    transmitter.longitude_1e7 +=
        static_cast<int32_t>(static_cast<int64_t>(east_m) * 1000000 / 7460);
    transmitter.altitude_hae_mm += up_m * 1000;
    transmitter.track_cdeg = to_centi_degrees(Cordic9(track_c9)).value;
    transmitter.speed_mm_s = 40000;
    transmitter.vdop_e2 = 150;

    adsl::Packet packet;
    protocol::from_own(packet, transmitter, address, 6, 4);
    packet.scramble();
    packet.set_crc();

    uint8_t chips[protocol::kTxChipBytes];
    const size_t chip_bytes =
        wire::manchester_frame(adsl::kSyncWord, packet.data, adsl::kFrameBytes, chips);

    events::RfEvent event{};
    event.type = events::RfEventType::RxDone;
    event.rssi_dbm = -80;
    event.bytes = models::Sx1262::deliver_after_sync(
        chips, static_cast<uint8_t>(chip_bytes), protocol::kSharedSync, protocol::kSharedSyncBits,
        event.data.data(), protocol::kRxChipBytes);
    rig.product.bus().rf.push(event);
}

void hear_callsign(Rig& rig, uint32_t address, const char* callsign) {
    adsl::Packet packet;
    protocol::from_own_callsign(packet, address, 6, callsign);
    packet.scramble();
    packet.set_crc();

    uint8_t chips[protocol::kTxChipBytes];
    const size_t chip_bytes =
        wire::manchester_frame(adsl::kSyncWord, packet.data, adsl::kFrameBytes, chips);

    events::RfEvent event{};
    event.type = events::RfEventType::RxDone;
    event.rssi_dbm = -80;
    event.bytes = models::Sx1262::deliver_after_sync(
        chips, static_cast<uint8_t>(chip_bytes), protocol::kSharedSync, protocol::kSharedSyncBits,
        event.data.data(), protocol::kRxChipBytes);
    rig.product.bus().rf.push(event);
}

void park(Rig& rig, uint32_t seconds) { rig.seconds(seconds, 200, 900); }

std::string last_of(Rig& rig, const char* kind) {
    std::string found;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind(kind, 0) == 0) found = sentence;
    return found;
}

}

TEST_CASE("nmea: a tablet that pairs starts hearing sentences, and they stop when it leaves" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);

    CHECK(rig.platform.link().count_on(events::Endpoint::Nmea) == 0);

    rig.raise_link();
    fly(rig, 3);
    REQUIRE(rig.link_up());
    const std::vector<std::string> heard = sentences(rig);
    REQUIRE(heard.size() >= 3);
    for (const std::string& sentence : heard) CHECK(checksum_ok(sentence));
    CHECK(count_of(rig, "$PFLAU") >= 3);

    rig.platform.link().clear();
    rig.drop_link();
    fly(rig, 3);
    CHECK(rig.platform.link().count_on(events::Endpoint::Nmea) == 0);
}

TEST_CASE("nmea: an aircraft heard over the air becomes a $PFLAA a tablet can parse" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 1);
    rig.platform.link().clear();

    hear(rig, 0xC5D804, 1200, 800, 150);
    fly(rig, 2);

    std::string traffic;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$PFLAA,", 0) == 0) traffic = sentence;
    REQUIRE_FALSE(traffic.empty());
    CHECK(checksum_ok(traffic));

    const std::vector<std::string> values = fields(traffic);
    REQUIRE(values.size() >= 12);
    CHECK(std::stoi(values[2]) > 900);
    CHECK(std::stoi(values[2]) < 1500);
    CHECK(std::stoi(values[3]) > 500);
    CHECK(std::stoi(values[3]) < 1100);
    CHECK(std::stoi(values[4]) > 100);
    CHECK(values[5] == "2");
    CHECK(values[6] == "C5D804");
    CHECK(values[11] == "1");
}

TEST_CASE("nmea: a target that named itself reaches the tablet with the name on its ID") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 1);

    hear(rig, 0xC5D804, 1200, 800, 150);
    hear_callsign(rig, 0xC5D804, "D-KXYZ");
    rig.platform.link().clear();
    hear(rig, 0xC5D804, 1200, 800, 150);
    fly(rig, 2);

    const std::vector<std::string> values = fields(last_of(rig, "$PFLAA,"));
    REQUIRE(values.size() >= 12);
    CHECK(values[6] == "C5D804!D-KXYZ");
}

TEST_CASE("nmea: PFLAU says GPS 1 on the ground, which XCSoar draws as a 2D fix") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    park(rig, 3);
    rig.raise_link();
    park(rig, 3);
    REQUIRE(rig.state().own.fix_valid);
    REQUIRE(flight::state_from(rig.state().own.flight_state) == flight::FlightState::Ground);
    CHECK(fields(last_of(rig, "$PFLAU"))[3] == "1");

    CHECK(fields(last_of(rig, "$PGRMZ"))[3] == "3");

    rig.platform.link().clear();
    fly(rig, 12);
    REQUIRE(flight::state_from(rig.state().own.flight_state) == flight::FlightState::Airborne);
    CHECK(fields(last_of(rig, "$PFLAU"))[3] == "2");
}

TEST_CASE("nmea: PFLAU's TX field is the transmitter's own gate, so a silent device admits it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.bring_receiver_up());
    fly(rig, 3);
    rig.raise_link();
    fly(rig, gnss::kFirstFixSettleMs / 1000);
    REQUIRE(rig.state().own.tx_settled);
    REQUIRE(fields(last_of(rig, "$PFLAU"))[2] == "1");

    rig.platform.pps().set_locked(false);
    fly(rig, timing::kPpsEdgeMaxAgeMs / 1000 + 1);
    rig.platform.link().clear();
    fly(rig, 2);
    const std::vector<std::string> values = fields(last_of(rig, "$PFLAU"));
    CHECK(values[2] == "0");
    CHECK(values[3] == "2");
    CHECK(rig.state().own.fix_valid);
}

TEST_CASE("nmea: an advisory goes out as FLARM alarm level 1" * doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 1);

    for (int pass = 0; pass < 4; pass++) {
        hear(rig, 0x112233, 400, 150, 31, 223);
        fly(rig, 1);
    }
    REQUIRE(rig.state().alarm_level == traffic::Level::Advisory);

    std::string status;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$PFLAU,", 0) == 0) status = sentence;
    REQUIRE_FALSE(status.empty());
    const std::vector<std::string> values = fields(status);
    REQUIRE(values.size() >= 10);
    CHECK(std::stoi(values[1]) >= 1);
    CHECK(std::stoi(values[3]) == 2);
    CHECK(std::stoi(values[5]) == 1);
    CHECK(std::stoi(values[5]) == static_cast<int>(traffic::to_number(rig.state().alarm_level)));
    CHECK(std::stoi(values[6]) < -60);
    CHECK(std::stoi(values[6]) > -120);
    CHECK(std::stoi(values[7]) == 2);
    CHECK(std::stoi(values[9]) < 600);
    CHECK(values[10] == "112233");

    std::string target;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$PFLAA,", 0) == 0) target = sentence;
    REQUIRE_FALSE(target.empty());
    CHECK(target.rfind("$PFLAA,1,", 0) == 0);
}

TEST_CASE(
    "nmea: every frame fits the payload the central negotiated, down to what BLE guarantees") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.link().declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 1);
    hear(rig, 0xABCDEF, 900, -400, -60);
    fly(rig, 2);

    int frames = 0;
    for (const auto& frame : rig.platform.link().sent) {
        if (frame.endpoint != events::Endpoint::Nmea) continue;
        frames++;
        CHECK(frame.bytes.size() <= ports::kMinimumLinkPayloadBytes);
    }
    CHECK(frames > 0);
    CHECK(rig.platform.link().refused_oversize == 0);
    const std::vector<std::string> heard = sentences(rig);
    REQUIRE(heard.size() >= 2);
    for (const std::string& sentence : heard) CHECK(checksum_ok(sentence));
    bool saw_traffic = false;
    for (const std::string& sentence : heard)
        saw_traffic = saw_traffic || sentence.rfind("$PFLAA,", 0) == 0;
    CHECK(saw_traffic);
}

TEST_CASE("nmea: more targets than one pass carries are all refreshed inside the bound") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    fly(rig, 1);

    const int count = traffic::TrafficTable::kMaxTargets;
    for (int i = 0; i < count; i++) {
        hear(rig, 0x200000u + static_cast<uint32_t>(i), 500 + 100 * i, 200 - 30 * i, 40 + 5 * i);
        if ((i + 1) % 4 == 0) {
            rig.run(rig.now_ms, rig.now_ms + 40);
            rig.now_ms += 50;
        }
    }
    fly(rig, 1);
    REQUIRE(rig.state().traffic.count() == count);
    rig.platform.link().clear();

    fly(rig, common::NmeaService::kTargetRefreshCeilingMs / 1000);
    const std::vector<std::string> heard = sentences(rig);
    for (int i = 0; i < count; i++) {
        char address_hex[8];
        std::snprintf(address_hex, sizeof(address_hex), "%06X",
                      0x200000u + static_cast<uint32_t>(i));
        bool named = false;
        for (const std::string& sentence : heard)
            named = named || (sentence.rfind("$PFLAA,", 0) == 0 &&
                              sentence.find(address_hex) != std::string::npos);
        CHECK_MESSAGE(named, "target ", address_hex, " was never refreshed inside the bound");
    }
    CHECK(count_of(rig, "$PFLAU") >=
          static_cast<int>(common::NmeaService::kTargetRefreshCeilingMs / 1000));
    CHECK(count_of(rig, "$PFLAA") <=
          common::NmeaService::kTargetsPerPass *
              (static_cast<int>(common::NmeaService::kTargetRefreshCeilingMs / 1000) + 1));
}

TEST_CASE("nmea: a pass longer than the link's share reaches a tablet at the BLE minimum whole") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    rig.platform.link().declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    fly(rig, 1);
    for (int i = 0; i < 4; i++)
        hear(rig, 0x300000u + static_cast<uint32_t>(i), 500 + 100 * i, 200, 40 + 5 * i);
    fly(rig, 1);
    REQUIRE(rig.state().traffic.count() == 4);

    rig.platform.link().hold_after(4);
    rig.platform.link().clear();
    for (int second = 0; second < 2; second++) {
        rig.push_timed_fix(25000, 900);
        for (uint32_t offset_ms = 0; offset_ms < 1000; offset_ms += 10) {
            rig.platform.link().serve();
            rig.run(rig.now_ms + offset_ms, rig.now_ms + offset_ms, 10);
        }
        rig.now_ms += 1000;
        rig.utc_offset_s++;
    }

    const std::vector<std::string> heard = sentences(rig);
    for (const std::string& sentence : heard) CHECK(checksum_ok(sentence));
    CHECK(count_of(rig, "$PFLAU") >= 2);
    CHECK(count_of(rig, "$PFLAA") >= 4);
    CHECK(rig.product.nmea().link_drops() == 0);
}

namespace {

struct ServiceRig {
    platform::host::Clock clock;
    platform::host::Link link;
    ports::NullRoles null;
    platform::host::Identity identity{platform::host::Identity::kSerial};
    platform::host::Random random{};
    ports::Roles roles{
        clock,          null.rf,          link,     null.display,         null.key_value,
        null.log_flash, null.annunciator, null.dfu, null.die_temperature, null.indicator,
        null.gnss,      identity,         random};
    bus::Bus bus{};
    bus::State state{};
    diagnostics::Recorder recorder{};
    runtime::Context context{roles, bus, state, recorder};
    go::Settings settings{};
    go::SettingsStore store{settings, state.activation, state.own_transponder, state.aboard};
    common::ConfigService config{link, store};
    common::NmeaService nmea;

    explicit ServiceRig(ports::Capabilities fitted = ports::Capability::Link)
        : nmea(context, config) {
        roles.capabilities = fitted;
        state.own.fix_valid = true;
        state.own.utc_valid = true;
        state.own.latitude_1e7 = 485000000;
        state.own.longitude_1e7 = 85000000;
        link.raise_link(1);
        config.on_link_up(
            events::LinkUp{1, platform::host::Link::kDefaultPayloadBytes, link.connection(1)});
        REQUIRE(nmea.setup() == Status::Ok);
    }

    int frames() { return link.count_on(events::Endpoint::Nmea); }
};

}

TEST_CASE("nmea: a pass no central subscribed to is let go, uncounted and not retried") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 3);
    rig.raise_link();
    rig.platform.link().subscribe(events::Endpoint::Nmea, false);
    fly(rig, 3);

    CHECK(rig.platform.link().count_on(events::Endpoint::Nmea) == 0);
    CHECK(rig.product.nmea().link_drops() == 0);
    CHECK(rig.platform.link().unheard <= 6);

    rig.platform.link().subscribe(events::Endpoint::Nmea, true);
    fly(rig, 2);
    CHECK(count_of(rig, "$PFLAU") >= 1);
}

TEST_CASE("nmea: a board with no link fitted says nothing on it") {
    ServiceRig unfitted(ports::Capability::None);
    for (uint32_t now_ms = 0; now_ms <= 5000; now_ms += 100) unfitted.nmea.tick(now_ms);
    CHECK_FALSE(unfitted.nmea.enabled());
    CHECK(unfitted.frames() == 0);

    ServiceRig speaking;
    for (uint32_t now_ms = 0; now_ms <= 5000; now_ms += 100) speaking.nmea.tick(now_ms);
    CHECK(speaking.nmea.enabled());
    CHECK(speaking.frames() > 0);
}

TEST_CASE("nmea: a paired tablet keeps hearing the device across the 49.7-day wrap") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 0xFFFFFF00u - 2000u;
    rig.raise_link();
    for (int i = 0; i < 2; i++) rig.second_across(25000, 900);
    REQUIRE(rig.link_up());
    REQUIRE(count_of(rig, "$PFLAU") >= 2);

    rig.platform.link().clear();
    for (int i = 0; i < 4; i++) rig.second_across(25000, 900);
    CHECK(count_of(rig, "$PFLAU") >= 4);
    for (const std::string& sentence : sentences(rig)) CHECK(checksum_ok(sentence));
}

#include <cstdint>
#include <cstring>

#include "core/model/aircraft.h"
#include "core/traffic/versions.h"
#include "doctest/doctest.h"
#include "protocols/adsl/packet.h"
#include "simulator/world/air.h"
#include "test/support/armings_rig.h"
#include "test/support/simulator_run.h"
#include "test/support/traffic_scene.h"

using namespace skyblip;

namespace {

constexpr uint32_t kUtcS = 1000;
constexpr uint8_t kHeavyRotorcraft = 15;

void ready(Armings& armings) {
    armings.ready_to_transmit(kUtcS);
    model::Ownship& own = armings.state.own;
    own.latitude_1e7 = 481000000;
    own.longitude_1e7 = 81000000;
    own.altitude_hae_mm = 1000000;
    own.speed_mm_s = 30000;
    own.hdop_e2 = 90;
    own.vdop_e2 = 120;
    own.climb_valid = true;
    own.aircraft_category = kHeavyRotorcraft;
}

const ports::RfPlan* last_with_burst(const Armings& armings) {
    const ports::RfPlan* found = nullptr;
    for (uint32_t i = 0; i < armings.rf.handed; i++)
        if (armings.rf.plans[i].tx != nullptr) found = &armings.rf.plans[i];
    return found;
}

adsl::Packet packet_in(const ports::RfPlan& plan) {
    simulator::AirRecord record{};
    record.event = simulator::AirEvent::Tx;
    const uint8_t sync_bytes = plan.tx_sync_bits / 8;
    std::memcpy(record.chips, plan.tx_sync, sync_bytes);
    std::memcpy(record.chips + sync_bytes, plan.tx, plan.tx_bytes);
    record.bytes = static_cast<uint16_t>(sync_bytes + plan.tx_bytes);
    adsl::Packet packet{};
    REQUIRE(packet_of(record, packet));
    return packet;
}

void hear_issue1_client(Armings& armings) {
    const model::Ownship& own = armings.state.own;
    model::AircraftObservation client = target_at(own, 300, 0, 0, 30, 90, own.fix_at_ms);
    client.adsl_version = adsl::Packet::kProtocolVersionIssue1;
    client.source = model::Source::AdslDirect;
    client.received.at_s = kUtcS;
    armings.versions.hear_traffic(client, kUtcS);
}

}

TEST_CASE("rf: a close Issue 1 client heard after arming rewrites the position at its instant" *
          doctest::test_suite("main")) {
    Armings armings;
    ready(armings);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.tick_in(0, 420);
    REQUIRE(armings.rf.with_tx == 1);
    const ports::RfPlan armed = *last_with_burst(armings);
    REQUIRE(int(packet_in(armed).protocol_version()) == adsl::Packet::kProtocolVersionIssue2);

    hear_issue1_client(armings);
    armings.tick_in(0, 430);
    CHECK(armings.rf.withdrawn == 1);
    CHECK(armings.rf.withdrawn_at_us == armed.tx_at_us);
    REQUIRE(armings.rf.with_tx == 2);
    const ports::RfPlan rewritten = *last_with_burst(armings);
    CHECK(rewritten.tx_at_us == armed.tx_at_us);
    CHECK_FALSE(rewritten.tx_forced);
    const adsl::Packet sent = packet_in(rewritten);
    CHECK(int(sent.protocol_version()) == adsl::Packet::kProtocolVersionIssue1);
    CHECK(int(sent.aircraft_category) == 3);

    armings.tick_in(0, 440);
    CHECK(armings.rf.withdrawn == 1);
    CHECK(armings.rf.with_tx == 2);
}

TEST_CASE("rf: a position Issue 1 cannot write is withdrawn and held once the client is heard") {
    Armings armings;
    ready(armings);
    armings.state.own.climb_valid = false;
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.tick_in(0, 420);
    REQUIRE(armings.rf.with_tx == 1);
    const uint32_t held = armings.state.air.tx_held_for_b5;

    hear_issue1_client(armings);
    armings.tick_in(0, 430);
    CHECK(armings.rf.withdrawn == 1);
    CHECK(armings.rf.with_tx == 1);
    CHECK(armings.state.air.tx_held_for_b5 == held + 1);
}

TEST_CASE("rf: a client filed while a position is carried brings the next pass at once") {
    Armings armings;
    ready(armings);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.tick_in(0, 420);
    REQUIRE(armings.rf.with_tx == 1);
    const uint32_t now_ms = static_cast<uint32_t>(armings.clock.microseconds() / 1000);
    REQUIRE(armings.radio.due_in_ms(now_ms) > 0);

    hear_issue1_client(armings);
    CHECK(armings.radio.due_in_ms(now_ms) == 0);
    armings.tick_in(0, 430);
    CHECK(armings.radio.due_in_ms(now_ms + 10) > 0);
}

TEST_CASE("rf: a lapsed Status that lowers the readable version brings the next pass at once") {
    Armings armings;
    ready(armings);
    const model::Ownship& own = armings.state.own;
    model::AircraftObservation client = target_at(own, 300, 0, 0, 30, 90, own.fix_at_ms);
    client.adsl_version = adsl::Packet::kProtocolVersionIssue1;
    client.source = model::Source::AdslDirect;
    client.received.at_s = kUtcS;
    armings.versions.hear_traffic(client, kUtcS);
    armings.versions.hear_status(client.address_mapping_table, client.address,
                                 adsl::Packet::kProtocolVersionIssue2,
                                 kUtcS - traffic::kStatusForgetS);
    REQUIRE(armings.radio.setup() == Status::Ok);
    armings.tick_in(0, 420);
    REQUIRE(armings.rf.with_tx == 1);
    const ports::RfPlan armed = *last_with_burst(armings);
    REQUIRE(int(packet_in(armed).protocol_version()) == adsl::Packet::kProtocolVersionIssue2);
    const uint32_t now_ms = static_cast<uint32_t>(armings.clock.microseconds() / 1000);
    REQUIRE(armings.radio.due_in_ms(now_ms) > 0);

    armings.versions.age_out(kUtcS + 1);
    CHECK(armings.radio.due_in_ms(now_ms) == 0);
    armings.tick_in(0, 430);
    CHECK(armings.rf.withdrawn == 1);
    CHECK(armings.rf.withdrawn_at_us == armed.tx_at_us);
    REQUIRE(armings.rf.with_tx == 2);
    CHECK(int(packet_in(*last_with_burst(armings)).protocol_version()) ==
          adsl::Packet::kProtocolVersionIssue1);
}

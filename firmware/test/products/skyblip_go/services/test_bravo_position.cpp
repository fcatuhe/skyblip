#include <cstdint>

#include "core/comms/peer.h"
#include "core/model/aircraft.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "test/support/nearby_glass.h"
#include "test/support/paired_flight.h"
#include "test/support/radar_rig.h"

using namespace skyblip;

TEST_CASE("bravo position: a Go without a fix lists traffic around its Bravo's, saying BRAVO GPS") {
    PairedFlight flight;
    flight.run_until(10000);
    flight.simulator.world().set_fix(false);
    flight.run_until(26000);
    REQUIRE_FALSE(flight.go().own.fix_valid);
    REQUIRE(flight.go().bravo == comms::BravoState::Live);
    CHECK(flight.reads("BRAVO GPS"));
    CHECK_FALSE(reads_at(flight.glass(), go::kNoTxPad, 2, "NO", 2, false));

    flight.simulator.world().tap_pad();
    flight.run_until(28000);
    REQUIRE(flight.simulator.product().screen().page() == go::Page::Nearby);
    CHECK(go::nearby_lists(flight.glass(), 'B', "300002"));
}

TEST_CASE("bravo position: a Go taxiing on its Bravo's fix drops N and rotates to Bravo's track") {
    {
        PairedFlight taxi;
        taxi.simulator.world().set_speed_kt(8);
        taxi.run_until(10000);
        taxi.simulator.world().set_fix(false);
        taxi.run_until(16000);
        REQUIRE(taxi.reads("BRAVO GPS"));
        CHECK_FALSE(reads_in(taxi.glass(), "N", 80, 0, 120, 40, 2));
    }

    {
        PairedFlight parked;
        parked.simulator.world().set_speed_kt(0);
        parked.run_until(10000);
        parked.simulator.world().set_fix(false);
        parked.run_until(16000);
        REQUIRE(parked.reads("BRAVO GPS"));
        CHECK(reads_in(parked.glass(), "N", 80, 0, 120, 40, 2));
    }
}

TEST_CASE("bravo position: Bravo's fix raises no alarm and puts nothing on air") {
    PairedFlight flight;
    flight.run_until(10000);
    flight.simulator.world().set_fix(false);
    flight.run_until(16000);
    REQUIRE(flight.reads("BRAVO GPS"));
    CHECK(flight.go().alarm_level == traffic::Level::None);
    CHECK_FALSE(flight.go().transmit.on_air());
    CHECK_FALSE(flight.go().own_second.fix_valid);
}

TEST_CASE("bravo position: a Go whose fix comes back plots around its own again") {
    PairedFlight flight;
    flight.run_until(10000);
    flight.simulator.world().set_fix(false);
    flight.run_until(16000);
    REQUIRE(flight.reads("BRAVO GPS"));
    flight.simulator.world().set_fix(true);
    flight.run_until(20000);
    CHECK(flight.go().own.fix_valid);
    CHECK_FALSE(flight.reads("BRAVO GPS"));
}

TEST_CASE("bravo position: a Go whose Bravo has no fix either reads its own stage") {
    PairedFlight flight;
    flight.run_until(10000);
    flight.simulator.aboard().set_fix(false);
    flight.simulator.world().set_fix(false);
    flight.run_until(16000);
    CHECK_FALSE(flight.reads("BRAVO GPS"));
    CHECK(reads_in(flight.glass(), "NO FIX", 40, 120, 160, 160, 2));
    CHECK_FALSE(reads_in(flight.glass(), "NO FIX", 40, 140, 160, 170));
    flight.simulator.world().gnss().time_lost = true;
    flight.run_until(18000);
    CHECK(reads_in(flight.glass(), "NO SIGNAL", 20, 120, 180, 160, 2));
    CHECK_FALSE(reads_in(flight.glass(), "NO FIX", 20, 100, 180, 180));
}

TEST_CASE("bravo position: a Go that never had UTC shows no B, and blames nothing on its Bravo") {
    PairedFlight flight;
    flight.simulator.world().gnss().time_lost = true;
    flight.simulator.world().set_fix(false);
    flight.run_until(16000);
    REQUIRE_FALSE(flight.go().own.utc_valid);
    CHECK(flight.reads("BRAVO GPS"));
    CHECK(flight.go().bravo == comms::BravoState::Untimed);
    CHECK_FALSE(go::marks_bravo_live(flight.glass()));
    CHECK_FALSE(go::corner_reads(flight.glass(), "BRAVO"));
    CHECK_FALSE(go::corner_reads(flight.glass(), "BRAVO", false));
}

TEST_CASE("bravo position: health carries Bravo's fix, and a half position is refused whole") {
    comms::PeerHealth health{};
    health.boot_epoch = 7;
    health.listening = true;
    comms::BravoPosition position{};
    position.latitude_1e7 = -485000000;
    position.longitude_1e7 = 85000000;
    position.age_ms = 400;
    position.altitude_m = 1047;
    position.speed_q = 185;
    position.track_c9 = 128;
    health.position = position;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    const int bytes = comms::write_health(health, frame, sizeof(frame));
    REQUIRE(bytes > 0);
    const Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    REQUIRE(read.value().position);
    CHECK(read.value().position->latitude_1e7 == -485000000);
    CHECK(read.value().position->age_ms == 400);
    CHECK(read.value().position->altitude_m == 1047);
    CHECK(read.value().position->speed_q == 185);
    CHECK(read.value().position->track_c9 == 128);

    health.position->speed_q.reset();
    health.position->altitude_m.reset();
    const int narrower = comms::write_health(health, frame, sizeof(frame));
    const Result<comms::PeerHealth> plain =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(narrower)));
    REQUIRE(plain.ok());
    CHECK_FALSE(plain.value().position->speed_q);
    CHECK_FALSE(plain.value().position->altitude_m);
}

#include <cstdint>
#include <string>
#include <vector>

#include "core/comms/peer.h"
#include "core/flight/state.h"
#include "core/model/aircraft.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "test/support/nearby_glass.h"
#include "test/support/nmea_checksum.h"
#include "test/support/nmea_stream.h"
#include "test/support/paired_flight.h"
#include "test/support/paired_products.h"
#include "test/support/radar_rig.h"

using namespace skyblip;

namespace {

std::vector<std::string> go_nmea_sentences(PairedFlight& flight) {
    std::string all;
    for (const auto& frame : flight.simulator.go().platform().link().sent)
        if (frame.endpoint == events::Endpoint::Nmea) all += frame.bytes;
    std::vector<std::string> out;
    size_t at = 0;
    while (true) {
        const size_t end = all.find("\r\n", at);
        if (end == std::string::npos) break;
        out.push_back(all.substr(at, end - at));
        at = end + 2;
    }
    return out;
}

bool has_pflaa_for(const std::vector<std::string>& lines, const char* hex_id) {
    for (const std::string& line : lines) {
        if (line.rfind("$PFLAA,", 0) != 0) continue;
        const std::vector<std::string> parts = fields(line);
        if (parts.size() >= 7 && parts[6].rfind(hex_id, 0) == 0) return true;
    }
    return false;
}

std::string last_sentence(const std::vector<std::string>& lines, const char* prefix) {
    std::string found;
    for (const std::string& line : lines)
        if (line.rfind(prefix, 0) == 0) found = line;
    return found;
}

}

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

TEST_CASE("bravo position: a Go without a fix passes Bravo's traffic and fix over Bluetooth NMEA" *
          doctest::test_suite("main")) {
    PairedFlight flight;
    flight.simulator.go().platform().link().raise_link(1);
    flight.run_until(10000);
    flight.simulator.world().set_fix(false);
    flight.run_until(14000);
    flight.simulator.go().platform().link().clear();
    flight.run_until(18000);

    REQUIRE_FALSE(flight.go().own.fix_valid);
    REQUIRE(flight.go().bravo == comms::BravoState::Live);

    const std::vector<std::string> lines = go_nmea_sentences(flight);
    REQUIRE_FALSE(lines.empty());
    for (const std::string& line : lines) CHECK(checksum_ok(line));

    CHECK(has_pflaa_for(lines, "300002"));

    const std::string rmc = last_sentence(lines, "$GPRMC,");
    REQUIRE_FALSE(rmc.empty());
    CHECK(fields(rmc)[2] == "A");

    const std::string gga = last_sentence(lines, "$GPGGA,");
    REQUIRE_FALSE(gga.empty());
    CHECK(fields(gga)[6] == "1");
    CHECK(std::stoi(fields(gga)[7]) > 0);
    CHECK(fields(gga)[8] != "0.00");

    const std::string gsa = last_sentence(lines, "$GPGSA,");
    REQUIRE_FALSE(gsa.empty());
    CHECK(fields(gsa)[2] == "3");

    const std::string pflau = last_sentence(lines, "$PFLAU,");
    REQUIRE_FALSE(pflau.empty());
    const std::vector<std::string> status = fields(pflau);
    CHECK(std::stoi(status[1]) >= 1);
    CHECK(status[2] == "0");
    CHECK(status[3] == "2");
    CHECK(status[5] == "0");

    flight.simulator.aboard().set_fix(false);
    flight.run_until(23000);
    flight.simulator.go().platform().link().clear();
    flight.run_until(26000);

    const std::vector<std::string> unfixed = go_nmea_sentences(flight);
    CHECK_FALSE(has_pflaa_for(unfixed, "300002"));
    const std::string unfixed_pflau = last_sentence(unfixed, "$PFLAU,");
    REQUIRE_FALSE(unfixed_pflau.empty());
    CHECK(fields(unfixed_pflau)[3] == "0");
    const std::string unfixed_rmc = last_sentence(unfixed, "$GPRMC,");
    REQUIRE_FALSE(unfixed_rmc.empty());
    CHECK(fields(unfixed_rmc)[2] == "V");
}

TEST_CASE(
    "bravo position: a Go that never had UTC folds Bravo's traffic and sends it over Bluetooth") {
    PairedFlight flight;
    flight.simulator.go().platform().link().raise_link(1);
    flight.simulator.world().gnss().time_lost = true;
    flight.simulator.world().set_fix(false);
    flight.run_until(12000);
    flight.simulator.go().platform().link().clear();
    flight.run_until(16000);

    REQUIRE_FALSE(flight.go().own.utc_valid);
    REQUIRE_FALSE(flight.go().own.fix_valid);
    CHECK(flight.reads("BRAVO GPS"));
    CHECK(flight.go().bravo == comms::BravoState::Live);
    CHECK(flight.relayed() >= 1);
    CHECK_FALSE(flight.go().transmit.on_air());
    CHECK(flight.go().alarm_level == traffic::Level::None);

    const std::vector<std::string> lines = go_nmea_sentences(flight);
    CHECK(has_pflaa_for(lines, "300002"));
    const std::string rmc = last_sentence(lines, "$GPRMC,");
    REQUIRE_FALSE(rmc.empty());
    CHECK(fields(rmc)[2] == "A");
    const std::string pflau = last_sentence(lines, "$PFLAU,");
    REQUIRE_FALSE(pflau.empty());
    CHECK(fields(pflau)[2] == "0");
    CHECK(fields(pflau)[3] == "2");

    flight.simulator.aboard().set_fix(false);
    flight.simulator.bravo_platform().gnss().answers = false;
    flight.simulator.bravo_platform().gnss().solution_period_ms = UINT32_MAX;
    flight.run_until(23000);
    flight.simulator.go().platform().link().clear();
    flight.run_until(26000);
    CHECK_FALSE(flight.go().own.fix_valid);
    CHECK_FALSE(flight.go().own.utc_valid);
    CHECK_FALSE(flight.go().peer_own.fresh(flight.now_ms));
    const std::vector<std::string> gone = go_nmea_sentences(flight);
    CHECK_FALSE(has_pflaa_for(gone, "300002"));
    const std::string gone_pflau = last_sentence(gone, "$PFLAU,");
    REQUIRE_FALSE(gone_pflau.empty());
    CHECK(fields(gone_pflau)[3] == "0");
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
    flight.simulator.go().platform().link().raise_link(1);
    flight.run_until(10000);
    flight.simulator.world().set_fix(false);
    flight.run_until(16000);
    REQUIRE(flight.reads("BRAVO GPS"));
    flight.simulator.world().set_fix(true);
    flight.run_until(18000);
    flight.simulator.go().platform().link().clear();
    flight.run_until(21000);
    CHECK(flight.go().own.fix_valid);
    CHECK_FALSE(flight.reads("BRAVO GPS"));
    const std::vector<std::string> recovered = go_nmea_sentences(flight);
    CHECK(has_pflaa_for(recovered, "300002"));
    const std::string rmc = last_sentence(recovered, "$GPRMC,");
    REQUIRE_FALSE(rmc.empty());
    CHECK(fields(rmc)[2] == "A");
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

TEST_CASE("bravo position: a Go without UTC paired with an older Bravo without UTC stays untimed") {
    PairedProducts pair;
    pair.pair_and_store();
    REQUIRE(pair.go_pinned());
    pair.go.long_touch();

    comms::PeerHealth health{};
    health.boot_epoch = 1;
    health.listening = true;
    health.utc_valid = true;
    health.utc_source = comms::UtcSource::Own;
    health.export_reference = comms::ExportReference::Own;
    health.paired = true;
    health.gnss_stage = gnss::Stage::Fixed;
    health.satellites = 8;
    comms::BravoPosition pos{};
    pos.latitude_1e7 = 485000000;
    pos.longitude_1e7 = 85000000;
    pos.age_ms = 200;
    pos.altitude_m = 1000;
    health.position = pos;

    uint8_t bytes[comms::kPeerPayloadFloorBytes];
    const int written = comms::write_health(health, bytes, sizeof(bytes));
    REQUIRE(written > 0);
    events::RxFrame frame{};
    frame.endpoint = events::Endpoint::Peer;
    frame.bytes = static_cast<uint16_t>(written);
    std::memcpy(frame.data.data(), bytes, static_cast<size_t>(written));
    pair.go.product.bus().peer_rx.push(frame);
    for (int step = 0; step < 30; step++) {
        pair.now_ms += 50;
        pair.go.platform.clock().set_milliseconds(pair.now_ms);
        pair.go.product.run_pass(pair.now_ms);
    }

    REQUIRE_FALSE(pair.go.state().own.utc_valid);
    CHECK(pair.go.state().bravo == comms::BravoState::Untimed);
    CHECK(reads_glass(pair.go.product.screen().framebuffer(), "BRAVO GPS"));
    CHECK_FALSE(go::marks_bravo_live(pair.go.product.screen().framebuffer()));
    CHECK_FALSE(go::corner_reads(pair.go.product.screen().framebuffer(), "BRAVO"));
    CHECK_FALSE(go::corner_reads(pair.go.product.screen().framebuffer(), "BRAVO", false));
}

TEST_CASE("bravo position: health carries Bravo's fix, and a half position is refused whole") {
    comms::PeerHealth health{};
    health.boot_epoch = 7;
    health.listening = true;
    health.utc_valid = true;
    health.utc_source = comms::UtcSource::Own;
    comms::BravoPosition position{};
    position.latitude_1e7 = -485000000;
    position.longitude_1e7 = 85000000;
    position.age_ms = 400;
    position.altitude_m = 1047;
    position.altitude_msl_m = 998;
    position.speed_q = 185;
    position.track_c9 = 128;
    position.utc_s = 1798800123u;
    position.hdop_e2 = 120;
    position.vdop_e2 = 180;
    position.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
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
    CHECK(read.value().position->altitude_msl_m == 998);
    CHECK(read.value().position->speed_q == 185);
    CHECK(read.value().position->track_c9 == 128);
    CHECK(read.value().position->utc_s == 1798800123u);
    CHECK(read.value().position->hdop_e2 == 120);
    CHECK(read.value().position->vdop_e2 == 180);
    CHECK(read.value().position->flight_state ==
          static_cast<uint8_t>(flight::FlightState::Airborne));

    health.utc_source = comms::UtcSource::Go;
    const int looped = comms::write_health(health, frame, sizeof(frame));
    REQUIRE(looped > 0);
    CHECK(comms::read_health(ConstByteSpan(frame, static_cast<size_t>(looped))).status() ==
          Status::Invalid);

    health.utc_source = comms::UtcSource::Own;
    health.position->speed_q.reset();
    health.position->altitude_m.reset();
    health.position->altitude_msl_m.reset();
    health.position->utc_s.reset();
    health.position->hdop_e2.reset();
    health.position->vdop_e2.reset();
    health.position->flight_state.reset();
    const int narrower = comms::write_health(health, frame, sizeof(frame));
    const Result<comms::PeerHealth> plain =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(narrower)));
    REQUIRE(plain.ok());
    CHECK_FALSE(plain.value().position->speed_q);
    CHECK_FALSE(plain.value().position->altitude_m);
    CHECK_FALSE(plain.value().position->altitude_msl_m);
    CHECK_FALSE(plain.value().position->utc_s);
    CHECK_FALSE(plain.value().position->hdop_e2);
    CHECK_FALSE(plain.value().position->vdop_e2);
    CHECK_FALSE(plain.value().position->flight_state);
}

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>

#include "core/comms/peer.h"
#include "core/flight/state.h"
#include "core/settings/address.h"
#include "core/util/cbor.h"
#include "doctest/doctest.h"
#include "protocols/adsl/packet.h"
#include "test/support/config_frame.h"
#include "test/support/registry_frames.h"

using namespace skyblip;

namespace {

std::string claim_text(const comms::PeerClaim& claim) {
    uint8_t frame[comms::kPeerClaimWidestBytes];
    const int bytes = comms::write_peer_claim(claim, frame, sizeof(frame));
    REQUIRE(bytes > 0);
    return link_text(std::string(reinterpret_cast<const char*>(frame), static_cast<size_t>(bytes)));
}

}

TEST_CASE("peer frames: a Go with no fix and no UTC claims only what it holds, and a quiet call") {
    comms::PeerClaim claim{};
    claim.boot_epoch = 7;
    CHECK(claim_text(claim) ==
          "{\"command\":\"peer_claim\",\"boot_epoch\":7,\"paired\":false,\"alarm\":\"off\","
          "\"announcing\":\"none\",\"announcement\":0,\"undismissed\":\"none\"}");
}

TEST_CASE("peer frames: a Go's peer_claim carries each own-ship field with its age") {
    comms::PeerClaim claim{};
    claim.boot_epoch = 7;
    claim.utc_valid = true;
    claim.at_s = 1785628800;
    claim.phase_valid = true;
    claim.into_ms = 250;
    claim.fix_valid = true;
    claim.latitude_1e7 = 485000000;
    claim.longitude_1e7 = -85000000;
    claim.altitude_hae_mm = 1250000;
    claim.fix_age_ms = 200;
    claim.altitude_hae_valid = true;
    claim.altitude_hae_age_ms = 200;
    claim.pressure_altitude_valid = true;
    claim.pressure_altitude_mm = 1100000;
    claim.pressure_altitude_age_ms = 80;
    claim.aircraft_address = 0x3C6586;
    claim.alarm = 3;
    claim.call = annunciation::Call{traffic::Level::Advisory, traffic::Level::Advisory, 12};
    claim.paired = true;
    CHECK(claim_text(claim) ==
          "{\"command\":\"peer_claim\",\"boot_epoch\":7,\"at_s\":1785628800,\"into_ms\":250,"
          "\"latitude_1e7\":485000000,\"longitude_1e7\":-85000000,\"position_age_ms\":200,"
          "\"altitude_hae_mm\":1250000,\"altitude_hae_age_ms\":200,"
          "\"pressure_altitude_mm\":1100000,\"pressure_altitude_age_ms\":80,"
          "\"aircraft_address\":3958150,\"paired\":true,\"alarm\":\"loud\","
          "\"announcing\":\"advisory\",\"announcement\":12,\"undismissed\":\"advisory\"}");
}

TEST_CASE("peer frames: a claim that will not fit its buffer is refused whole") {
    comms::PeerClaim claim{};
    claim.aircraft_address = 0x3C6586;
    uint8_t frame[8];
    CHECK(comms::write_peer_claim(claim, frame, sizeof(frame)) == 0);
}

TEST_CASE("peer frames: a health frame says whether Bravo holds an aircraft address") {
    const std::string frame = complete_registry_frame(
        "{\"command\":\"health\",\"protocol_version\":2,\"boot_epoch\":9,\"listening\":true,"
        "\"utc_valid\":true,\"aircraft_address_set\":true,"
        "\"export_reference\":\"own\",\"paired\":true,\"charging\":false,"
        "\"power_level\":\"normal\"}");
    const ConstByteSpan bytes(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
    REQUIRE(comms::peer_command(bytes).value() == link::Command::Health);
    const Result<comms::PeerHealth> health = comms::read_health(bytes);
    REQUIRE(health.ok());
    CHECK(health.value().boot_epoch == 9);
    CHECK(health.value().aircraft_address_set);
    CHECK(health.value().listening);
    CHECK(health.value().utc_valid);
}

TEST_CASE("peer frames: a health frame says what Bravo places its exports on, and needs it") {
    const std::string head =
        "{\"command\":\"health\",\"protocol_version\":2,\"boot_epoch\":9,\"listening\":true,"
        "\"utc_valid\":true,\"aircraft_address_set\":true";
    const std::string tail = "\"paired\":true,\"charging\":false,\"power_level\":\"normal\"}";
    for (const auto& [name, reference] : {std::pair{"go", comms::ExportReference::Go},
                                          std::pair{"own", comms::ExportReference::Own},
                                          std::pair{"none", comms::ExportReference::None}}) {
        CAPTURE(name);
        const std::string frame =
            complete_registry_frame(head + ",\"export_reference\":\"" + name + "\"," + tail);
        const Result<comms::PeerHealth> health = comms::read_health(
            ConstByteSpan(reinterpret_cast<const uint8_t*>(frame.data()), frame.size()));
        REQUIRE(health.ok());
        CHECK(health.value().export_reference == reference);
    }
    uint8_t bare[128];
    const int bytes = simulator::link_text::frame_from_text((head + "," + tail).c_str(), bare,
                                                            static_cast<int>(sizeof(bare)));
    REQUIRE(bytes > 0);
    CHECK(comms::read_health(ConstByteSpan(bare, static_cast<size_t>(bytes))).status() ==
          Status::Invalid);
}

TEST_CASE("peer frames: an observation or a torn frame is no health") {
    const std::string observation = complete_registry_frame(
        "{\"command\":\"observation\",\"address\":4479337,\"boot_epoch\":9,\"sequence\":0,"
        "\"at_s\":1785628800}");
    CHECK_FALSE(
        comms::read_health(
            ConstByteSpan(reinterpret_cast<const uint8_t*>(observation.data()), observation.size()))
            .ok());
    const uint8_t torn[] = {0xA2, 0x00};
    CHECK_FALSE(comms::peer_command(ConstByteSpan(torn, sizeof(torn))).ok());
    CHECK_FALSE(comms::read_health(ConstByteSpan(torn, sizeof(torn))).ok());
}

TEST_CASE("peer frames: a health frame of an unknown or missing protocol version is refused") {
    for (const char* version : {"1", "99"}) {
        CAPTURE(version);
        const std::string other = complete_registry_frame(
            std::string("{\"command\":\"health\",\"protocol_version\":") + version +
            ",\"boot_epoch\":9,\"listening\":true,\"utc_valid\":true,"
            "\"aircraft_address_set\":true,\"export_reference\":\"own\",\"paired\":true,"
            "\"charging\":false,\"power_level\":\"normal\"}");
        CHECK(comms::read_health(
                  ConstByteSpan(reinterpret_cast<const uint8_t*>(other.data()), other.size()))
                  .status() == Status::Unsupported);
    }

    uint8_t frame[64];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, link::Command::Health);
    writer.add_unsigned(link::health_key::kBootEpoch, 9);
    writer.add_boolean(link::health_key::kAircraftAddressSet, false);
    const int bytes = writer.finish();
    REQUIRE(bytes > 0);
    CHECK(comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes))).status() ==
          Status::Invalid);
}

namespace {

ConstByteSpan bytes_of(const std::string& frame) {
    return ConstByteSpan(reinterpret_cast<const uint8_t*>(frame.data()), frame.size());
}

std::string claim_frame(const std::string& fields) {
    return complete_registry_frame("{\"command\":\"peer_claim\",\"boot_epoch\":7," + fields +
                                   "\"paired\":true,\"alarm\":\"loud\",\"announcing\":\"none\","
                                   "\"announcement\":0,\"undismissed\":\"none\"}");
}

}

TEST_CASE("peer frames: Bravo reads back every field of the claim the Go writes" *
          doctest::test_suite("main")) {
    comms::PeerClaim written{};
    written.boot_epoch = 7;
    written.utc_valid = true;
    written.at_s = 1785628800;
    written.phase_valid = true;
    written.into_ms = 250;
    written.fix_valid = true;
    written.latitude_1e7 = 485000000;
    written.longitude_1e7 = -85000000;
    written.altitude_hae_mm = 1250000;
    written.fix_age_ms = 200;
    written.altitude_hae_valid = true;
    written.altitude_hae_age_ms = 5000;
    written.pressure_altitude_valid = true;
    written.pressure_altitude_mm = -1100000;
    written.pressure_altitude_age_ms = 80;
    written.aircraft_address = 0x3C6586;
    written.alarm = 2;
    written.call = annunciation::Call{traffic::Level::Advisory, traffic::Level::None, 4294967295u};
    written.paired = true;
    uint8_t frame[comms::kPeerClaimWidestBytes];
    const int bytes = comms::write_peer_claim(written, frame, sizeof(frame));
    REQUIRE(bytes > 0);
    const Result<comms::PeerClaim> read =
        comms::read_peer_claim(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    const comms::PeerClaim& claim = read.value();
    CHECK(claim.boot_epoch == 7);
    CHECK(claim.utc_valid);
    CHECK(claim.at_s == 1785628800);
    CHECK(claim.phase_valid);
    CHECK(claim.into_ms == 250);
    CHECK(claim.fix_valid);
    CHECK(claim.latitude_1e7 == 485000000);
    CHECK(claim.longitude_1e7 == -85000000);
    CHECK(claim.altitude_hae_mm == 1250000);
    CHECK(claim.fix_age_ms == 200);
    CHECK(claim.altitude_hae_valid);
    CHECK(claim.altitude_hae_age_ms == 5000);
    CHECK(claim.pressure_altitude_valid);
    CHECK(claim.pressure_altitude_mm == -1100000);
    CHECK(claim.pressure_altitude_age_ms == 80);
    CHECK(claim.aircraft_address == 0x3C6586u);
    CHECK(claim.alarm == 2);
    CHECK(claim.call.announcing == traffic::Level::Advisory);
    CHECK(claim.call.undismissed == traffic::Level::None);
    CHECK(claim.call.announcement == 4294967295u);
    CHECK(claim.paired);
}

TEST_CASE("peer frames: a claim with half a field or a value out of range is refused") {
    CHECK(comms::read_peer_claim(bytes_of(claim_frame("\"latitude_1e7\":485000000,"))).status() ==
          Status::Invalid);
    CHECK(comms::read_peer_claim(bytes_of(claim_frame("\"altitude_hae_mm\":500000,"))).status() ==
          Status::Invalid);
    CHECK(comms::read_peer_claim(bytes_of(claim_frame("\"pressure_altitude_mm\":500000,")))
              .status() == Status::Invalid);
    CHECK(comms::read_peer_claim(bytes_of(claim_frame("\"into_ms\":250,"))).status() ==
          Status::Invalid);
    CHECK(comms::read_peer_claim(bytes_of(claim_frame("\"at_s\":1785628800,\"into_ms\":1000,")))
              .status() == Status::OutOfRange);
    CHECK(comms::read_peer_claim(
              bytes_of(claim_frame("\"latitude_1e7\":900000001,\"longitude_1e7\":85000000,"
                                   "\"position_age_ms\":200,\"altitude_hae_mm\":0,"
                                   "\"altitude_hae_age_ms\":200,")))
              .status() == Status::OutOfRange);
    CHECK(
        comms::read_peer_claim(bytes_of(claim_frame("\"aircraft_address\":16777216,"))).status() ==
        Status::OutOfRange);
    CHECK(comms::read_peer_claim(
              bytes_of(complete_registry_frame(
                  "{\"command\":\"health\",\"protocol_version\":2,"
                  "\"boot_epoch\":9,\"listening\":true,\"utc_valid\":true,"
                  "\"aircraft_address_set\":true,"
                  "\"export_reference\":\"own\",\"paired\":true,\"charging\":false,"
                  "\"power_level\":\"normal\"}")))
              .status() == Status::Invalid);

    CHECK(comms::read_peer_claim(bytes_of(claim_frame(""))).status() == Status::Ok);
}

TEST_CASE(
    "peer frames: a claim without the alarm and the call, or with a level past one, is refused") {
    constexpr uint32_t kRetiredAlarmRequested = 12;
    uint8_t frame[64];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, link::Command::PeerClaim);
    writer.add_unsigned(link::peer_claim_key::kBootEpoch, 7);
    writer.add_boolean(kRetiredAlarmRequested, true);
    writer.add_boolean(link::peer_claim_key::kPaired, true);
    const int bytes = writer.finish();
    REQUIRE(bytes > 0);
    CHECK(comms::read_peer_claim(ConstByteSpan(frame, static_cast<size_t>(bytes))).status() ==
          Status::Invalid);

    const auto claim_with = [](uint32_t alarm, uint32_t announcing, uint32_t undismissed) {
        uint8_t out[64];
        cbor::Writer with(out, sizeof(out));
        with.add_code(link::kCommandKey, link::Command::PeerClaim);
        with.add_unsigned(link::peer_claim_key::kBootEpoch, 7);
        with.add_boolean(link::peer_claim_key::kPaired, true);
        with.add_unsigned(link::peer_claim_key::kAlarm, alarm);
        with.add_unsigned(link::peer_claim_key::kAnnouncing, announcing);
        with.add_unsigned(link::peer_claim_key::kAnnouncement, 0);
        with.add_unsigned(link::peer_claim_key::kUndismissed, undismissed);
        const int written = with.finish();
        REQUIRE(written > 0);
        return comms::read_peer_claim(ConstByteSpan(out, static_cast<size_t>(written))).status();
    };
    CHECK(claim_with(3, 1, 1) == Status::Ok);
    CHECK(claim_with(4, 1, 1) == Status::OutOfRange);
    CHECK(claim_with(3, 2, 1) == Status::Invalid);
    CHECK(claim_with(3, 1, 2) == Status::Invalid);
}

TEST_CASE("peer frames: Bravo's health carries its state, and no last_sequence before the first") {
    comms::PeerHealth health{};
    health.boot_epoch = 9;
    health.listening = true;
    health.utc_valid = false;
    health.export_reference = comms::ExportReference::Go;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    int bytes = comms::write_health(health, frame, sizeof(frame));
    REQUIRE(bytes > 0);
    CHECK(
        link_text(std::string(reinterpret_cast<const char*>(frame), static_cast<size_t>(bytes))) ==
        "{\"command\":\"health\",\"protocol_version\":2,\"boot_epoch\":9,\"listening\":true,"
        "\"utc_valid\":false,\"aircraft_address_set\":false,"
        "\"export_reference\":\"go\",\"paired\":false,\"charging\":false,"
        "\"power_level\":\"unknown\"}");

    health.last_sequence_valid = true;
    health.last_sequence = 41;
    health.aircraft_address_set = true;
    bytes = comms::write_health(health, frame, sizeof(frame));
    const Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(read.value().boot_epoch == 9);
    CHECK(read.value().aircraft_address_set);
    CHECK_FALSE(read.value().paired);
    CHECK_FALSE(read.value().dismissed_announcement.has_value());
}

TEST_CASE("peer frames: Bravo's health names the call its press dismissed") {
    comms::PeerHealth health{};
    health.boot_epoch = 9;
    health.dismissed_announcement = 4294967295u;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    const int bytes = comms::write_health(health, frame, sizeof(frame));
    REQUIRE(bytes > 0);
    CHECK(link_text(std::string(reinterpret_cast<const char*>(frame), static_cast<size_t>(bytes)))
              .find("\"dismissed_announcement\":4294967295") != std::string::npos);
    const Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(read.value().dismissed_announcement == std::optional<uint32_t>(4294967295u));
}

TEST_CASE("peer frames: Bravo's health names the transponder it takes for the aircraft's own") {
    comms::PeerHealth health{};
    health.boot_epoch = 9;
    comms::OwnTransponderHeard heard{};
    heard.address = 0x3A4B5C;
    std::strcpy(heard.callsign, "FJABC");
    heard.aircraft_category = 4;
    health.own_transponder = heard;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    int bytes = comms::write_health(health, frame, sizeof(frame));
    Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    REQUIRE(read.value().own_transponder.has_value());
    CHECK(read.value().own_transponder->address == 0x3A4B5Cu);
    CHECK(std::string(read.value().own_transponder->callsign) == "FJABC");
    CHECK(read.value().own_transponder->aircraft_category == 4);

    heard.callsign[0] = 0;
    heard.aircraft_category = 0;
    health.own_transponder = heard;
    bytes = comms::write_health(health, frame, sizeof(frame));
    read = comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    REQUIRE(read.value().own_transponder.has_value());
    CHECK(read.value().own_transponder->callsign[0] == 0);

    health.own_transponder.reset();
    bytes = comms::write_health(health, frame, sizeof(frame));
    read = comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK_FALSE(read.value().own_transponder.has_value());
}

TEST_CASE("peer frames: a transponder's callsign or category without its address is refused") {
    const auto health_with = [](const std::string& fields) {
        const std::string frame = complete_registry_frame(
            "{\"command\":\"health\",\"protocol_version\":2,\"boot_epoch\":9,\"listening\":true,"
            "\"utc_valid\":true,\"aircraft_address_set\":false,"
            "\"export_reference\":\"own\",\"paired\":true,\"charging\":false,"
            "\"power_level\":\"normal\"," +
            fields + "}");
        return comms::read_health(bytes_of(frame)).status();
    };
    CHECK(health_with("\"own_transponder\":3820380") == Status::Ok);
    CHECK(health_with("\"own_transponder_callsign\":\"FJABC\"") == Status::Invalid);
    CHECK(health_with("\"own_transponder_category\":4") == Status::Invalid);
    CHECK(health_with("\"own_transponder\":16777216") == Status::Invalid);
    CHECK(health_with("\"own_transponder\":0") == Status::Invalid);
}

TEST_CASE("peer frames: a health frame without paired is refused") {
    uint8_t frame[64];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, link::Command::Health);
    writer.add_unsigned(link::health_key::kProtocolVersion, 2);
    writer.add_unsigned(link::health_key::kBootEpoch, 9);
    writer.add_boolean(link::health_key::kListening, true);
    writer.add_boolean(link::health_key::kUtcValid, true);
    writer.add_boolean(link::health_key::kAircraftAddressSet, false);
    writer.add_unsigned(link::health_key::kExportReference, 2);
    const int bytes = writer.finish();
    REQUIRE(bytes > 0);
    CHECK(comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes))).status() ==
          Status::Invalid);
}

TEST_CASE("peer frames: a claim's position and height are read apart, each with its own age") {
    const Result<comms::PeerClaim> position_only = comms::read_peer_claim(
        bytes_of(claim_frame("\"latitude_1e7\":485000000,\"longitude_1e7\":85000000,"
                             "\"position_age_ms\":100,")));
    REQUIRE(position_only.ok());
    CHECK(position_only.value().fix_valid);
    CHECK(position_only.value().fix_age_ms == 100);
    CHECK_FALSE(position_only.value().altitude_hae_valid);

    const Result<comms::PeerClaim> both = comms::read_peer_claim(
        bytes_of(claim_frame("\"latitude_1e7\":485000000,\"longitude_1e7\":85000000,"
                             "\"position_age_ms\":100,\"altitude_hae_mm\":550000,"
                             "\"altitude_hae_age_ms\":5000,")));
    REQUIRE(both.ok());
    CHECK(both.value().fix_age_ms == 100);
    CHECK(both.value().altitude_hae_valid);
    CHECK(both.value().altitude_hae_age_ms == 5000);
}

namespace {

Status health_without(uint32_t missing_key) {
    uint8_t frame[64];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, link::Command::Health);
    writer.add_unsigned(link::health_key::kProtocolVersion, 2);
    writer.add_unsigned(link::health_key::kBootEpoch, 9);
    if (missing_key != link::health_key::kListening)
        writer.add_boolean(link::health_key::kListening, true);
    if (missing_key != link::health_key::kUtcValid)
        writer.add_boolean(link::health_key::kUtcValid, true);
    writer.add_boolean(link::health_key::kAircraftAddressSet, false);
    writer.add_unsigned(link::health_key::kExportReference, 2);
    writer.add_boolean(link::health_key::kPaired, true);
    const int bytes = writer.finish();
    REQUIRE(bytes > 0);
    return comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes))).status();
}

}

TEST_CASE("peer frames: a health frame that does not say whether Bravo listens is refused") {
    CHECK(health_without(0) == Status::Ok);
    CHECK(health_without(link::health_key::kListening) == Status::Invalid);
}

TEST_CASE("peer frames: a health frame that does not say whether Bravo holds UTC is refused") {
    CHECK(health_without(link::health_key::kUtcValid) == Status::Invalid);
}

TEST_CASE("peer frames: a key a newer Bravo adds is skipped, not a reason to refuse") {
    uint8_t frame[64];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, link::Command::Observation);
    writer.add_unsigned(link::observation_key::kAddress, 0x4459A9);
    writer.add_unsigned(link::observation_key::kBootEpoch, 9);
    writer.add_unsigned(link::observation_key::kSequence, 0);
    writer.add_unsigned(link::observation_key::kAtS, 1785628800);
    writer.add_unsigned(40, 7);
    const int bytes = writer.finish();
    REQUIRE(bytes > 0);
    const Result<comms::PeerObservation> read =
        comms::read_observation(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(read.value().observation.address == 0x4459A9);
}

TEST_CASE("peer frames: Bravo's health carries its firmware, its cell and its receiver's rate" *
          doctest::test_suite("main")) {
    comms::PeerHealth health{};
    health.listening = true;
    std::strcpy(health.firmware, "0.4.1+1702");
    health.battery_percent = 37;
    health.power_level = power::PowerLevel::Low;
    health.frame_rate_hz = 412;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    const int bytes = comms::write_health(health, frame, sizeof(frame));
    const Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(std::string(read.value().firmware) == "0.4.1+1702");
    CHECK(read.value().battery_percent == std::optional<uint8_t>(37));
    CHECK_FALSE(read.value().charging);
    CHECK(read.value().power_level == power::PowerLevel::Low);
    CHECK(read.value().frame_rate_hz == std::optional<uint32_t>(412));
}

TEST_CASE("peer frames: Bravo's health says its charge ended, and an older Bravo's says nothing") {
    comms::PeerHealth health{};
    health.charged = true;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    int bytes = comms::write_health(health, frame, sizeof(frame));
    Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(read.value().charged);
    CHECK_FALSE(read.value().charging);

    health.charged = false;
    bytes = comms::write_health(health, frame, sizeof(frame));
    read = comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK_FALSE(read.value().charged);
}

TEST_CASE(
    "peer frames: Bravo's health carries its receiver's stage, and its satellites once fixed") {
    comms::PeerHealth health{};
    health.gnss_stage = gnss::Stage::Fixed;
    health.satellites = 9;
    uint8_t frame[comms::kPeerPayloadFloorBytes];
    const int bytes = comms::write_health(health, frame, sizeof(frame));
    const Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(read.value().gnss_stage == std::optional<gnss::Stage>(gnss::Stage::Fixed));
    CHECK(read.value().satellites == std::optional<uint8_t>(9));
}

TEST_CASE("peer frames: a satellite count without a fixed stage, or past 255, is refused") {
    const auto health_with = [](const std::string& fields) {
        const std::string frame = complete_registry_frame(
            "{\"command\":\"health\",\"protocol_version\":2,\"boot_epoch\":9,\"listening\":true,"
            "\"utc_valid\":true,\"aircraft_address_set\":false,"
            "\"export_reference\":\"own\",\"paired\":true,\"charging\":false,"
            "\"power_level\":\"normal\"," +
            fields + "}");
        return comms::read_health(bytes_of(frame)).status();
    };
    CHECK(health_with("\"gnss_stage\":\"blind\"") == Status::Ok);
    CHECK(health_with("\"gnss_stage\":\"fixed\",\"satellites\":255") == Status::Ok);
    CHECK(health_with("\"gnss_stage\":\"fixed\",\"satellites\":256") == Status::Invalid);
    CHECK(health_with("\"gnss_stage\":\"solving\",\"satellites\":4") == Status::Invalid);
    CHECK(health_with("\"satellites\":4") == Status::Invalid);
}

TEST_CASE("peer frames: a Bravo from before its status keys reads as no reading, not a refusal") {
    REQUIRE(health_without(0) == Status::Ok);
    uint8_t frame[64];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, link::Command::Health);
    writer.add_unsigned(link::health_key::kProtocolVersion, 2);
    writer.add_unsigned(link::health_key::kBootEpoch, 9);
    writer.add_boolean(link::health_key::kListening, true);
    writer.add_boolean(link::health_key::kUtcValid, true);
    writer.add_boolean(link::health_key::kAircraftAddressSet, false);
    writer.add_unsigned(link::health_key::kExportReference, 2);
    writer.add_boolean(link::health_key::kPaired, true);
    const int bytes = writer.finish();
    const Result<comms::PeerHealth> read =
        comms::read_health(ConstByteSpan(frame, static_cast<size_t>(bytes)));
    REQUIRE(read.ok());
    CHECK(read.value().firmware[0] == 0);
    CHECK_FALSE(read.value().battery_percent.has_value());
    CHECK(read.value().power_level == power::PowerLevel::Unknown);
    CHECK_FALSE(read.value().frame_rate_hz.has_value());
    CHECK_FALSE(read.value().gnss_stage.has_value());
    CHECK_FALSE(read.value().satellites.has_value());
}

TEST_CASE("peer frames: a health frame with a charge past 100 or an unknown level is refused") {
    const auto health_with = [](const std::string& fields) {
        const std::string frame = complete_registry_frame(
            "{\"command\":\"health\",\"protocol_version\":2,\"boot_epoch\":9,\"listening\":true,"
            "\"utc_valid\":true,\"aircraft_address_set\":false,"
            "\"export_reference\":\"own\",\"paired\":true,\"charging\":false,"
            "\"power_level\":\"normal\"," +
            fields + "}");
        return comms::read_health(bytes_of(frame)).status();
    };
    CHECK(health_with("\"battery_percent\":100") == Status::Ok);
    CHECK(health_with("\"battery_percent\":101") == Status::Invalid);
    CHECK(health_with("\"firmware\":\"9.99.99+999999\"") == Status::Invalid);
}

TEST_CASE("peer frames: power_off round-trips on both peer_claim and health, and defaults false") {
    for (const bool power_off : {false, true}) {
        comms::PeerClaim claim{};
        claim.boot_epoch = 7;
        claim.paired = true;
        claim.power_off = power_off;
        uint8_t claim_bytes[comms::kPeerClaimWidestBytes];
        const int claim_len = comms::write_peer_claim(claim, claim_bytes, sizeof(claim_bytes));
        REQUIRE(claim_len > 0);
        const Result<comms::PeerClaim> claim_read =
            comms::read_peer_claim(ConstByteSpan(claim_bytes, static_cast<size_t>(claim_len)));
        REQUIRE(claim_read.ok());
        CHECK(claim_read.value().power_off == power_off);

        comms::PeerHealth health{};
        health.boot_epoch = 9;
        health.listening = true;
        health.utc_valid = true;
        health.paired = true;
        health.power_off = power_off;
        uint8_t health_bytes[comms::kPeerPayloadFloorBytes];
        const int health_len = comms::write_health(health, health_bytes, sizeof(health_bytes));
        REQUIRE(health_len > 0);
        const Result<comms::PeerHealth> health_read =
            comms::read_health(ConstByteSpan(health_bytes, static_cast<size_t>(health_len)));
        REQUIRE(health_read.ok());
        CHECK(health_read.value().power_off == power_off);
    }

    uint8_t bad_claim[64];
    cbor::Writer bad_writer(bad_claim, sizeof(bad_claim));
    bad_writer.add_code(link::kCommandKey, link::Command::PeerClaim);
    bad_writer.add_unsigned(link::peer_claim_key::kBootEpoch, 7);
    bad_writer.add_boolean(link::peer_claim_key::kPaired, true);
    bad_writer.add_unsigned(link::peer_claim_key::kAlarm, 3);
    bad_writer.add_unsigned(link::peer_claim_key::kAnnouncing, 0);
    bad_writer.add_unsigned(link::peer_claim_key::kAnnouncement, 0);
    bad_writer.add_unsigned(link::peer_claim_key::kUndismissed, 0);
    bad_writer.add_unsigned(link::peer_claim_key::kPowerOff, 1);
    const int bad_len = bad_writer.finish();
    REQUIRE(bad_len > 0);
    CHECK(comms::read_peer_claim(ConstByteSpan(bad_claim, static_cast<size_t>(bad_len))).status() ==
          Status::Invalid);

    uint8_t bad_health[64];
    cbor::Writer bad_health_writer(bad_health, sizeof(bad_health));
    bad_health_writer.add_code(link::kCommandKey, link::Command::Health);
    bad_health_writer.add_unsigned(link::health_key::kProtocolVersion, comms::kPeerProtocolVersion);
    bad_health_writer.add_unsigned(link::health_key::kBootEpoch, 9);
    bad_health_writer.add_boolean(link::health_key::kListening, true);
    bad_health_writer.add_boolean(link::health_key::kUtcValid, true);
    bad_health_writer.add_boolean(link::health_key::kAircraftAddressSet, false);
    bad_health_writer.add_code(link::health_key::kExportReference, comms::ExportReference::Own);
    bad_health_writer.add_boolean(link::health_key::kPaired, true);
    bad_health_writer.add_unsigned(link::health_key::kPowerOff, 1);
    const int bad_health_len = bad_health_writer.finish();
    REQUIRE(bad_health_len > 0);
    CHECK(comms::read_health(ConstByteSpan(bad_health, static_cast<size_t>(bad_health_len)))
              .status() == Status::Invalid);
}

TEST_CASE("peer frames: backlight_permille round-trips inside 0..1000 and is refused past 1000") {
    for (uint16_t permille :
         {uint16_t{0}, uint16_t{2}, uint16_t{6}, uint16_t{20}, uint16_t{1000}}) {
        comms::PeerClaim claim{};
        claim.boot_epoch = 7;
        claim.paired = true;
        claim.backlight_permille = permille;
        uint8_t frame[comms::kPeerClaimWidestBytes];
        const int len = comms::write_peer_claim(claim, frame, sizeof(frame));
        REQUIRE(len > 0);
        const Result<comms::PeerClaim> read =
            comms::read_peer_claim(ConstByteSpan(frame, static_cast<size_t>(len)));
        REQUIRE(read.ok());
        CHECK(read.value().backlight_permille == permille);
    }

    uint8_t over[64];
    cbor::Writer writer(over, sizeof(over));
    writer.add_code(link::kCommandKey, link::Command::PeerClaim);
    writer.add_unsigned(link::peer_claim_key::kBootEpoch, 7);
    writer.add_boolean(link::peer_claim_key::kPaired, true);
    writer.add_unsigned(link::peer_claim_key::kAlarm, 3);
    writer.add_unsigned(link::peer_claim_key::kAnnouncing, 0);
    writer.add_unsigned(link::peer_claim_key::kAnnouncement, 0);
    writer.add_unsigned(link::peer_claim_key::kUndismissed, 0);
    writer.add_unsigned(link::peer_claim_key::kBacklightPermille, 1001);
    const int len = writer.finish();
    REQUIRE(len > 0);
    CHECK(comms::read_peer_claim(ConstByteSpan(over, static_cast<size_t>(len))).status() ==
          Status::OutOfRange);
}

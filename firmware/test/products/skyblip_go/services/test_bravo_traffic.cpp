#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "core/annunciation/annunciator.h"
#include "core/flight/log_record.h"
#include "core/gnss/first_fix.h"
#include "core/settings/address.h"
#include "core/traffic/range.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/nearby.h"
#include "products/skyblip_go/pages/self_test.h"
#include "test/support/bravo_flight.h"
#include "test/support/glass_text.h"
#include "test/support/log_event_read.h"
#include "test/support/nmea_stream.h"
#include "test/support/paired_products.h"
#include "test/support/radar_rig.h"
#include "test/support/tango.h"

using namespace skyblip;

namespace {

std::vector<flight::LogEvent> bravo_records(Rig& rig) {
    std::vector<flight::LogEvent> out;
    for (const flight::LogEvent& event : flight::flight_events(rig.platform.log_flash()))
        if (event.kind == flight::LogKind::Bravo) out.push_back(event);
    return out;
}

bool unit_reads(const ui::Canvas& glass, int x_end, int y, const char* value, const char* unit) {
    const int unit_x = x_end - static_cast<int>(std::strlen(unit)) * ui::kCellWidth;
    const int value_x = unit_x - 1 - static_cast<int>(std::strlen(value)) * go::kNearbyCellWidth;
    return reads_at(glass, unit_x, y + 7, unit, 1) &&
           reads_at(glass, value_x, y, value, go::kNearbyScale);
}

std::string last_pflaa(Rig& rig) {
    std::string found;
    for (const std::string& sentence : sentences(rig))
        if (sentence.rfind("$PFLAA,", 0) == 0) found = sentence;
    return found;
}

}

TEST_CASE("bravo traffic: Bravo's target enters the table at the instants Bravo heard it") {
    Flight flight(
        {{edge_ms_of(2) + 500, level_target(2, 200, 1500,
                                            ",\"callsign\":\"DLH4AB\",\"callsign_heard_s\":" +
                                                std::to_string(utc_of(1)))}});
    flight.fly(4);

    const traffic::Target* target = flight.target();
    REQUIRE(target != nullptr);
    CHECK(target->observation.source == model::Source::Adsb);
    CHECK(target->observation.received.at_s == utc_of(2));
    CHECK(target->observation.at_ms == edge_ms_of(2) + 200);
    CHECK(std::string(flight.state().callsigns.find(adsl::kAddressTableIcao, kTarget)) == "DLH4AB");
    CHECK(flight.tango.service().unplaced() == 0);
}

TEST_CASE("bravo traffic: the phone hears Bravo's target in the Go's own $PFLAA, as Source 1" *
          doctest::test_suite("main")) {
    Flight flight(named_target_every_second(2, 6));
    flight.fly(5);

    const std::vector<std::string> values = fields(last_pflaa(flight.go()));
    REQUIRE(values.size() >= 14);
    CHECK(std::stoi(values[2]) > 1300);
    CHECK(std::stoi(values[2]) < 1700);
    CHECK(values[5] == "1");
    CHECK(values[6] == "4459A9!DLH4AB");
    CHECK(values[13] == "1");
}

TEST_CASE("bravo traffic: nearby lists Bravo's target under B, and the radar marks a live Bravo" *
          doctest::test_suite("main")) {
    Flight flight(named_target_every_second(2, 8));
    flight.fly(3);
    CHECK(flight.state().bravo == comms::BravoState::Live);
    CHECK(go::marks_bravo_live(flight.glass()));

    flight.go().tap();
    REQUIRE(flight.go().product.screen().page() == go::Page::Nearby);
    flight.go().run(flight.tango.now_ms, flight.tango.now_ms + 1100);
    CHECK(flight.reads("B DLH4AB", go::kNearbyScale));
}

TEST_CASE("bravo traffic: nearby's Go and Bravo rows read their health and their own traffic") {
    Flight flight(named_target_every_second(2, 40), kLiveReceiver);
    flight.tango.bravo.health.status_fields =
        "\"battery_percent\":64,\"charging\":false,\"power_level\":\"normal\","
        "\"gnss_stage\":\"fixed\",\"satellites\":9";
    flight.fly(gnss::kFirstFixSettleMs / 1000 + 2);
    REQUIRE(flight.state().transmit.transmits());
    flight.go().tap();
    REQUIRE(flight.go().product.screen().page() == go::Page::Nearby);
    flight.go().run(flight.tango.now_ms, flight.tango.now_ms + 1100);

    constexpr int kBravoY = go::kNearbyUnitY + go::kNearbyLineHeight;
    CHECK(unit_reads(flight.glass(), go::kNearbyBatteryEnd, kBravoY, "64", "%"));
    CHECK(unit_reads(flight.glass(), go::kNearbySatellitesEnd, kBravoY, "9", "SAT"));
    CHECK(unit_reads(flight.glass(), go::kNearbyRelativeAltitudeEnd, kBravoY, "1", "TFC"));
    CHECK(unit_reads(flight.glass(), go::kNearbyRelativeAltitudeEnd, go::kNearbyUnitY, "0", "TFC"));
}

TEST_CASE("bravo traffic: nearby's Bravo row reads NO LINK and no cell once the link goes") {
    Flight flight(named_target_every_second(2, 40));
    flight.tango.bravo.health.status_fields =
        "\"battery_percent\":64,\"charging\":false,\"power_level\":\"normal\","
        "\"gnss_stage\":\"fixed\",\"satellites\":9";
    flight.fly(gnss::kFirstFixSettleMs / 1000 + 2);
    flight.go().tap();
    REQUIRE(flight.go().product.screen().page() == go::Page::Nearby);
    flight.go().run(flight.tango.now_ms, flight.tango.now_ms + 1100);

    constexpr int kBravoY = go::kNearbyUnitY + go::kNearbyLineHeight;
    CHECK(unit_reads(flight.glass(), go::kNearbyRelativeAltitudeEnd, kBravoY, "1", "TFC"));
    flight.tango.air.set_in_range(false);
    flight.tango.air.drop();
    flight.fly(6);
    REQUIRE(flight.state().bravo == comms::BravoState::LinkDown);
    CHECK(reads_at(flight.glass(), go::kNearbyRelativeAltitudeEnd - 7 * go::kNearbyCellWidth,
                   kBravoY, "NO LINK", go::kNearbyScale));
    CHECK(reads_at(flight.glass(), go::kNearbyBatteryEnd - 2 * go::kNearbyCellWidth, kBravoY, "--",
                   go::kNearbyScale));
}

TEST_CASE("bravo traffic: BRAVO LOG lists each frame Bravo forwards, under what Bravo runs") {
    Flight flight(named_target_every_second(2, 8));
    flight.tango.bravo.health.status_fields =
        "\"firmware\":\"0.4.1+1702\",\"battery_percent\":80,\"charging\":false,"
        "\"power_level\":\"normal\",\"frame_rate_hz\":412";
    flight.fly(3);
    flight.go().show(go::Page::BravoLog);
    flight.go().run(flight.tango.now_ms, flight.tango.now_ms + 1100);
    REQUIRE(flight.go().product.screen().page() == go::Page::BravoLog);
    CHECK(flight.reads("BRAVO 3F2A"));
    CHECK(flight.reads("LIVE"));
    CHECK(flight.reads("FW 0.4.1+1702"));
    CHECK(flight.reads("BAT 80%"));
    CHECK(flight.reads("1090 412/S"));
    CHECK(flight.reads("ADS-B"));
    CHECK(flight.reads("DLH4AB"));
}

TEST_CASE("bravo traffic: a quiet sky with Bravo's health coming keeps Bravo live, with no tone") {
    Flight flight;
    flight.fly(3);
    flight.tones.clear();
    flight.fly(17);
    CHECK(flight.state().bravo == comms::BravoState::Live);
    CHECK(go::marks_bravo_live(flight.glass()));
    CHECK(flight.tones.empty());
    CHECK(last_status(flight.go()).find("\"bravo\":\"live\"") != std::string::npos);
}

TEST_CASE("bravo traffic: a lost health says NO LINK reversed, with one tone, until it comes back" *
          doctest::test_suite("main")) {
    Flight flight;
    flight.fly(3);
    flight.tones.clear();
    flight.tango.air.set_in_range(false);
    flight.tango.air.drop();
    flight.fly(2);
    CHECK(flight.state().bravo == comms::BravoState::Live);

    flight.fly(4);
    CHECK(flight.state().bravo == comms::BravoState::LinkDown);
    CHECK(go::corner_reads(flight.glass(), "B", true));
    CHECK(go::corner_reads(flight.glass(), "NO LINK", false));
    CHECK_FALSE(go::marks_bravo_live(flight.glass()));
    CHECK(flight.tones == std::vector<uint16_t>{annunciation::kNoteC7Hz});
    CHECK(last_status(flight.go()).find("\"bravo\":\"link_down\"") != std::string::npos);

    flight.tango.air.set_in_range(true);
    flight.fly(5);
    CHECK(flight.state().bravo == comms::BravoState::Live);
    CHECK(go::marks_bravo_live(flight.glass()));
    CHECK(flight.tones.size() == 1);
    CHECK(last_status(flight.go()).find("\"bravo\":\"live\"") != std::string::npos);
}

TEST_CASE("bravo traffic: a deaf receiver and a Bravo without UTC are lost, and say which") {
    Flight flight;
    flight.fly(3);
    flight.tones.clear();
    flight.tango.bravo.health.listening = false;
    flight.fly(2);
    CHECK(flight.state().bravo == comms::BravoState::ReceiverDown);
    CHECK(go::corner_reads(flight.glass(), "RX DOWN", false));
    CHECK(last_status(flight.go()).find("\"bravo\":\"receiver_down\"") != std::string::npos);

    flight.tango.bravo.health.listening = true;
    flight.tango.bravo.health.utc_valid = false;
    flight.fly(2);
    CHECK(flight.state().bravo == comms::BravoState::NoUtc);
    CHECK(go::corner_reads(flight.glass(), "NO SIGNAL", false));
    CHECK(flight.tones.size() == 1);

    flight.go().show(go::Page::SelfTest);
    flight.go().run(flight.tango.now_ms, flight.tango.now_ms + 1100);
    CHECK(reads_in(flight.glass(), "BRAVO 3F2A", 0, go::kSelfTestFirstRowY, go::kGlassWidth,
                   go::kGlassHeight));
    CHECK(reads_in(flight.glass(), "NO SIGNAL", 0, go::kSelfTestFirstRowY, go::kGlassWidth,
                   go::kGlassHeight));
}

TEST_CASE("bravo traffic: a live Bravo whose health says its cell is low marks beside live B") {
    Flight flight;
    flight.fly(3);
    REQUIRE(flight.state().bravo == comms::BravoState::Live);
    CHECK_FALSE(go::marks_bravo_low_cell(flight.glass()));
    flight.tango.bravo.health.status_fields =
        "\"battery_percent\":9,\"charging\":false,\"power_level\":\"low\"";
    flight.fly(2);
    CHECK(go::marks_bravo_low_cell(flight.glass()));
    CHECK_FALSE(go::corner_reads(flight.glass(), "BAT 9%"));

    flight.tango.bravo.health.status_fields = "\"charging\":true,\"power_level\":\"normal\"";
    flight.fly(2);
    CHECK_FALSE(go::marks_bravo_low_cell(flight.glass()));
    CHECK(go::marks_bravo_live(flight.glass()));
}

TEST_CASE("bravo traffic: a Bravo that loses the UTC it had is lost, with one tone") {
    Flight flight;
    flight.fly(3);
    REQUIRE(flight.state().bravo == comms::BravoState::Live);
    flight.tones.clear();
    flight.tango.bravo.health.utc_valid = false;
    flight.fly(2);
    CHECK(flight.state().bravo == comms::BravoState::NoUtc);
    CHECK(go::corner_reads(flight.glass(), "NO SIGNAL", false));
    CHECK(flight.tones == std::vector<uint16_t>{annunciation::kNoteC7Hz});
}

TEST_CASE("bravo traffic: a Bravo that reboots after having UTC is lost until it has it again") {
    Flight flight;
    flight.fly(3);
    REQUIRE(flight.state().bravo == comms::BravoState::Live);
    flight.tones.clear();
    flight.tango.bravo.health.utc_valid = false;
    flight.tango.air.reboot_peripheral(flight.tango.bravo.reboot());
    flight.tango.air.drop();
    flight.fly(5);
    REQUIRE(flight.tango.service().link() == go::BravoLink::Up);
    CHECK(flight.state().bravo == comms::BravoState::NoUtc);
    CHECK(go::corner_reads(flight.glass(), "B", true));
    CHECK(go::corner_reads(flight.glass(), "NO SIGNAL", false));
    CHECK(flight.tones == std::vector<uint16_t>{annunciation::kNoteC7Hz});

    flight.tango.bravo.health.utc_valid = true;
    flight.fly(2);
    CHECK(flight.state().bravo == comms::BravoState::Live);
}

TEST_CASE(
    "bravo traffic: a dropped pin forgets Bravo's UTC and the taxi, so the next Bravo waits") {
    Flight flight;
    flight.fly(3);
    flight.go().seconds(3, 0, kAltitudeMslM);
    REQUIRE(flight.state().bravo == comms::BravoState::Live);
    SUBCASE("unpaired on the Go") {
        flight.go().show(go::Page::Bravo);
        flight.go().press();
        REQUIRE(flight.go().product.screen().bravo_page().unpairing());
        flight.go().press();
        flight.tango.run_for(5000);
    }
    SUBCASE("forgotten by Bravo") {
        flight.tango.bravo.health.paired = false;
        flight.tango.run_for(go::BravoService::kAnswerCeilingMs + 2000);
        flight.tango.bravo.health.paired = true;
        REQUIRE(flight.go().product.screen().notice() == go::ScreenService::Notice::BravoForgot);
        flight.go().tap();
        REQUIRE_FALSE(flight.go().product.screen().noticing());
    }
    REQUIRE_FALSE(go::paired(flight.go().settings()));

    flight.tones.clear();
    flight.tango.bravo.health.utc_valid = false;
    flight.tango.pair();
    flight.tango.run_for(3000);
    REQUIRE(flight.tango.service().link() == go::BravoLink::Up);
    CHECK(flight.state().bravo == comms::BravoState::WaitingUtc);
    CHECK(flight.tones.empty());
}

TEST_CASE("bravo traffic: an unpaired Go never says BRAVO, nor sends a bravo key") {
    Flight flight({}, false);
    flight.fly(3);
    flight.tones.clear();
    flight.fly(17);
    CHECK(flight.state().bravo == comms::BravoState::Unpaired);
    CHECK_FALSE(flight.reads("BRAVO"));
    CHECK_FALSE(go::marks_bravo_live(flight.glass()));
    CHECK(flight.tones.empty());
    CHECK(last_status(flight.go()).find("bravo") == std::string::npos);
}

TEST_CASE("bravo traffic: the flight log records the Bravo lost in flight, and back") {
    Flight flight;
    flight.fly(20);
    REQUIRE(flight.go().product.flight_log().recording());
    flight.tango.air.set_in_range(false);
    flight.tango.air.drop();
    flight.fly(6);
    flight.tango.air.set_in_range(true);
    flight.fly(5);
    REQUIRE(flight.state().bravo == comms::BravoState::Live);
    flight.go().seconds(40, 0, kAltitudeMslM);
    REQUIRE_FALSE(flight.go().product.flight_log().recording());

    const std::vector<flight::LogEvent> logged = bravo_records(flight.go());
    REQUIRE(logged.size() == 2);
    CHECK(logged[0].bravo == static_cast<uint8_t>(comms::BravoState::LinkDown));
    CHECK(logged[1].bravo == static_cast<uint8_t>(comms::BravoState::Live));
    CHECK(logged[0].utc_s < logged[1].utc_s);
}

TEST_CASE("bravo traffic: a stale observation forwarded late is held to its own lease, no longer") {
    Flight flight({{edge_ms_of(5) + 100, level_target(1, 0, 1500)},
                   {edge_ms_of(6) + 100, level_target(1, 0, 1500)}});
    flight.fly(7);
    const traffic::Target* held = flight.target();
    REQUIRE(held != nullptr);
    CHECK(held->observation.received.at_s == utc_of(1));
    CHECK(held->observation.at_ms == edge_ms_of(1));

    flight.fly(1);
    CHECK(flight.target() != nullptr);
    flight.fly(1);
    CHECK(flight.target() == nullptr);
}

TEST_CASE("bravo traffic: a pressure-only target has a height while the barometer is live") {
    std::vector<BravoStub::Recorded> recording;
    for (uint32_t second = 2; second < 14; second++)
        recording.push_back({edge_ms_of(second) + 300,
                             "\"address\":" + std::to_string(kTarget) + "," +
                                 heard_at(second, 100, 1500) +
                                 ",\"pressure_altitude_ft\":4500,\"pressure_altitude_age_ms\":0"});
    Flight flight(recording, kBarometerByHand);
    for (int second = 0; second < 5; second++) {
        flight.go().push_barometer(100000, flight.tango.now_ms);
        flight.fly(1);
    }
    traffic::RangeRow rows[4];
    REQUIRE(traffic::rank_by_relevance(flight.state().traffic, flight.state().callsigns,
                                       flight.state().own, rows, 4) == 1);
    CHECK(rows[0].up_valid);
    CHECK(rows[0].up_m == doctest::Approx(372).epsilon(0.01));

    flight.fly(5);
    CHECK_FALSE(flight.state().own.pressure_altitude_valid);
    REQUIRE(traffic::rank_by_relevance(flight.state().traffic, flight.state().callsigns,
                                       flight.state().own, rows, 4) == 1);
    CHECK_FALSE(rows[0].up_valid);
}

TEST_CASE("bravo traffic: a paired Go waits for its Bravo after boot, and loses it once it taxis") {
    PairedProducts pair;
    pair.pair_and_store();
    uint8_t blob[common::ConfigLinkService::kBlobBytes] = {};
    size_t bytes = 0;
    REQUIRE(pair.go.platform.key_value().read("settings", blob, sizeof(blob), bytes) == Status::Ok);

    Rig rebooted;
    REQUIRE(rebooted.platform.key_value().write("settings", blob, bytes) == Status::Ok);
    REQUIRE(rebooted.setup() == Status::Ok);
    REQUIRE(go::paired(rebooted.settings()));
    rebooted.run(0, go::BravoService::kBootSettleMs - 100);
    CHECK(rebooted.state().bravo == comms::BravoState::Waiting);
    rebooted.run(go::BravoService::kBootSettleMs, 3 * go::BravoService::kBootSettleMs);
    CHECK(rebooted.state().bravo == comms::BravoState::Waiting);
    rebooted.now_ms = 3 * go::BravoService::kBootSettleMs + 50;
    rebooted.seconds(3, 0, kAltitudeMslM);
    CHECK(rebooted.state().bravo == comms::BravoState::Waiting);
    rebooted.seconds(2, 5000, kAltitudeMslM);
    CHECK(rebooted.state().bravo == comms::BravoState::LinkDown);
    rebooted.seconds(3, 0, kAltitudeMslM);
    CHECK(rebooted.state().bravo == comms::BravoState::LinkDown);
}

TEST_CASE("bravo traffic: rolling counts only from the boot settle on") {
    PairedProducts pair;
    pair.pair_and_store();
    uint8_t blob[common::ConfigLinkService::kBlobBytes] = {};
    size_t bytes = 0;
    REQUIRE(pair.go.platform.key_value().read("settings", blob, sizeof(blob), bytes) == Status::Ok);

    Rig rebooted;
    REQUIRE(rebooted.platform.key_value().write("settings", blob, bytes) == Status::Ok);
    REQUIRE(rebooted.setup() == Status::Ok);
    rebooted.seconds(go::BravoService::kBootSettleMs / 1000 - 2, 5000, kAltitudeMslM);
    CHECK(rebooted.state().bravo == comms::BravoState::Waiting);
    rebooted.seconds(4, 5000, kAltitudeMslM);
    CHECK(rebooted.state().bravo == comms::BravoState::LinkDown);
}

TEST_CASE("bravo traffic: a lost Bravo stays lost when the uptime counter comes round again") {
    Flight flight;
    flight.fly(3);
    REQUIRE(flight.state().bravo == comms::BravoState::Live);
    const uint32_t live_ms = flight.tango.now_ms;
    flight.tango.air.set_in_range(false);
    flight.tango.air.drop();
    flight.fly(5);
    REQUIRE(flight.state().bravo == comms::BravoState::LinkDown);

    flight.go().run(live_ms, live_ms + 500);
    CHECK(flight.state().bravo == comms::BravoState::LinkDown);
}

TEST_CASE(
    "bravo traffic: a paired Bravo forwards DF18 CF 1 beside a same-address ICAO target to the "
    "Go") {
    constexpr uint32_t kOwnIcao = 0x400001;
    constexpr uint32_t kShared = 0x4CA2B1;
    PairedProducts pair;
    pair.go.settings().flown().aircraft_address = kOwnIcao;
    pair.pair();
    pair.go.raise_link();
    for (int second = 0; second < 3; second++) {
        pair.bravo.push_fix();
        pair.go.seconds(1, 0, kAltitudeMslM);
        pair.bravo.utc_offset_s++;
    }
    REQUIRE(pair.go.state().bravo == comms::BravoState::Live);

    const double base_lat = kFixLatitude1e7 / 1e7;
    const double base_lon = kFixLongitude1e7 / 1e7;
    pair.bravo.hear(adsb::identification(kShared, 5, 4, 1, "ICAO1"));
    pair.bravo.hear(adsb::airborne_position(kShared, 5, base_lat + 0.01, base_lon, false, 2400));
    pair.bravo.hear(adsb::airborne_position(kShared, 5, base_lat + 0.01, base_lon, true, 2400));

    pair.bravo.hear(adsb::non_transponder(adsb::identification(kShared, 0, 4, 1, "PORT1"), 1));
    pair.bravo.hear(adsb::non_transponder(
        adsb::airborne_position(kShared, 0, base_lat + 0.02, base_lon, false, 2400), 1));
    pair.bravo.hear(adsb::non_transponder(
        adsb::airborne_position(kShared, 0, base_lat + 0.02, base_lon, true, 2400), 1));

    pair.bravo.hear(adsb::non_transponder(adsb::identification(kOwnIcao, 0, 4, 1, "OWN1"), 1));
    pair.bravo.hear(adsb::non_transponder(
        adsb::airborne_position(kOwnIcao, 0, base_lat + 0.03, base_lon, false, 2400), 1));
    pair.bravo.hear(adsb::non_transponder(
        adsb::airborne_position(kOwnIcao, 0, base_lat + 0.03, base_lon, true, 2400), 1));

    for (int second = 0; second < 3; second++) {
        pair.bravo.push_fix();
        pair.go.seconds(1, 0, kAltitudeMslM);
        pair.bravo.utc_offset_s++;
    }

    const traffic::TrafficTable& traffic = pair.go.state().traffic;
    const traffic::CallsignTable& callsigns = pair.go.state().callsigns;
    CHECK(traffic.find(adsl::kAddressTableIcao, kShared) >= 0);
    CHECK(traffic.find(adsl::kAddressTableRandom, kShared) >= 0);
    CHECK(traffic.find(adsl::kAddressTableRandom, kOwnIcao) >= 0);
    CHECK(traffic.find(adsl::kAddressTableIcao, kOwnIcao) < 0);
    REQUIRE(callsigns.find(adsl::kAddressTableIcao, kShared) != nullptr);
    REQUIRE(callsigns.find(adsl::kAddressTableRandom, kShared) != nullptr);
    REQUIRE(callsigns.find(adsl::kAddressTableRandom, kOwnIcao) != nullptr);
    CHECK(std::string(callsigns.find(adsl::kAddressTableIcao, kShared)) == "ICAO1");
    CHECK(std::string(callsigns.find(adsl::kAddressTableRandom, kShared)) == "PORT1");
    CHECK(std::string(callsigns.find(adsl::kAddressTableRandom, kOwnIcao)) == "OWN1");

    std::string icao_pflaa;
    std::string random_pflaa;
    std::string own_random_pflaa;
    for (const std::string& sentence : sentences(pair.go)) {
        if (sentence.rfind("$PFLAA,", 0) != 0) continue;
        if (sentence.find("4CA2B1!ICAO1") != std::string::npos) icao_pflaa = sentence;
        if (sentence.find("4CA2B1!PORT1") != std::string::npos) random_pflaa = sentence;
        if (sentence.find("400001!OWN1") != std::string::npos) own_random_pflaa = sentence;
    }
    REQUIRE_FALSE(icao_pflaa.empty());
    CHECK(fields(icao_pflaa)[5] == "1");
    REQUIRE_FALSE(random_pflaa.empty());
    CHECK(fields(random_pflaa)[5] == "2");
    REQUIRE_FALSE(own_random_pflaa.empty());
    CHECK(fields(own_random_pflaa)[5] == "2");
}

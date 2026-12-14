#include <cstdint>
#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/pages/menu.h"
#include "products/skyblip_go/pages/settings_changes.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/log_transfer.h"
#include "test/support/menu_rig.h"
#include "test/support/paired_products.h"
#include "test/support/tango.h"

using namespace skyblip;

namespace {

constexpr uint32_t kFlown = 0x3C6586;
constexpr uint32_t kOther = 0x3A4B5C;

go::Aircraft named(const char* callsign, uint32_t address) {
    go::Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, go::kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    return aircraft;
}

void keep_two(go::Settings& settings, uint32_t second_address = kOther) {
    settings.flown() = named("D-EFLY", kFlown);
    REQUIRE(go::add_aircraft(settings, named("F-JXYZ", second_address), false) == Status::Ok);
}

void use_second_from_the_list(Rig& go) {
    open_menu(go);
    walk_to(go, go::MenuRow::Aircraft);
    change(go);
    REQUIRE(go.product.screen().editor().submenu() == go::Submenu::AircraftList);
    move(go);
    change(go);
}

bool glass_reads(Rig& rig, const char* text, int scale, bool ink = true) {
    return reads_in(rig.product.screen().framebuffer(), text, 0, 0, go::kGlassWidth,
                    go::kGlassHeight, scale, ink);
}

}

TEST_CASE("aircraft switch: USE in the list switches, gives the radar back and is stored" *
          doctest::test_suite("main")) {
    Rig go;
    REQUIRE(go.setup() == Status::Ok);
    keep_two(go.settings());
    use_second_from_the_list(go);
    CHECK(go.product.screen().mode() == go::Mode::Page);
    CHECK(go.product.screen().page() == go::Page::Radar);
    CHECK(std::string(go.settings().flown().callsign) == "F-JXYZ");

    run_past_the_write_settle(go);
    go::Settings stored{};
    REQUIRE(stored_settings(go, stored));
    CHECK(stored.in_use() == 1);
    CHECK(stored.aircraft_count == 2);
}

TEST_CASE("aircraft switch: the next claim carries the new aircraft's address to Bravo" *
          doctest::test_suite("main")) {
    PairedProducts pair;
    keep_two(pair.go.settings());
    pair.pair();
    pair.run_for(2000);
    REQUIRE(pair.bravo.product.settings().aircraft_address == kFlown);

    pair.go.long_touch();
    use_second_from_the_list(pair.go);
    pair.run_for(2 * go::BravoService::kClaimPeriodMs);
    CHECK(pair.bravo.product.settings().aircraft_address == kOther);
    CHECK(pair.bravo.product.settings().aircraft_address_from_go);
}

TEST_CASE("aircraft switch: an aircraft with no address clears Bravo's, and the warning follows" *
          doctest::test_suite("main")) {
    PairedProducts pair;
    keep_two(pair.go.settings(), go::kAircraftAddressUnset);
    pair.pair();
    pair.run_for(2000);
    REQUIRE(pair.bravo.product.settings().aircraft_address == kFlown);
    CHECK_FALSE(pair.service().aircraft_address_warning().stands(
        pair.go.settings().flown().aircraft_address));

    pair.go.long_touch();
    use_second_from_the_list(pair.go);
    pair.run_for(4 * go::BravoService::kClaimPeriodMs);
    CHECK(pair.bravo.product.settings().aircraft_address == bravo::kAircraftAddressUnset);
    CHECK(pair.service().aircraft_address_warning().stands(
        pair.go.settings().flown().aircraft_address));
}

TEST_CASE(
    "aircraft switch: Bravo hearing a kept aircraft's transponder offers USE, and a press "
    "switches to it" *
    doctest::test_suite("main")) {
    Tango tango;
    keep_two(tango.go.settings());
    tango.pair_and_store();
    tango.go.seconds(5, 0, 500);
    tango.go.long_touch();
    tango.bravo.health.own_transponder_fields =
        "\"own_transponder\":" + std::to_string(kOther) +
        ",\"own_transponder_callsign\":\"FJXYZ\",\"own_transponder_category\":1";
    tango.run_for(2500);
    REQUIRE(tango.go.product.screen().noticing());
    CHECK(tango.go.product.screen().notice_offer().verb == go::NoticeVerb::Use);
    tango.go.run_for(4000);
    CHECK(reads_button_key(tango.go.product.screen().framebuffer(), "USE"));

    tango.go.press();
    tango.run_for(500);
    CHECK_FALSE(tango.go.product.screen().noticing());
    CHECK(tango.go.settings().in_use() == 1);
    CHECK(tango.go.settings().aircraft_count == 2);
    tango.run_for(1500);
    REQUIRE_FALSE(tango.bravo.claims.empty());
    CHECK(field(tango.bravo.claims.back(), "aircraft_address") == std::to_string(kOther));
}

TEST_CASE("aircraft switch: the radar names the aircraft in use while on the ground" *
          doctest::test_suite("main")) {
    Rig go;
    REQUIRE(go.setup() == Status::Ok);
    keep_two(go.settings());
    go.seconds(5, 0, 500);
    REQUIRE(go.state().flight.confirmed_state == flight::FlightState::Ground);
    go.long_touch();
    go.run_for(3000);
    CHECK(glass_reads(go, "D-EFLY", 1));

    go::use_aircraft(go.settings(), 1);
    go.product.screen().mark_dirty();
    go.run_for(3000);
    CHECK(glass_reads(go, "F-JXYZ", 1));
}

TEST_CASE("aircraft switch: the radar says NO AIRCRAFT while the one in use has no name" *
          doctest::test_suite("main")) {
    Rig go;
    REQUIRE(go.setup() == Status::Ok);
    REQUIRE_FALSE(go::aircraft_identified(go.settings().flown()));
    go.seconds(5, 0, 500);
    REQUIRE(go.state().flight.confirmed_state == flight::FlightState::Ground);
    go.long_touch();
    go.run_for(3000);
    CHECK(glass_reads(go, go::kNoAircraftName, 1));
    CHECK_FALSE(glass_reads(go, go::kNewAircraftName, 1));
}

TEST_CASE("aircraft switch: Briefing's USE asks the pilot with an aircraft card" *
          doctest::test_suite("main")) {
    Rig go;
    REQUIRE(go.setup() == Status::Ok);
    keep_two(go.settings());
    go.raise_link(1);
    const std::string set = "{\"command\":\"set\",\"aircraft_revision\":" +
                            std::to_string(go::aircraft_revision(go.settings())) +
                            ",\"use_aircraft\":1}";
    go.send(set.c_str());
    go.run_for(3000);
    REQUIRE(go.product.screen().prompt() == common::Pending::Set);
    const go::Glass& glass = go.product.screen().framebuffer();
    CHECK(reads_heading(glass, "USE AIRCRAFT", go::Heading::Interrupt));
    CHECK(glass_reads(go, "F-JXYZ", go::kCallsignScale));
    CHECK(glass_reads(go, "ADS-B 3A4B5C", go::kFrameScale));
    CHECK(reads_button_key(glass, go::kConfirmAllowVerb));

    go.press();
    go.run_for(500);
    CHECK(go.settings().in_use() == 1);
}

TEST_CASE(
    "aircraft switch: a press acts only on the offer on the glass, and waits for the new one" *
    doctest::test_suite("main")) {
    Tango tango;
    tango.go.settings().flown() = named("D-EFLY", kFlown);
    for (uint32_t i = 2; i < go::kAircraftCeiling; i++)
        REQUIRE(go::add_aircraft(tango.go.settings(), named("", 0x3C0000 + i), false) ==
                Status::Ok);
    tango.pair_and_store();
    tango.go.seconds(5, 0, 500);
    tango.go.long_touch();
    tango.bravo.health.own_transponder_fields =
        "\"own_transponder\":" + std::to_string(kOther) +
        ",\"own_transponder_callsign\":\"FJXYZ\",\"own_transponder_category\":1";
    tango.run_for(2500);
    REQUIRE(tango.go.product.screen().noticing());
    tango.go.run_for(4000);
    REQUIRE(reads_button_key(tango.go.product.screen().framebuffer(), "ADD"));

    REQUIRE(go::add_aircraft(tango.go.settings(), named("BRIEFED", 0x3C0050), false) == Status::Ok);
    tango.go.press();
    CHECK(tango.go.product.screen().noticing());
    CHECK(go::aircraft_with_address(tango.go.settings(), 0x3C0050) == 7);
    CHECK(go::aircraft_with_address(tango.go.settings(), kOther) < 0);

    tango.go.run_for(4000);
    CHECK(reads_button_key(tango.go.product.screen().framebuffer(), "REPLACE"));
    tango.go.press();
    tango.run_for(500);
    CHECK_FALSE(tango.go.product.screen().noticing());
    CHECK(tango.go.settings().flown().aircraft_address == kOther);
}

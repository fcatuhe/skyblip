#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/aircraft.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

constexpr uint32_t kHeard = 0x3A4B5C;
constexpr uint32_t kOwnFlarm = 0xDD1234;

Aircraft named(const char* callsign, uint32_t address = kAircraftAddressUnset,
               uint32_t flarm_id = kFlarmIdUnset) {
    Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    aircraft.flarm_id = flarm_id;
    return aircraft;
}

Detected heard(const char* callsign = "F-JABC", uint32_t address = kHeard) {
    Detected detected;
    detected.state = Detection::Heard;
    detected.address = address;
    std::strcpy(detected.callsign, callsign);
    detected.aircraft_type = 4;
    return detected;
}

FlarmDetected flarm_heard(uint32_t id = kOwnFlarm) {
    return FlarmDetected{FlarmDetection::Heard, id};
}

Settings flying(const Aircraft& aircraft) {
    Settings settings = defaults();
    settings.flown() = aircraft;
    return settings;
}

}

TEST_CASE("aircraft notice: a transponder another kept aircraft has offers USE, which switches" *
          doctest::test_suite("main")) {
    Settings settings = flying(named("D-EFLY", 0x3C0001));
    REQUIRE(add_aircraft(settings, named("F-JABC", kHeard), false) == Status::Ok);
    const NoticeOffer offer = transponder_offer(settings, heard());
    CHECK(offer.verb == NoticeVerb::Use);
    CHECK(offer.index == 1);
    CHECK(take_transponder_offer(settings, offer, heard()));
    CHECK(settings.in_use() == 1);
    CHECK(settings.aircraft_count == 2);
    CHECK(settings.aircraft[0].aircraft_address == 0x3C0001u);
}

TEST_CASE("aircraft notice: the transponder of the aircraft in use raises no notice") {
    const Settings settings = flying(named("D-EFLY", kHeard));
    CHECK(transponder_offer(settings, heard()).verb == NoticeVerb::None);
}

TEST_CASE("aircraft notice: SET fills an aircraft with no address and no other name" *
          doctest::test_suite("main")) {
    Settings blank = defaults();
    CHECK(transponder_offer(blank, heard()).verb == NoticeVerb::Set);
    CHECK(take_transponder_offer(blank, transponder_offer(blank, heard()), heard()));
    CHECK(blank.aircraft_count == 1);
    CHECK(blank.flown().aircraft_address == kHeard);
    CHECK(std::string(blank.flown().callsign) == "F-JABC");

    const Settings same_name = flying(named("F-JABC"));
    CHECK(transponder_offer(same_name, heard()).verb == NoticeVerb::Set);
}

TEST_CASE("aircraft notice: SET never renames, so another name or address offers ADD instead" *
          doctest::test_suite("main")) {
    Settings named_otherwise = flying(named("D-EFLY"));
    CHECK(transponder_offer(named_otherwise, heard()).verb == NoticeVerb::Add);
    Settings addressed = flying(named("", 0x3C0001));
    CHECK(transponder_offer(addressed, heard()).verb == NoticeVerb::Add);

    REQUIRE(take_transponder_offer(named_otherwise, transponder_offer(named_otherwise, heard()),
                                   heard()));
    CHECK(named_otherwise.aircraft_count == 2);
    CHECK(named_otherwise.in_use() == 1);
    CHECK(std::string(named_otherwise.aircraft[0].callsign) == "D-EFLY");
    CHECK(std::string(named_otherwise.flown().callsign) == "F-JABC");
    CHECK(named_otherwise.flown().aircraft_type == 4);
}

TEST_CASE("aircraft notice: a full list offers REPLACE of the aircraft used longest ago" *
          doctest::test_suite("main")) {
    Settings settings = flying(named("D-EFLY", 0x3C0001));
    for (uint32_t i = 1; i < kAircraftCeiling; i++)
        REQUIRE(add_aircraft(settings, named("", 0x3C0001 + i), false) == Status::Ok);
    use_aircraft(settings, 7);
    use_aircraft(settings, 0);
    const NoticeOffer offer = transponder_offer(settings, heard());
    CHECK(offer.verb == NoticeVerb::Replace);
    CHECK(offer.index == used_longest_ago(settings));
    const int replaced = offer.index;
    REQUIRE(take_transponder_offer(settings, offer, heard()));
    CHECK(settings.in_use() == replaced);
    CHECK(settings.flown().aircraft_address == kHeard);
    CHECK(settings.aircraft_count == kAircraftCeiling);

    Glass canvas;
    Settings full = flying(named("D-EFLY", 0x3C0001));
    for (uint32_t i = 1; i < kAircraftCeiling; i++)
        REQUIRE(add_aircraft(full, named("", 0x3C0001 + i), false) == Status::Ok);
    draw_aircraft_notice(canvas, heard(), transponder_offer(full, heard()), full, 30);
    CHECK(reads_button_key(canvas, "REPLACE"));
    CHECK(reads_in(canvas, kReplacesText, 0, 0, kGlassWidth, kKeyTop, kFrameScale));
    CHECK(reads_in(canvas, "ADS-B 3C0008", 0, 0, kGlassWidth, kKeyTop, kFrameScale));
}

TEST_CASE("aircraft notice: the button's key names the offer") {
    Glass canvas;
    Settings settings = flying(named("D-EFLY"));
    draw_aircraft_notice(canvas, heard(), transponder_offer(settings, heard()), settings, 30);
    CHECK(reads_button_key(canvas, "ADD"));
    CHECK(reads_pad_key(canvas, "CLOSE"));
}

TEST_CASE("flarm notice: with no transponder heard, one kept aircraft with the ID offers USE" *
          doctest::test_suite("main")) {
    Settings settings = flying(named("D-EFLY", 0x3C0001));
    REQUIRE(add_aircraft(settings, named("F-JABC", kHeard, kOwnFlarm), false) == Status::Ok);
    const NoticeOffer offer = flarm_offer(settings, flarm_heard(), std::nullopt);
    CHECK(offer.verb == NoticeVerb::Use);
    CHECK(offer.index == 1);
    CHECK(take_flarm_offer(settings, offer, flarm_heard()));
    CHECK(settings.in_use() == 1);
}

TEST_CASE("flarm notice: the transponder decides, so a heard one never lets FLARM switch" *
          doctest::test_suite("main")) {
    Settings settings = flying(named("D-EFLY", 0x3C0001));
    REQUIRE(add_aircraft(settings, named("F-JABC", kHeard, kOwnFlarm), false) == Status::Ok);
    CHECK(flarm_offer(settings, flarm_heard(), 0x3C0001u).verb == NoticeVerb::Set);
    CHECK(flarm_offer(settings, flarm_heard(), kHeard).verb == NoticeVerb::None);

    settings.flown().flarm_id = 0xDD0001;
    CHECK(flarm_offer(settings, flarm_heard(), 0x3C0001u).verb == NoticeVerb::None);
}

TEST_CASE("flarm notice: SET fills an empty FLARM ID, else ADD, and a shared ID offers nothing") {
    Settings unset = flying(named("D-EFLY"));
    CHECK(flarm_offer(unset, flarm_heard(), std::nullopt).verb == NoticeVerb::Set);
    REQUIRE(
        take_flarm_offer(unset, flarm_offer(unset, flarm_heard(), std::nullopt), flarm_heard()));
    CHECK(unset.flown().flarm_id == kOwnFlarm);
    CHECK(unset.aircraft_count == 1);

    Settings other = flying(named("D-EFLY", 0, 0xDD0001));
    CHECK(flarm_offer(other, flarm_heard(), std::nullopt).verb == NoticeVerb::Add);
    REQUIRE(
        take_flarm_offer(other, flarm_offer(other, flarm_heard(), std::nullopt), flarm_heard()));
    CHECK(other.aircraft_count == 2);
    CHECK(other.flown().flarm_id == kOwnFlarm);

    Settings shared = flying(named("D-EFLY", 0, 0xDD0001));
    REQUIRE(add_aircraft(shared, named("A", 0, kOwnFlarm), false) == Status::Ok);
    REQUIRE(add_aircraft(shared, named("B", 0, kOwnFlarm), false) == Status::Ok);
    CHECK(flarm_offer(shared, flarm_heard(), std::nullopt).verb == NoticeVerb::None);
}

TEST_CASE("flarm notice: the button's key names the offer, and REPLACE names its victim") {
    Settings full = flying(named("D-EFLY", 0, 0xDD0001));
    for (uint32_t i = 1; i < kAircraftCeiling; i++)
        REQUIRE(add_aircraft(full, named("", 0x3C0001 + i), false) == Status::Ok);
    Glass canvas;
    draw_flarm_notice(canvas, flarm_heard(), flarm_offer(full, flarm_heard(), std::nullopt), full,
                      30);
    CHECK(reads_heading(canvas, kFlarmNoticeTitle, Heading::Interrupt));
    CHECK(reads_button_key(canvas, "REPLACE"));
    CHECK(reads_in(canvas, "ADS-B 3C0008", 0, 0, kGlassWidth, kKeyTop, kFrameScale));
}

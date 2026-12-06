#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/settings.h"
#include "test/support/legacy_settings.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

Aircraft named(const char* callsign, uint32_t address = kAircraftAddressUnset,
               uint32_t flarm_id = kFlarmIdUnset) {
    Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    aircraft.flarm_id = flarm_id;
    return aircraft;
}

std::string name_of(const Aircraft& aircraft, int cells = kAircraftNameCells) {
    char out[kAircraftNameBytes];
    aircraft_name(out, aircraft, cells);
    return out;
}

Settings three_aircraft() {
    Settings settings = defaults();
    settings.flown() = named("D-EFLY", 0x3C0001);
    REQUIRE(add_aircraft(settings, named("F-JXYZ", 0x3C0002), false) == Status::Ok);
    REQUIRE(add_aircraft(settings, named("D-1234", 0x3C0003), false) == Status::Ok);
    return settings;
}

}

TEST_CASE("aircraft list: a new unit keeps one aircraft, in use, and it is valid" *
          doctest::test_suite("main")) {
    const Settings settings = defaults();
    CHECK(settings.aircraft_count == 1);
    CHECK(settings.in_use() == 0);
    CHECK(validate(settings) == Status::Ok);
    CHECK(name_of(settings.flown()) == kNewAircraftName);
}

TEST_CASE("aircraft list: an aircraft is named by callsign, else ADS-B, else FLARM, else NEW") {
    CHECK(name_of(named("D-EFLY", 0x3C6586, 0xDD1234)) == "D-EFLY");
    CHECK(name_of(named("", 0x3C6586, 0xDD1234)) == "ADS-B 3C6586");
    CHECK(name_of(named("", 0, 0xDD1234)) == "FLARM DD1234");
    CHECK(name_of(named("")) == "NEW");
    Aircraft glider = named("");
    glider.aircraft_type = 4;
    CHECK(name_of(glider) == "NEW");

    CHECK(name_of(named("", 0x3C6586), 6) == "3C6586");
    CHECK(name_of(named("F-JABCDEF"), 6) == "F-JABC");
}

TEST_CASE("aircraft list: adding keeps the order of adding, and puts the new one in use on ask") {
    Settings settings = three_aircraft();
    CHECK(settings.aircraft_count == 3);
    CHECK(std::string(settings.aircraft[1].callsign) == "F-JXYZ");
    CHECK(settings.in_use() == 0);

    REQUIRE(add_aircraft(settings, named("N12345"), true) == Status::Ok);
    CHECK(settings.in_use() == 3);
    CHECK(std::string(settings.aircraft[3].callsign) == "N12345");
    CHECK(validate(settings) == Status::Ok);
}

TEST_CASE("aircraft list: a ninth aircraft is refused, and so is a second one with an address") {
    Settings settings = three_aircraft();
    CHECK(add_aircraft(settings, named("COPY", 0x3C0002), false) == Status::Duplicate);
    CHECK(settings.aircraft_count == 3);
    for (uint32_t i = 4; i <= kAircraftCeiling; i++)
        REQUIRE(add_aircraft(settings, named("", 0x3C0000 + i), false) == Status::Ok);
    CHECK(aircraft_full(settings));
    CHECK(add_aircraft(settings, named("NINTH"), false) == Status::Full);

    Settings twins = three_aircraft();
    twins.aircraft[2].aircraft_address = 0x3C0001;
    CHECK(validate(twins) == Status::Duplicate);
}

TEST_CASE(
    "aircraft list: two aircraft may share a FLARM ID, a portable FLARM moving between them") {
    Settings settings = three_aircraft();
    settings.aircraft[0].flarm_id = 0xDD1234;
    settings.aircraft[2].flarm_id = 0xDD1234;
    CHECK(validate(settings) == Status::Ok);
    CHECK(aircraft_count_with_flarm(settings, 0xDD1234) == 2);
}

TEST_CASE("aircraft list: using an aircraft remembers the order the aircraft were used in") {
    Settings settings = three_aircraft();
    use_aircraft(settings, 2);
    CHECK(settings.in_use() == 2);
    CHECK(used_before(settings, 2) == 0);
    CHECK(used_longest_ago(settings) == 1);
    use_aircraft(settings, 1);
    CHECK(used_before(settings, 1) == 2);
    CHECK(used_longest_ago(settings) == 0);
    CHECK(std::string(settings.aircraft[1].callsign) == "F-JXYZ");
}

TEST_CASE("aircraft list: deleting the one in use puts the one used before it in use" *
          doctest::test_suite("main")) {
    Settings settings = three_aircraft();
    use_aircraft(settings, 2);
    use_aircraft(settings, 1);
    REQUIRE(delete_aircraft(settings, 1) == Status::Ok);
    CHECK(settings.aircraft_count == 2);
    CHECK(std::string(settings.flown().callsign) == "D-1234");
    CHECK(std::string(settings.aircraft[1].callsign) == "D-1234");
    CHECK(settings.aircraft[2] == Aircraft{});
    CHECK(validate(settings) == Status::Ok);
}

TEST_CASE("aircraft list: deleting another aircraft keeps the same one in use, at its new index") {
    Settings settings = three_aircraft();
    use_aircraft(settings, 2);
    REQUIRE(delete_aircraft(settings, 0) == Status::Ok);
    CHECK(std::string(settings.flown().callsign) == "D-1234");
    CHECK(settings.in_use() == 1);
    CHECK(validate(settings) == Status::Ok);
}

TEST_CASE("aircraft list: the last aircraft is never deleted, nor one past the end") {
    Settings settings = defaults();
    CHECK(delete_aircraft(settings, 0) == Status::OutOfRange);
    Settings three = three_aircraft();
    CHECK(delete_aircraft(three, 3) == Status::OutOfRange);
    CHECK(three.aircraft_count == 3);
}

TEST_CASE("aircraft list: replacing overwrites the aircraft used longest ago and uses it") {
    Settings settings = three_aircraft();
    use_aircraft(settings, 1);
    use_aircraft(settings, 2);
    REQUIRE(used_longest_ago(settings) == 0);
    REQUIRE(replace_aircraft(settings, named("OO-ABC", 0x440001)) == Status::Ok);
    CHECK(settings.in_use() == 0);
    CHECK(std::string(settings.flown().callsign) == "OO-ABC");
    CHECK(settings.aircraft_count == 3);
    CHECK(replace_aircraft(settings, named("", 0x3C0003)) == Status::Duplicate);
}

TEST_CASE("aircraft list: the revision changes on every change to the list, a switch included" *
          doctest::test_suite("main")) {
    Settings settings = three_aircraft();
    const uint32_t read = aircraft_revision(settings);
    CHECK(aircraft_revision(settings) == read);

    Settings used = settings;
    use_aircraft(used, 1);
    CHECK(aircraft_revision(used) != read);

    Settings edited = settings;
    edited.aircraft[2].flarm_id = 0xDD0001;
    CHECK(aircraft_revision(edited) != read);

    Settings deleted = settings;
    REQUIRE(delete_aircraft(deleted, 2) == Status::Ok);
    CHECK(aircraft_revision(deleted) != read);

    Settings other = settings;
    other.alarm = Alarm::Off;
    other.units = Units::Metric;
    CHECK(aircraft_revision(other) == read);
}

TEST_CASE("aircraft list: a use order that is not one entry per aircraft does not load") {
    Settings twice = three_aircraft();
    twice.use_order[1] = 0;
    CHECK(validate(twice) == Status::Invalid);
    Settings past = three_aircraft();
    past.use_order[2] = 5;
    CHECK(validate(past) == Status::Invalid);
    Settings none = defaults();
    none.aircraft_count = 0;
    CHECK(validate(none) == Status::OutOfRange);
}

TEST_CASE("aircraft list: a version 18 blob comes up as one aircraft in use, every field kept" *
          doctest::test_suite("main")) {
    LegacySettings shipped;
    shipped.aircraft_type = 4;
    std::memcpy(shipped.callsign, "D-EFLY\0XY", 10);
    shipped.aircraft_address = 0x3C6586;
    shipped.flarm_id = 0xDD1234;
    shipped.alarm = Alarm::Soft;
    shipped.range_step = 1;
    shipped.panel_drive = ports::PanelDrive::Held;
    uint8_t blob[kLegacyBlobBytes];
    seal_legacy(shipped, kBlobVersionBeforeAircraftList, sizeof(LegacySettings), blob,
                sizeof(blob));

    Settings out;
    REQUIRE(from_blob(blob, sizeof(blob), out) == Status::Ok);
    CHECK(out.aircraft_count == 1);
    CHECK(out.in_use() == 0);
    CHECK(out.flown().aircraft_type == 4);
    CHECK(std::string(out.flown().callsign) == "D-EFLY");
    CHECK(out.flown().callsign[7] == 0);
    CHECK(out.flown().aircraft_address == 0x3C6586u);
    CHECK(out.flown().flarm_id == 0xDD1234u);
    CHECK(out.alarm == Alarm::Soft);
    CHECK(out.range_step == 1);
    CHECK(out.panel_drive == ports::PanelDrive::Held);
    CHECK(validate(out) == Status::Ok);
}

TEST_CASE("aircraft list: the list survives its own record, its order and use order with it") {
    Settings settings = three_aircraft();
    use_aircraft(settings, 2);
    settings.alarm = Alarm::Soft;
    uint8_t list[list_blob_size()];
    list_to_blob(settings, list, sizeof(list));
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings out;
    REQUIRE(from_blob(blob, sizeof(blob), out) == Status::Ok);
    CHECK(out.aircraft_count == 1);
    REQUIRE(list_from_blob(list, sizeof(list), out) == Status::Ok);
    CHECK(out == settings);
    CHECK(aircraft_revision(out) == aircraft_revision(settings));
}

TEST_CASE("aircraft list: the settings record carries no aircraft, the list record no setting" *
          doctest::test_suite("main")) {
    Settings settings = three_aircraft();
    settings.units = Units::Metric;
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings device = defaults();
    REQUIRE(from_blob(blob, sizeof(blob), device) == Status::Ok);
    CHECK(device.units == Units::Metric);
    CHECK(device.aircraft_count == 1);
    CHECK(device.flown() == Aircraft{});

    uint8_t list[list_blob_size()];
    list_to_blob(settings, list, sizeof(list));
    Settings listed = defaults();
    REQUIRE(list_from_blob(list, sizeof(list), listed) == Status::Ok);
    CHECK(listed.units == Units::Nautical);
    CHECK(listed.aircraft_count == 3);
    CHECK(carries_aircraft(kBlobVersionBeforeAircraftList));
    CHECK_FALSE(carries_aircraft(kBlobVersion));
}

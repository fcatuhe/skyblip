#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/skyblip_go/pages/settings_changes.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

std::string described(const Settings& from, const Settings& to, bool sounds = true) {
    char out[kSettingsChangesBytes];
    const int written = describe_settings_changes(from, to, out, sizeof(out), sounds);
    return written == 0 ? std::string() : std::string(out, static_cast<size_t>(written));
}

}

TEST_CASE("settings changes page: each change is a row in the menu's words, and nothing else is" *
          doctest::test_suite("main")) {
    const Settings from = defaults();
    Settings to = from;
    std::strcpy(to.flown().callsign, "F-JXYZ");
    to.units = Units::Metric;
    CHECK(described(from, to) == "CALLSIGN F-JXYZ\nUNITS METRIC");

    to = from;
    to.flown().aircraft_type = 4;
    to.alarm = Alarm::Soft;
    CHECK(described(from, to) == "TYPE GLIDER\nALARM SOFT");
}

TEST_CASE(
    "settings changes page: a paired Go that cannot sound confirms BRAVO SOFT and BRAVO LOUD") {
    Settings from = defaults();
    from.alarm = Alarm::Visual;
    from.bravo = events::BluetoothAddress{1, {0x2A, 0x3F, 0x11, 0x22, 0x33, 0xC4}};
    Settings to = from;
    to.alarm = Alarm::Soft;
    CHECK(described(from, to, false) == "ALARM BRAVO SOFT");
    to.alarm = Alarm::Loud;
    CHECK(described(from, to, false) == "ALARM BRAVO LOUD");
    CHECK(described(from, to, true) == "ALARM LOUD");
}

TEST_CASE(
    "settings changes page: a cleared callsign, a silenced alarm and the bench trims read whole") {
    Settings from = defaults();
    std::strcpy(from.flown().callsign, "F-JABCDEF");
    Settings to = from;
    to.flown().callsign[0] = 0;
    to.alarm = Alarm::Off;
    to.battery_offset_mv = -20;
    to.frequency_trim_e1_ppm = 15;
    CHECK(described(from, to) == "CALLSIGN NONE\nALARM OFF\nAND 2 MORE");

    to = from;
    to.battery_offset_mv = -20;
    to.frequency_trim_e1_ppm = 15;
    CHECK(described(from, to) == "BATTERY -20 MV\nFREQ +1.5 PPM");
}

TEST_CASE(
    "settings changes page: an aircraft address set or cleared reads in hex, or NONE, under the "
    "name") {
    Settings from = defaults();
    Settings to = from;
    to.flown().aircraft_address = 0x3C6586;
    CHECK(described(from, to) == "ADS-B 3C6586");

    from = to;
    to.flown().aircraft_address = kAircraftAddressUnset;
    to.units = Units::Metric;
    CHECK(described(from, to) == "ADS-B NONE\nUNITS METRIC");
}

TEST_CASE("settings changes page: the power switch reads as the menu's POWER row") {
    const Settings from = defaults();
    Settings to = from;
    to.power_switch = power::Switch::Cable;
    CHECK(described(from, to) == "POWER CABLE");
    CHECK(described(to, from) == "POWER BUTTON");
}

TEST_CASE("settings changes page: every key a set may change at once still counts on three rows") {
    Settings from = defaults();
    Settings to = from;
    to.flown().aircraft_type = 7;
    std::strcpy(to.flown().callsign, "F-JXYZ");
    to.flown().aircraft_address = 0x3C6586;
    to.flown().flarm_id = 0xDD1234;
    to.units = Units::Metric;
    to.alarm = Alarm::Off;
    to.panel_drive = ports::PanelDrive::Held;
    to.power_switch = power::Switch::Cable;
    to.battery_offset_mv = -20;
    to.frequency_trim_e1_ppm = 15;
    CHECK(described(from, to) == "TYPE PARAGLIDER\nCALLSIGN F-JXYZ\nAND 8 MORE");
}

TEST_CASE("settings changes page: past three rows the last one counts the rest") {
    const Settings from = defaults();
    Settings to = from;
    to.flown().aircraft_type = 7;
    std::strcpy(to.flown().callsign, "F-JXYZ");
    to.units = Units::Metric;
    to.alarm = Alarm::Off;
    to.flown().aircraft_address = 0x3C6586;
    CHECK(described(from, to) == "TYPE PARAGLIDER\nCALLSIGN F-JXYZ\nAND 3 MORE");
}

TEST_CASE("settings changes page: a callsign too long for one line takes two, and still fits") {
    const Settings from = defaults();
    Settings to = from;
    std::strcpy(to.flown().callsign, "F-JXYZ123");
    to.units = Units::Metric;
    CHECK(described(from, to) == "CALLSIGN F-JXYZ123\nUNITS METRIC");
    to.alarm = Alarm::Visual;
    CHECK(described(from, to) == "CALLSIGN F-JXYZ123\nAND 2 MORE");
}

TEST_CASE(
    "settings changes page: nothing changed writes nothing, and neither does a short buffer") {
    const Settings from = defaults();
    char out[kSettingsChangesBytes] = "untouched";
    CHECK(describe_settings_changes(from, from, out, sizeof(out), true) == 0);
    CHECK(std::string(out) == "untouched");

    Settings to = from;
    to.units = Units::Metric;
    CHECK(describe_settings_changes(from, to, out, kSettingsChangesBytes - 1, true) == 0);
    CHECK(std::string(out) == "untouched");
}

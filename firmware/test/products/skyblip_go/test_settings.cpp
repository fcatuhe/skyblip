#include <cstring>
#include <initializer_list>
#include <string>

#include "core/comms/link_registry.h"
#include "core/power/battery.h"
#include "core/settings/address.h"
#include "core/settings/blob.h"
#include "core/util/cbor.h"
#include "core/util/crc32.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/settings.h"
#include "simulator/world/link_names.h"
#include "test/support/legacy_settings.h"
#include "test/support/settings_link.h"

using namespace skyblip;
using namespace skyblip::go;
using namespace skyblip::settings;

TEST_CASE("settings: defaults are valid") {
    Settings settings = defaults();
    CHECK(validate(settings) == Status::Ok);
    CHECK(int(settings.flown().aircraft_type) == kAircraftTypeLight);
}

TEST_CASE("settings: blob round-trips through version+crc framing") {
    Settings settings = defaults();
    settings.alarm = Alarm::Soft;
    settings.units = Units::Metric;
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings out;
    CHECK(from_blob(blob, blob_size(), out) == Status::Ok);
    CHECK(out.alarm == Alarm::Soft);
    CHECK(out.units == Units::Metric);
}

TEST_CASE("settings: the radar's range and plot are stored, and a new unit ships on 4 NM and ALL" *
          doctest::test_suite("main")) {
    Settings settings = defaults();
    CHECK(int(settings.range_step) == kDefaultRangeStep);
    CHECK(settings.plot == RadarPlot::All);

    settings.range_step = 0;
    settings.plot = RadarPlot::ToScale;
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings out;
    REQUIRE(from_blob(blob, blob_size(), out) == Status::Ok);
    CHECK(int(out.range_step) == 0);
    CHECK(out.plot == RadarPlot::ToScale);

    Settings past_the_last_ring = defaults();
    past_the_last_ring.range_step = kRangeStepCount;
    CHECK(validate(past_the_last_ring) == Status::OutOfRange);
    Settings no_such_plot = defaults();
    no_such_plot.plot = static_cast<RadarPlot>(2);
    CHECK(validate(no_such_plot) == Status::OutOfRange);
}

TEST_CASE("settings: the range is the glass's alone, and the link shows and sets the plot") {
    Settings settings = defaults();
    settings.plot = RadarPlot::ToScale;
    const std::string json = config_fields(settings, settings::address_of(0x3456));
    CHECK(json.find("range") == std::string::npos);

    int set_frames = 0;
    for (const simulator::link_names::Frame& frame : simulator::link_names::kFrames) {
        if (std::strcmp(frame.command, "set") != 0) continue;
        set_frames++;
        for (int i = 0; i < frame.count; i++)
            CHECK(std::string(frame.keys[i].name).find("range") == std::string::npos);
    }
    CHECK(set_frames == 1);
    CHECK(apply_patch(settings, "{\"plot\":\"all\",\"mode_s\":false}") == Status::Ok);
    CHECK(settings.plot == RadarPlot::All);
    CHECK_FALSE(settings.mode_s);
}

TEST_CASE("settings: a corrupted blob is detected (CRC), caller falls back") {
    Settings settings = defaults();
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    blob[3] ^= 0xFF;
    Settings out;
    CHECK(from_blob(blob, blob_size(), out) == Status::Crc);
}

TEST_CASE("settings: a sealed blob of an older layout is Unsupported") {
    Settings settings = defaults();
    uint8_t blob[blob_size()];
    settings::seal(kBlobVersionBeforePowerSwitch - 1, &settings, sizeof(Settings), blob,
                   sizeof(blob));
    Settings out;
    CHECK(from_blob(blob, blob_size(), out) == Status::Unsupported);
}

TEST_CASE("settings: the config fields and a set patch round-trip over the link") {
    Settings settings = defaults();
    CHECK(config_fields(settings, settings::address_of(0x3456)).find("\"aircraft_type\":1,") !=
          std::string::npos);

    const char* patch = "{\"aircraft_type\":4,\"alarm\":0,\"units\":1}";
    CHECK(apply_patch(settings, patch) == Status::Ok);
    CHECK(int(settings.flown().aircraft_type) == 4);
    CHECK(settings.alarm == Alarm::Off);
    CHECK(settings.units == Units::Metric);
}

TEST_CASE("settings: a set patch out of range is refused atomically") {
    Settings settings = defaults();
    uint8_t before = settings.flown().aircraft_type;
    const char* bad = "{\"aircraft_type\":99}";
    CHECK(apply_patch(settings, bad) == Status::OutOfRange);
    CHECK(settings.flown().aircraft_type == before);

    const char* past_loud = "{\"alarm\":4}";
    CHECK(apply_patch(settings, past_loud) == Status::OutOfRange);
    CHECK(settings.alarm == Alarm::Loud);
}

TEST_CASE("address: the prefix, then the serial the server signed" * doctest::test_suite("main")) {
    CHECK(address_of(0x0000) == 0x000000u);
    CHECK(address_of(0x012A) == 0x00012Au);
    CHECK(address_of(0xFFFF) == 0x00FFFFu);
    CHECK(int(kSkyblipManufacturerPrefix) == 0x00);
}

TEST_CASE("address: the table is a constant, not a field anything can hold") {
    CHECK(int(kSkyblipAddressMappingTable) == 58);
    const std::string json = config_fields(defaults(), address_of(0x0042));
    CHECK(json.find("\"address\":66,") != std::string::npos);
    CHECK(json.find("\"address_mapping_table\":58,") != std::string::npos);
}

TEST_CASE("address: a unit with no serial reports no address, and still its table") {
    const std::string json = config_fields(defaults(), std::nullopt);
    CHECK(json.find("\"address\"") == std::string::npos);
    CHECK(json.find("\"address_mapping_table\":58,") != std::string::npos);
}

TEST_CASE("settings: the battery trim is bounded at the boundary, in both framings") {
    Settings settings = defaults();
    CHECK(int(settings.battery_offset_mv) == 0);

    settings.battery_offset_mv = power::kCalibrationCeilingMv;
    CHECK(validate(settings) == Status::Ok);
    settings.battery_offset_mv = -power::kCalibrationCeilingMv;
    CHECK(validate(settings) == Status::Ok);
    settings.battery_offset_mv = power::kCalibrationCeilingMv + 1;
    CHECK(validate(settings) == Status::OutOfRange);
    settings.battery_offset_mv = -(power::kCalibrationCeilingMv + 1);
    CHECK(validate(settings) == Status::OutOfRange);

    Settings by_hand = defaults();
    REQUIRE(apply_patch(by_hand, "{\"battery_offset_mv\":-47}") == Status::Ok);
    CHECK(by_hand.battery_offset_manual);
    CHECK(int(by_hand.battery_offset_mv) == -47);
    CHECK_FALSE(defaults().battery_offset_manual);

    settings.battery_offset_mv = -47;
    uint8_t blob[blob_size()] = {0};
    to_blob(settings, blob, sizeof(blob));
    Settings out;
    REQUIRE(from_blob(blob, blob_size(), out) == Status::Ok);
    CHECK(int(out.battery_offset_mv) == -47);

    Settings impossible = settings;
    impossible.battery_offset_mv = 3000;
    to_blob(impossible, blob, sizeof(blob));
    CHECK(from_blob(blob, blob_size(), out) == Status::Invalid);
}

TEST_CASE("settings: the battery trim is set over the link and refused whole when it is not") {
    Settings settings = defaults();
    const char* trim = "{\"battery_offset_mv\":-40}";
    CHECK(apply_patch(settings, trim) == Status::Ok);
    CHECK(int(settings.battery_offset_mv) == -40);

    const char* far_out = "{\"alarm\":2,\"battery_offset_mv\":900}";
    CHECK(apply_patch(settings, far_out) == Status::OutOfRange);
    CHECK(int(settings.battery_offset_mv) == -40);
    CHECK(settings.alarm == Alarm::Loud);

    const char* wraps_to_zero = "{\"battery_offset_mv\":65536}";
    CHECK(apply_patch(settings, wraps_to_zero) == Status::OutOfRange);
    CHECK(int(settings.battery_offset_mv) == -40);
    const char* wraps_into_range = "{\"battery_offset_mv\":65576}";
    CHECK(apply_patch(settings, wraps_into_range) == Status::OutOfRange);
    CHECK(int(settings.battery_offset_mv) == -40);
}

TEST_CASE("settings: the frequency trim is bounded at the boundary, in both framings") {
    Settings settings = defaults();
    CHECK(int(settings.frequency_trim_e1_ppm) == 0);

    settings.frequency_trim_e1_ppm = kFrequencyTrimCeilingE1Ppm;
    CHECK(validate(settings) == Status::Ok);
    settings.frequency_trim_e1_ppm = -kFrequencyTrimCeilingE1Ppm;
    CHECK(validate(settings) == Status::Ok);
    settings.frequency_trim_e1_ppm = kFrequencyTrimCeilingE1Ppm + 1;
    CHECK(validate(settings) == Status::OutOfRange);
    settings.frequency_trim_e1_ppm = -(kFrequencyTrimCeilingE1Ppm + 1);
    CHECK(validate(settings) == Status::OutOfRange);

    settings.frequency_trim_e1_ppm = -37;
    REQUIRE(validate(settings) == Status::Ok);
    uint8_t blob[blob_size()] = {0};
    to_blob(settings, blob, sizeof(blob));
    Settings out;
    REQUIRE(from_blob(blob, blob_size(), out) == Status::Ok);
    CHECK(int(out.frequency_trim_e1_ppm) == -37);
}

TEST_CASE("settings: the frequency trim is set over the link and refused whole when it is not") {
    Settings settings = defaults();
    const char* set = "{\"frequency_trim_e1_ppm\":-25,\"alarm\":2}";
    REQUIRE(apply_patch(settings, set) == Status::Ok);
    CHECK(int(settings.frequency_trim_e1_ppm) == -25);
    CHECK(settings.alarm == Alarm::Soft);

    const char* far = "{\"frequency_trim_e1_ppm\":5000,\"alarm\":3}";
    CHECK(apply_patch(settings, far) == Status::OutOfRange);
    CHECK(int(settings.frequency_trim_e1_ppm) == -25);
    CHECK(settings.alarm == Alarm::Soft);

    const char* wrapped = "{\"frequency_trim_e1_ppm\":65536}";
    CHECK(apply_patch(settings, wrapped) == Status::OutOfRange);
    CHECK(int(settings.frequency_trim_e1_ppm) == -25);

    CHECK(config_fields(settings, settings::address_of(0x3456)).find("frequency_trim") ==
          std::string::npos);
}

TEST_CASE("settings: a blob from a version this firmware never wrote is refused") {
    Settings settings = defaults();
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    blob[0] = kBlobVersion + 1;
    Settings out;
    CHECK(from_blob(blob, blob_size(), out) == Status::Unsupported);
}

TEST_CASE("settings: the config reply offers nothing the firmware does not read") {
    Settings settings = defaults();
    const std::string json = config_fields(settings, settings::address_of(0x3456));
    CHECK(json.find("region") == std::string::npos);
    CHECK(json.find("rotation") == std::string::npos);
    CHECK(json.find("power_save") == std::string::npos);
    CHECK(json.find("page_mask") == std::string::npos);
    CHECK(json.find("stealth") == std::string::npos);
    CHECK(json.find("gyro") == std::string::npos);
    CHECK(json.find("callsign") != std::string::npos);
    CHECK(json.find("units") != std::string::npos);
    CHECK(json.find("battery_offset_mv") == std::string::npos);
    const char* metric = "{\"units\":1}";
    CHECK(apply_patch(settings, metric) == Status::Ok);
    CHECK(settings.units == Units::Metric);
    const char* nautical = "{\"units\":0}";
    CHECK(apply_patch(settings, nautical) == Status::Ok);
    CHECK(settings.units == Units::Nautical);

    uint8_t stale[24];
    cbor::Writer writer(stale, sizeof(stale));
    writer.add_code(link::kCommandKey, link::Command::Set);
    writer.add_boolean(5, false);
    writer.add_unsigned(6, 0);
    writer.add_code(link::set_key::kAlarm, Alarm::Soft);
    writer.add_unsigned(40, 3);
    writer.add_boolean(41, true);
    const int stale_bytes = writer.finish();
    CHECK(apply_settings(settings, cbor::Reader(ConstByteSpan(
                                       stale, static_cast<size_t>(stale_bytes)))) == Status::Ok);
    CHECK(settings.alarm == Alarm::Soft);
}

TEST_CASE("settings: a callsign is what the glass can draw, and a patch that is not is refused") {
    Settings settings = defaults();
    const char* ok = "{\"callsign\":\"G-ABCD\"}";
    CHECK(apply_patch(settings, ok) == Status::Ok);
    CHECK(std::string(settings.flown().callsign) == "G-ABCD");

    Settings bad = settings;
    bad.flown().callsign[2] = 0x07;
    CHECK(validate(bad) == Status::Invalid);

    const char* full = "{\"callsign\":\"123456789\"}";
    CHECK(apply_patch(settings, full) == Status::Ok);
    CHECK(std::string(settings.flown().callsign) == "123456789");
}

TEST_CASE("settings: a callsign longer than the field is refused, not cut to fit") {
    Settings settings = defaults();
    const char* ten = "{\"callsign\":\"1234567890\"}";
    CHECK(apply_patch(settings, ten) == Status::OutOfRange);
    CHECK(std::string(settings.flown().callsign).empty());
}

TEST_CASE("settings: a callsign is only what the menu can type, so a comma or a star is refused") {
    for (const char* patch :
         {"{\"callsign\":\"D,KXYZ\"}", "{\"callsign\":\"D*KXYZ\"}", "{\"callsign\":\"$DKXYZ\"}",
          "{\"callsign\":\"D!KXYZ\"}", "{\"callsign\":\"d-kxyz\"}"}) {
        CAPTURE(patch);
        Settings settings = defaults();
        CHECK(apply_patch(settings, patch) == Status::Invalid);
        CHECK(std::string(settings.flown().callsign).empty());
    }
}

TEST_CASE("settings: a type or an alarm is refused before it is narrowed, never stored wrapped") {
    for (const char* patch : {"{\"aircraft_type\":260}", "{\"alarm\":256}"}) {
        CAPTURE(patch);
        Settings settings = defaults();
        CHECK(apply_patch(settings, patch) == Status::OutOfRange);
        CHECK(int(settings.flown().aircraft_type) == int(defaults().flown().aircraft_type));
        CHECK(int(settings.alarm) == int(defaults().alarm));
    }
    for (const char* patch : {"{\"aircraft_type\":-252}", "{\"alarm\":-253}"}) {
        CAPTURE(patch);
        Settings settings = defaults();
        CHECK(apply_patch(settings, patch) == Status::Invalid);
        CHECK(int(settings.flown().aircraft_type) == int(defaults().flown().aircraft_type));
        CHECK(int(settings.alarm) == int(defaults().alarm));
    }
}

TEST_CASE("settings: a patch that names an identity changes nothing and refuses nothing") {
    Settings settings = defaults();
    const char* icao = "{\"address\":14488116,\"address_mapping_table\":5,\"alarm\":2}";
    CHECK(apply_patch(settings, icao) == Status::Ok);
    CHECK(settings.alarm == Alarm::Soft);

    const std::string json = config_fields(settings, 0x5B7E57);
    CHECK(json.find("\"address\":5996119,") != std::string::npos);
    CHECK(json.find("\"address_mapping_table\":58,") != std::string::npos);
}

TEST_CASE(
    "settings: the aircraft address is set over the link, cleared by 0, and refused whole past 24 "
    "bits") {
    Settings settings = defaults();
    CHECK(settings.flown().aircraft_address == kAircraftAddressUnset);
    CHECK(config_fields(settings, std::nullopt).find("\"aircraft_address\":0,") !=
          std::string::npos);

    CHECK(apply_patch(settings, "{\"aircraft_address\":3958150}") == Status::Ok);
    CHECK(settings.flown().aircraft_address == 0x3C6586u);
    CHECK(config_fields(settings, std::nullopt).find("\"aircraft_address\":3958150,") !=
          std::string::npos);

    CHECK(apply_patch(settings, "{\"aircraft_type\":4,\"aircraft_address\":16777216}") ==
          Status::OutOfRange);
    CHECK(settings.flown().aircraft_address == 0x3C6586u);
    CHECK(int(settings.flown().aircraft_type) == int(kAircraftTypeLight));
    CHECK(apply_patch(settings, "{\"aircraft_address\":16777214}") == Status::Ok);
    CHECK(settings.flown().aircraft_address == 0xFFFFFEu);

    uint8_t blob[list_blob_size()];
    list_to_blob(settings, blob, sizeof(blob));
    Settings loaded;
    REQUIRE(list_from_blob(blob, list_blob_size(), loaded) == Status::Ok);
    CHECK(loaded.flown().aircraft_address == 0xFFFFFEu);

    CHECK(apply_patch(settings, "{\"aircraft_address\":0}") == Status::Ok);
    CHECK(settings.flown().aircraft_address == kAircraftAddressUnset);

    settings.flown().aircraft_address = 0x1000000;
    CHECK(validate(settings) == Status::OutOfRange);
}

TEST_CASE("settings: a v0.8.0 blob keeps its settings and comes up switched by the button" *
          doctest::test_suite("main")) {
    LegacySettings shipped;
    std::memcpy(shipped.callsign, "DEABC", 6);
    shipped.battery_offset_mv = 40;
    shipped.power_switch = static_cast<power::Switch>(0xa5);
    uint8_t blob[kLegacyBlobBytes];
    seal_legacy(shipped, kBlobVersionBeforePowerSwitch, kPayloadBeforeFlarmId, blob, sizeof(blob));

    Settings out;
    REQUIRE(from_blob(blob, settings::blob_bytes(kPayloadBeforeFlarmId), out) == Status::Ok);
    CHECK(std::string(out.flown().callsign) == "DEABC");
    CHECK(out.battery_offset_mv == 40);
    CHECK(out.power_switch == power::Switch::Button);
    CHECK(out.flown().flarm_id == kFlarmIdUnset);
}

TEST_CASE("settings: a version 15 blob keeps its settings and comes up with no FLARM ID" *
          doctest::test_suite("main")) {
    LegacySettings shipped;
    std::memcpy(shipped.callsign, "DEABC", 6);
    shipped.power_switch = power::Switch::Cable;
    shipped.flarm_id = 0xDD1234;
    uint8_t blob[kLegacyBlobBytes];
    seal_legacy(shipped, kBlobVersionBeforeFlarmId, kPayloadBeforeFlarmId, blob, sizeof(blob));

    Settings out = defaults();
    out.flown().flarm_id = 0xABCDEF;
    REQUIRE(from_blob(blob, settings::blob_bytes(kPayloadBeforeFlarmId), out) == Status::Ok);
    CHECK(std::string(out.flown().callsign) == "DEABC");
    CHECK(out.power_switch == power::Switch::Cable);
    CHECK(out.flown().flarm_id == kFlarmIdUnset);
}

TEST_CASE("settings: a version 16 blob keeps its settings and comes up showing Mode S" *
          doctest::test_suite("main")) {
    LegacySettings shipped;
    std::memcpy(shipped.callsign, "DEABC", 6);
    shipped.flarm_id = 0xDD1234;
    shipped.mode_s = false;
    uint8_t blob[kLegacyBlobBytes];
    seal_legacy(shipped, kBlobVersionBeforeModeS, kPayloadBeforeModeS, blob, sizeof(blob));

    Settings out = defaults();
    out.mode_s = false;
    REQUIRE(from_blob(blob, settings::blob_bytes(kPayloadBeforeModeS), out) == Status::Ok);
    CHECK(std::string(out.flown().callsign) == "DEABC");
    CHECK(out.flown().flarm_id == 0xDD1234u);
    CHECK(out.mode_s);
}

TEST_CASE("settings: Mode S turned off is stored") {
    Settings settings = defaults();
    REQUIRE(settings.mode_s);
    settings.mode_s = false;
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings loaded;
    REQUIRE(from_blob(blob, blob_size(), loaded) == Status::Ok);
    CHECK_FALSE(loaded.mode_s);
}

TEST_CASE("settings: the FLARM ID is stored, and a new unit ships with none" *
          doctest::test_suite("main")) {
    Settings settings = defaults();
    CHECK(settings.flown().flarm_id == kFlarmIdUnset);
    CHECK(apply_patch(settings, "{\"flarm_id\":14488116}") == Status::Ok);
    CHECK(settings.flown().flarm_id == 0xDD1234u);

    uint8_t blob[list_blob_size()];
    list_to_blob(settings, blob, sizeof(blob));
    Settings loaded;
    REQUIRE(list_from_blob(blob, list_blob_size(), loaded) == Status::Ok);
    CHECK(loaded.flown().flarm_id == 0xDD1234u);

    CHECK(apply_patch(settings, "{\"flarm_id\":16777216}") == Status::OutOfRange);
    CHECK(settings.flown().flarm_id == 0xDD1234u);
    CHECK(apply_patch(settings, "{\"flarm_id\":0}") == Status::Ok);
    CHECK(settings.flown().flarm_id == kFlarmIdUnset);
}

TEST_CASE("settings: a FLARM ID other than the one the Go hears aboard is refused, a clear never") {
    Settings settings = defaults();
    CHECK(apply_patch(settings, "{\"flarm_id\":14488117}", std::nullopt, 0xDD1234u) ==
          Status::Mismatch);
    CHECK(settings.flown().flarm_id == kFlarmIdUnset);
    CHECK(apply_patch(settings, "{\"flarm_id\":14488116}", std::nullopt, 0xDD1234u) == Status::Ok);
    CHECK(apply_patch(settings, "{\"flarm_id\":0}", std::nullopt, 0xDD1235u) == Status::Ok);
    CHECK(settings.flown().flarm_id == kFlarmIdUnset);
}

TEST_CASE("settings: the power switch is stored, and a new unit ships on the button" *
          doctest::test_suite("main")) {
    Settings settings = defaults();
    CHECK(settings.power_switch == power::Switch::Button);

    settings.power_switch = power::Switch::Cable;
    uint8_t blob[blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings out;
    REQUIRE(from_blob(blob, blob_size(), out) == Status::Ok);
    CHECK(out.power_switch == power::Switch::Cable);

    settings.power_switch = static_cast<power::Switch>(2);
    CHECK(validate(settings) == Status::OutOfRange);
}

TEST_CASE("settings: the power switch is set over the link and refused whole past cable") {
    Settings settings = defaults();
    CHECK(apply_patch(settings, "{\"power_switch\":1}") == Status::Ok);
    CHECK(settings.power_switch == power::Switch::Cable);
    CHECK(apply_patch(settings, "{\"power_switch\":2,\"units\":1}") == Status::OutOfRange);
    CHECK(settings.power_switch == power::Switch::Cable);
    CHECK(settings.units == Units::Nautical);
    CHECK(apply_patch(settings, "{\"power_switch\":0}") == Status::Ok);
    CHECK(settings.power_switch == power::Switch::Button);
}

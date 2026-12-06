#include <cstring>
#include <string>

#include "core/settings/blob.h"
#include "doctest/doctest.h"
#include "products/common/services/config_link.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/settings.h"
#include "test/support/legacy_settings.h"
#include "test/support/product_rig.h"
#include "test/support/stored_settings.h"
#include "test/support/update_rig.h"

using namespace skyblip;

namespace {

using common::ConfigLinkService;

constexpr events::BluetoothAddress kPairedBravo{1, {0x2A, 0x3F, 0x11, 0x22, 0x33, 0xC4}};

go::LegacySettings shipped_settings() {
    go::LegacySettings shipped;
    std::memcpy(shipped.callsign, "D-KXYZ", 7);
    shipped.aircraft_address = 0x3C6586;
    shipped.bravo = kPairedBravo;
    return shipped;
}

void keep_shipped(Rig& rig, const char* key) {
    uint8_t blob[go::kLegacyBlobBytes];
    go::seal_legacy(shipped_settings(), go::kBlobVersionBeforeAircraftList,
                    sizeof(go::LegacySettings), blob, sizeof(blob));
    REQUIRE(rig.platform.key_value().write(key, blob, sizeof(blob)) == Status::Ok);
}

void set_callsign_over_the_link(Rig& rig, const char* callsign) {
    rig.seconds(3, 0, 0);
    rig.raise_link();
    const std::string json = std::string("{\"command\":\"set\",\"callsign\":\"") + callsign + "\"}";
    rig.send(json.c_str());
    rig.run_for(200);
    rig.product.config_link().config().confirm();
    rig.run_for(3000);
}

go::Aircraft named(const char* callsign, uint32_t address) {
    go::Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, go::kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    return aircraft;
}

go::Settings two_aircraft() {
    go::Settings settings = go::defaults();
    settings.units = go::Units::Metric;
    settings.flown() = named("D-EFLY", 0x3C0001);
    REQUIRE(go::add_aircraft(settings, named("F-JXYZ", 0x3C0002), true) == Status::Ok);
    return settings;
}

void keep(Rig& rig, const char* key, const go::Settings& settings, bool list) {
    uint8_t blob[ConfigLinkService::kBlobBytes];
    const size_t bytes = list ? go::list_blob_size() : go::blob_size();
    if (list)
        go::list_to_blob(settings, blob, sizeof(blob));
    else
        go::to_blob(settings, blob, sizeof(blob));
    REQUIRE(rig.platform.key_value().write(key, blob, bytes) == Status::Ok);
}

bool reads_as_a_shipped_image(Rig& rig, const char* key, uint8_t& version) {
    uint8_t blob[go::kShippedSettingsReadBytes];
    size_t count = 0;
    if (rig.platform.key_value().read(key, blob, sizeof(blob), count) != Status::Ok) return false;
    version = settings::blob_version(blob);
    return settings::sealed(blob, count);
}

}

TEST_CASE(
    "settings records: a shipped image reverted to reads this image's settings as newer, "
    "within its 64 bytes" *
    doctest::test_suite("main")) {
    Rig rig;
    keep_shipped(rig, ConfigLinkService::kSettingsKey);
    keep_shipped(rig, ConfigLinkService::kPriorSettingsKey);
    REQUIRE(rig.setup() == Status::Ok);
    set_callsign_over_the_link(rig, "F-JABC");
    REQUIRE(std::string(rig.settings().flown().callsign) == "F-JABC");

    uint8_t version = 0;
    REQUIRE(reads_as_a_shipped_image(rig, ConfigLinkService::kSettingsKey, version));
    CHECK(version > go::kBlobVersionBeforeAircraftList);

    go::Settings prior = go::defaults();
    uint8_t blob[go::kLegacyBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read(ConfigLinkService::kPriorSettingsKey, blob, sizeof(blob),
                                          count) == Status::Ok);
    REQUIRE(go::from_blob(blob, count, prior) == Status::Ok);
    CHECK(std::string(prior.flown().callsign) == "D-KXYZ");
    CHECK(prior.flown().aircraft_address == 0x3C6586u);
    CHECK(prior.bravo == kPairedBravo);
}

TEST_CASE("settings records: a shipped blob alone moves its aircraft into the list record" *
          doctest::test_suite("main")) {
    Rig rig;
    keep_shipped(rig, ConfigLinkService::kSettingsKey);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().settings_fallback() == settings::Fallback::None);
    CHECK(std::string(rig.settings().flown().callsign) == "D-KXYZ");
    CHECK(rig.settings().bravo == kPairedBravo);

    set_callsign_over_the_link(rig, "F-JABC");
    Rebooted after(rig, kRunning, true);
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(after.rig.product.config_link().settings_fallback() == settings::Fallback::None);
    CHECK(std::string(after.rig.settings().flown().callsign) == "F-JABC");
    CHECK(after.rig.settings().flown().aircraft_address == 0x3C6586u);
    CHECK(after.rig.settings().bravo == kPairedBravo);
}

TEST_CASE(
    "settings records: a list written before its settings failed is kept, settings from "
    "the shipped blob") {
    Rig rig;
    keep_shipped(rig, ConfigLinkService::kSettingsKey);
    keep(rig, ConfigLinkService::kListKey, two_aircraft(), true);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().settings_fallback() == settings::Fallback::None);
    CHECK(rig.settings().aircraft_count == 2);
    CHECK(std::string(rig.settings().flown().callsign) == "F-JXYZ");
    CHECK(rig.settings().bravo == kPairedBravo);
}

TEST_CASE("settings records: a list kept without any settings record is still the list") {
    Rig rig;
    keep(rig, ConfigLinkService::kListKey, two_aircraft(), true);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.settings().aircraft_count == 2);
    CHECK(rig.settings().units == go::Units::Nautical);
}

TEST_CASE("settings records: current settings with their list missing say so, on one aircraft" *
          doctest::test_suite("main")) {
    Rig rig;
    keep(rig, ConfigLinkService::kSettingsKey, two_aircraft(), false);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().settings_fallback() == settings::Fallback::Defaults);
    CHECK(rig.settings().units == go::Units::Metric);
    CHECK(rig.settings().aircraft_count == 1);
}

TEST_CASE("settings records: a change writes each record that changed, once") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    set_callsign_over_the_link(rig, "F-JABC");
    platform::host::KeyValueStore& store = rig.platform.key_value();
    CHECK(store.writes_of(ConfigLinkService::kListKey) == 1);
    CHECK(store.writes_of(ConfigLinkService::kSettingsKey) == 1);

    rig.settings().alarm = go::Alarm::Soft;
    rig.product.config_link().config().note_settings_changed();
    rig.run_for(3000);
    CHECK(store.writes_of(ConfigLinkService::kListKey) == 1);
    CHECK(store.writes_of(ConfigLinkService::kSettingsKey) == 2);

    go::Settings stored;
    REQUIRE(stored_go_settings(store, stored));
    CHECK(stored == rig.settings());
}

TEST_CASE("settings records: an install keeps both records for a revert" *
          doctest::test_suite("main")) {
    Rig rig;
    stage_versions(rig);
    keep(rig, ConfigLinkService::kSettingsKey, two_aircraft(), false);
    keep(rig, ConfigLinkService::kListKey, two_aircraft(), true);
    REQUIRE(rig.setup() == Status::Ok);
    install_and_swap(rig);
    REQUIRE(rig.platform.dfu().triggered == 1);

    uint8_t blob[ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read(ConfigLinkService::kPriorListKey, blob, sizeof(blob),
                                          count) == Status::Ok);
    go::Settings prior = go::defaults();
    REQUIRE(go::list_from_blob(blob, count, prior) == Status::Ok);
    CHECK(prior.aircraft_count == 2);
    CHECK(rig.platform.key_value().read(ConfigLinkService::kPriorSettingsKey, blob, sizeof(blob),
                                        count) == Status::Ok);
}

TEST_CASE("settings records: a newer list layout loads the prior list and is never written over" *
          doctest::test_suite("main")) {
    Rig rig;
    keep(rig, ConfigLinkService::kSettingsKey, two_aircraft(), false);
    uint8_t newer[settings::blob_bytes(40)];
    uint8_t payload[40] = {};
    settings::seal(go::kListBlobVersion + 1, payload, sizeof(payload), newer, sizeof(newer));
    REQUIRE(rig.platform.key_value().write(ConfigLinkService::kListKey, newer, sizeof(newer)) ==
            Status::Ok);
    keep(rig, ConfigLinkService::kPriorListKey, two_aircraft(), true);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().settings_fallback() == settings::Fallback::Prior);
    CHECK(rig.settings().aircraft_count == 2);

    set_callsign_over_the_link(rig, "N12345");
    uint8_t stored[ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read(ConfigLinkService::kListKey, stored, sizeof(stored),
                                          count) == Status::Ok);
    CHECK(count == sizeof(newer));
    CHECK(std::memcmp(stored, newer, sizeof(newer)) == 0);
    REQUIRE(rig.platform.key_value().read(ConfigLinkService::kPriorListKey, stored, sizeof(stored),
                                          count) == Status::Ok);
    go::Settings prior = go::defaults();
    REQUIRE(go::list_from_blob(stored, count, prior) == Status::Ok);
    CHECK(std::string(prior.flown().callsign) == "N12345");
}

TEST_CASE(
    "settings records: the channel choice, the settings and the list each keep their own "
    "record across a reboot" *
    doctest::test_suite("main")) {
    Rig rig;
    keep_shipped(rig, ConfigLinkService::kSettingsKey);
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds(3, 0, 0);
    rig.raise_link();
    rig.send("{\"command\":\"set\",\"firmware_channel\":\"beta\",\"firmware_channel_at\":7}");
    rig.run_for(3000);
    set_callsign_over_the_link(rig, "F-JABC");

    platform::host::KeyValueStore& store = rig.platform.key_value();
    CHECK(store.writes_of(ConfigLinkService::kChannelKey) == 1);
    CHECK(store.writes_of(ConfigLinkService::kListKey) == 2);
    uint8_t version = 0;
    REQUIRE(reads_as_a_shipped_image(rig, ConfigLinkService::kSettingsKey, version));
    CHECK(version == go::kBlobVersion);

    Rebooted after(rig, kRunning, true);
    REQUIRE(after.rig.setup() == Status::Ok);
    CHECK(after.rig.product.config_link().settings_fallback() == settings::Fallback::None);
    CHECK(after.rig.product.config_link().config().firmware_channel() ==
          dfu::ChannelChoice{dfu::Channel::Beta, 7});
    CHECK(std::string(after.rig.settings().flown().callsign) == "F-JABC");
    CHECK(after.rig.settings().bravo == kPairedBravo);
}

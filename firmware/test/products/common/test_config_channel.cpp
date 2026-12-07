#include <string>

#include "doctest/doctest.h"
#include "hardware/platform/host/link.h"
#include "products/skyblip_bravo/settings_store.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/settings_link.h"

using namespace skyblip;

namespace {

constexpr const char* kTaken = "{\"command\":\"acknowledgement\",\"acknowledge\":true}";

std::string refused(const char* reason) {
    return std::string("{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"") +
           reason + "\"}";
}

struct GoBench {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    go::SettingsStore store{settings, kTestActivation, kNoOwnTransponder, kNothingAboard};
    common::ConfigService config{link, store};

    GoBench() {
        link.raise_link(1);
        config.set_flight_state(flight::FlightState::Ground);
    }

    std::string send(const char* json) {
        config.on_rx(config_frame(json));
        return link_text(link.last().bytes);
    }
};

struct BravoBench {
    platform::host::Link link;
    bravo::Settings settings = bravo::defaults();
    bravo::SettingsStore store{settings};
    common::ConfigService config{link, store};

    BravoBench() {
        link.raise_link(1);
        config.set_flight_state(flight::FlightState::Ground);
    }

    std::string send(const char* json) {
        config.on_rx(config_frame(json));
        return link_text(link.last().bytes);
    }
};

}

TEST_CASE("firmware channel: a Go and a Bravo that hold no choice report none, and no time") {
    GoBench go;
    const std::string go_config = go.send("{\"command\":\"get\"}");
    CHECK(go_config.find("\"power_switch\":\"button\",\"firmware_channel\":\"none\",\"plot\"") !=
          std::string::npos);
    CHECK(go_config.find("firmware_channel_at") == std::string::npos);

    BravoBench bravo;
    const std::string bravo_config = bravo.send("{\"command\":\"get\"}");
    CHECK(bravo_config.find("\"firmware_channel\":\"none\"}") != std::string::npos);
    CHECK(bravo_config.find("firmware_channel_at") == std::string::npos);
}

TEST_CASE("firmware channel: the Go takes a channel set alone at once, with nothing to confirm") {
    GoBench bench;

    const std::string reply = bench.send(
        "{\"command\":\"set\",\"firmware_channel\":\"beta\",\"firmware_channel_at\":1767225600}");

    CHECK(reply == kTaken);
    CHECK(bench.config.pending() == common::Pending::None);
    CHECK(bench.config.settings_dirty());
    CHECK(bench.send("{\"command\":\"get\"}")
              .find("\"firmware_channel\":\"beta\",\"firmware_channel_at\":1767225600,\"plot\"") !=
          std::string::npos);
}

TEST_CASE(
    "firmware channel: the Bravo takes a channel set alone at once, with nothing to confirm") {
    BravoBench bench;

    CHECK(bench.send("{\"command\":\"set\",\"firmware_channel\":\"development\"}") == kTaken);

    CHECK(bench.config.pending() == common::Pending::None);
    const std::string config = bench.send("{\"command\":\"get\"}");
    CHECK(config.find("\"firmware_channel\":\"development\"}") != std::string::npos);
}

TEST_CASE("firmware channel: a channel set without asking leaves the browser untrusted") {
    GoBench bench;
    bench.send("{\"command\":\"set\",\"firmware_channel\":\"release\"}");

    bench.send("{\"command\":\"set\",\"callsign\":\"F-JXYZ\"}");

    CHECK(bench.config.pending() == common::Pending::Set);
    CHECK(std::string(bench.settings.flown().callsign).empty());
}

TEST_CASE("firmware channel: a set that mixes the channel with a setting is refused whole") {
    GoBench bench;

    CHECK(bench.send("{\"command\":\"set\",\"units\":\"metric\",\"firmware_channel\":\"beta\"}") ==
          refused("invalid"));
    CHECK(bench.send("{\"command\":\"set\",\"panel_drive\":\"held\","
                     "\"firmware_channel_at\":1767225600}") == refused("invalid"));

    CHECK(bench.config.pending() == common::Pending::None);
    CHECK(bench.settings.units == go::Units::Nautical);
    CHECK(bench.settings.panel_drive == ports::PanelDrive::Standard);
    CHECK(bench.config.firmware_channel() == dfu::ChannelChoice{});
}

TEST_CASE(
    "firmware channel: a time without a channel, or a channel the firmware lacks, is refused") {
    GoBench bench;

    CHECK(bench.send("{\"command\":\"set\",\"firmware_channel_at\":1767225600}") ==
          refused("invalid"));
    CHECK(bench.send("{\"command\":\"set\",\"firmware_channel\":4}") == refused("out_of_range"));

    CHECK(bench.config.firmware_channel() == dfu::ChannelChoice{});
    CHECK_FALSE(bench.config.settings_dirty());
}

TEST_CASE("firmware channel: the defaults reply leaves the channel out, so a reset keeps it") {
    GoBench bench;
    bench.send("{\"command\":\"set\",\"firmware_channel\":\"beta\",\"firmware_channel_at\":7}");

    const std::string defaults = bench.send("{\"command\":\"defaults\"}");

    CHECK(defaults.find("firmware_channel") == std::string::npos);
    bench.store.restore_defaults();
    CHECK(bench.config.firmware_channel() == dfu::ChannelChoice{dfu::Channel::Beta, 7});
}

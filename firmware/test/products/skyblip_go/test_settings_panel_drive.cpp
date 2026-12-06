#include <cstring>
#include <string>

#include "core/settings/blob.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/link.h"
#include "products/skyblip_go/pages/settings_changes.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/legacy_settings.h"
#include "test/support/settings_link.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

std::string store_fields(Settings& settings, bool shipped,
                         ports::PanelDrive panel_drive = ports::PanelDrive::Standard) {
    SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    store.fit_panel_drive(panel_drive);
    uint8_t frame[256];
    cbor::Writer writer(frame, sizeof(frame));
    writer.add_code(link::kCommandKey, shipped ? link::Command::Defaults : link::Command::Config);
    if (shipped)
        store.write_default_fields(writer);
    else
        store.write_fields(writer, std::nullopt);
    const int bytes = writer.finish();
    return link_text(std::string(reinterpret_cast<const char*>(frame), static_cast<size_t>(bytes)));
}

}

TEST_CASE("panel drive: a new unit ships on the standard drive, and the config reply names it") {
    Settings settings = defaults();
    CHECK(settings.panel_drive == ports::PanelDrive::Standard);
    settings.panel_drive = ports::PanelDrive::Held;
    CHECK(store_fields(settings, false).find("\"panel_drive\":\"held\"") != std::string::npos);
    CHECK(store_fields(settings, true).find("\"panel_drive\":\"standard\"") != std::string::npos);
}

TEST_CASE(
    "panel drive: a panel that fades unpowered ships on the held drive, and back to defaults keeps "
    "it") {
    Settings settings = defaults();
    CHECK(store_fields(settings, true, ports::PanelDrive::Held).find("\"panel_drive\":\"held\"") !=
          std::string::npos);

    SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    store.fit_panel_drive(ports::PanelDrive::Held);
    store.restore_defaults();
    CHECK(settings.panel_drive == ports::PanelDrive::Held);
}

TEST_CASE("panel drive: set over the link, stored, and a drive the firmware lacks is refused") {
    Settings settings = defaults();
    CHECK(apply_patch(settings, "{\"panel_drive\":1}") == Status::Ok);
    CHECK(settings.panel_drive == ports::PanelDrive::Held);

    uint8_t blob[go::blob_size()];
    to_blob(settings, blob, sizeof(blob));
    Settings loaded;
    REQUIRE(from_blob(blob, blob_size(), loaded) == Status::Ok);
    CHECK(loaded.panel_drive == ports::PanelDrive::Held);

    CHECK(apply_patch(settings, "{\"panel_drive\":2}") == Status::OutOfRange);
    CHECK(settings.panel_drive == ports::PanelDrive::Held);
}

TEST_CASE(
    "panel drive: a version 17 blob keeps its settings and comes up on the panel's default drive, "
    "whatever the padding after mode_s held" *
    doctest::test_suite("main")) {
    LegacySettings shipped;
    std::memcpy(shipped.callsign, "DEABC", 6);
    shipped.mode_s = false;
    shipped.panel_drive = static_cast<ports::PanelDrive>(0xA5);
    uint8_t blob[kLegacyBlobBytes];
    seal_legacy(shipped, kBlobVersionBeforePanelDrive, sizeof(LegacySettings), blob, sizeof(blob));

    Settings out = defaults();
    REQUIRE(from_blob(blob, kLegacyBlobBytes, out) == Status::Ok);
    CHECK(std::string(out.flown().callsign) == "DEABC");
    CHECK_FALSE(out.mode_s);
    CHECK(out.panel_drive == ports::PanelDrive::Standard);

    Settings fading = defaults();
    fading.panel_drive = ports::PanelDrive::Held;
    REQUIRE(from_blob(blob, kLegacyBlobBytes, fading) == Status::Ok);
    CHECK(fading.panel_drive == ports::PanelDrive::Held);
}

TEST_CASE(
    "panel drive: a drive a beta stored and this firmware dropped turns to the panel's default, "
    "and the rest stays") {
    Settings stored = defaults();
    stored.units = Units::Metric;
    stored.panel_drive = static_cast<ports::PanelDrive>(2);
    uint8_t blob[go::blob_size()];
    to_blob(stored, blob, sizeof(blob));

    Settings out = defaults();
    out.panel_drive = ports::PanelDrive::Held;
    REQUIRE(from_blob(blob, blob_size(), out) == Status::Ok);
    CHECK(out.panel_drive == ports::PanelDrive::Held);
    CHECK(out.units == Units::Metric);
}

TEST_CASE("panel drive: the glass asks the pilot to confirm the drive by its name") {
    const Settings from = defaults();
    Settings to = from;
    to.panel_drive = ports::PanelDrive::Held;
    char out[kSettingsChangesBytes];
    const int written = describe_settings_changes(from, to, out, sizeof(out), true);
    CHECK(std::string(out, static_cast<size_t>(written)) == "SCREEN POWERED");
}

namespace {

struct SetBench {
    platform::host::Link link;
    Settings settings = defaults();
    SettingsStore store{settings, kTestActivation, kNoOwnTransponder, kNothingAboard};
    common::ConfigService config{link, store};

    SetBench() {
        link.raise_link(1);
        config.set_flight_state(flight::FlightState::Ground);
    }

    std::string send(const char* json) {
        config.on_rx(config_frame(json));
        return link_text(link.last().bytes);
    }
};

}

TEST_CASE("panel drive: a change of the drive alone is applied at once, with nothing to confirm") {
    SetBench bench;

    const std::string reply = bench.send("{\"command\":\"set\",\"panel_drive\":\"held\"}");

    CHECK(bench.config.pending() == common::Pending::None);
    CHECK(bench.settings.panel_drive == ports::PanelDrive::Held);
    CHECK(reply == "{\"command\":\"acknowledgement\",\"acknowledge\":true}");
}

TEST_CASE("panel drive: a change applied without asking leaves the browser untrusted") {
    SetBench bench;
    bench.send("{\"command\":\"set\",\"panel_drive\":\"held\"}");

    bench.send("{\"command\":\"set\",\"callsign\":\"F-JXYZ\"}");

    CHECK(bench.config.pending() == common::Pending::Set);
    CHECK(std::string(bench.settings.flown().callsign).empty());
}

TEST_CASE("panel drive: a change that touches another setting still asks the pilot for both") {
    SetBench bench;

    bench.send("{\"command\":\"set\",\"panel_drive\":\"held\",\"units\":\"metric\"}");

    CHECK(bench.config.pending() == common::Pending::Set);
    CHECK(bench.settings.panel_drive == ports::PanelDrive::Standard);
    bench.config.confirm();
    CHECK(bench.settings.panel_drive == ports::PanelDrive::Held);
    CHECK(bench.settings.units == Units::Metric);
}

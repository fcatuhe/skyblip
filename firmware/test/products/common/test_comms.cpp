#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "core/comms/link_registry.h"
#include "core/events/link.h"
#include "core/util/cbor.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/link.h"
#include "ports/dfu.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/config_frame.h"

using namespace skyblip;
using namespace skyblip::comms;
using namespace skyblip::common;

TEST_CASE("comms: get returns current config on the Config endpoint" *
          doctest::test_suite("main")) {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    link.clear();
    config.on_rx(config_frame("{\"command\":\"get\"}"));
    REQUIRE(link.sent.size() == 1);
    CHECK(link.last_on(events::Endpoint::Config));
    CHECK(link_text(link.last().bytes).find("config") != std::string::npos);
}

TEST_CASE("comms: defaults answers the settings a new unit ships on, and never an aircraft") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    settings.flown().aircraft_type = 7;
    settings.alarm = go::Alarm::Soft;
    std::memcpy(settings.flown().callsign, "D-KXYZ", 7);
    settings.flown().aircraft_address = 0x3C6586;
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);

    config.on_rx(config_frame("{\"command\":\"defaults\"}"));
    const std::string body = link_text(link.last().bytes);
    CHECK(body ==
          "{\"command\":\"defaults\",\"units\":\"nautical\",\"alarm\":\"loud\","
          "\"panel_drive\":\"standard\",\"power_switch\":\"button\",\"plot\":\"all\","
          "\"mode_s\":true}");

    const std::string set = "{\"command\":\"set\"" + body.substr(body.find(','));
    config.on_rx(config_frame(set.c_str()));
    config.confirm();
    const go::Settings shipped = go::defaults();
    CHECK(settings.alarm == shipped.alarm);
    CHECK(settings.flown().aircraft_type == 7);
    CHECK(std::string(settings.flown().callsign) == "D-KXYZ");
    CHECK(settings.flown().aircraft_address == 0x3C6586u);
}

TEST_CASE("comms: set on the ground stages, needs confirmation, then applies" *
          doctest::test_suite("main")) {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);

    config.on_rx(config_frame("{\"command\":\"set\",\"aircraft_type\":4}"));
    CHECK(config.pending() == Pending::Set);
    CHECK(link_text(link.last().bytes).find("confirm") != std::string::npos);
    CHECK(int(settings.flown().aircraft_type) == 1);

    config.confirm();
    CHECK(config.pending() == Pending::None);
    CHECK(int(settings.flown().aircraft_type) == 4);
    CHECK(config.settings_dirty());
    CHECK(link_text(link.last().bytes).find("\"acknowledge\":true") != std::string::npos);
}

TEST_CASE("comms: the settings prompt lists what the set changes, and only that" *
          doctest::test_suite("main")) {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);

    config.on_rx(
        config_frame("{\"command\":\"set\",\"callsign\":\"F-JXYZ\",\"units\":0,\"alarm\":2}"));
    REQUIRE(config.pending() == Pending::Set);
    CHECK(std::string(config.prompt_detail()) == "CALLSIGN F-JXYZ\nALARM SOFT");

    config.tick(kPromptCeilingMs);
    config.on_rx(config_frame("{\"command\":\"set\",\"units\":0}"));
    CHECK(std::string(config.prompt_detail()) == pending_detail(Pending::Set));
}

TEST_CASE("comms: a set out of range or invalid is refused at the door, never staged") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);

    config.on_rx(config_frame("{\"command\":\"set\",\"aircraft_type\":300}"));
    CHECK(config.pending() == Pending::None);
    CHECK(link_text(link.last().bytes) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"out_of_range\"}");

    config.on_rx(config_frame("{\"command\":\"set\",\"callsign\":\"F*JXYZ\"}"));
    CHECK(config.pending() == Pending::None);
    CHECK(link_text(link.last().bytes) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"invalid\"}");
    CHECK(int(settings.flown().aircraft_type) == 1);
}

TEST_CASE("comms: a set that fills the whole frame is staged to its last byte") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);

    events::RxFrame full{};
    full.session_id = 1;
    full.endpoint = events::Endpoint::Config;
    cbor::Writer writer(full.data.data(), static_cast<int>(full.data.size()));
    writer.add_code(link::kCommandKey, link::Command::Set);
    const std::vector<uint8_t> filler(247, 0xEE);
    writer.add_bytes(link::set_key::kVersion, ConstByteSpan(filler.data(), filler.size()));
    writer.add_integer(link::set_key::kFrequencyTrimE1Ppm, -25);
    full.bytes = static_cast<uint16_t>(writer.finish());
    REQUIRE(full.bytes == full.data.size());
    config.on_rx(full);
    REQUIRE(config.pending() == Pending::Set);
    config.confirm();
    CHECK(int(settings.frequency_trim_e1_ppm) == -25);
}

TEST_CASE("comms: only the ADS-L airborne code closes the gate, every other value opens it") {
    for (const uint8_t code : {0, 1, 2, 3, 255}) {
        CAPTURE(int(code));
        platform::host::Link link;
        link.raise_link(1);
        go::Settings settings = go::defaults();
        go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
        ConfigService config(link, store);
        config.set_flight_state(flight::state_from(code));
        config.on_rx(config_frame("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}"));
        CHECK((config.pending() == Pending::Dfu) == (code != 2));
    }
}

TEST_CASE("comms: a prompt nobody answers expires, and a later confirm grants nothing") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.tick(1000);

    config.on_rx(config_frame("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}"));
    REQUIRE(config.pending() == Pending::Dfu);
    config.tick(1000 + kPromptCeilingMs - 1);
    CHECK(config.pending() == Pending::Dfu);

    config.tick(1000 + kPromptCeilingMs);
    CHECK(config.pending() == Pending::None);
    CHECK(link_text(link.last().bytes).find("expired") != std::string::npos);

    config.confirm();
    CHECK_FALSE(config.upload_allowed());
}

TEST_CASE("comms: taking off takes a standing prompt away with it") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_rx(config_frame("{\"command\":\"recovery\"}"));
    REQUIRE(config.pending() == Pending::Recovery);

    config.set_flight_state(flight::FlightState::Airborne);
    CHECK(config.pending() == Pending::None);
    CHECK(link_text(link.last_to(1)).find("in_flight") != std::string::npos);
}

TEST_CASE("comms: every operation that needs authorising names itself and what it will do") {
    const Pending all[] = {Pending::Set, Pending::Dfu, Pending::Recovery, Pending::PowerOff};
    for (Pending pending : all) {
        CHECK(std::strlen(pending_title(pending)) > 0);
        CHECK(std::strlen(pending_detail(pending)) > 8);
    }
    for (Pending first : all)
        for (Pending second : all)
            if (first != second)
                CHECK(std::strcmp(pending_title(first), pending_title(second)) != 0);

    CHECK(std::strlen(pending_title(Pending::None)) == 0);
}

TEST_CASE("comms: link down cancels a pending change") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_rx(config_frame("{\"command\":\"set\",\"alarm\":\"visual\"}"));
    CHECK(config.pending() == Pending::Set);
    config.on_link_down(events::LinkDown{1, kFirstConnection});
    CHECK(config.pending() == Pending::None);
}

TEST_CASE("comms: the holder leaving keeps a refused status push owed to the phone still there") {
    platform::host::Link link;
    link.raise_link(1);
    link.raise_link(2);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Airborne);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    config.on_link_up(events::LinkUp{2, link.payload_bytes(), link.connection(2)});
    config.on_rx(config_frame("{\"command\":\"get\"}"));
    REQUIRE(config.claim_holder() == 1);

    link.force_status(Status::WouldBlock, false);
    config.set_flight_state(flight::FlightState::Ground);
    REQUIRE(config.status_push_due());

    const uint32_t holder_connection = link.connection(1);
    link.drop_link(1);
    config.on_link_down(events::LinkDown{1, holder_connection});
    link.force_status(Status::Ok);
    link.clear();
    config.tick(10);
    REQUIRE(link.sent.size() == 1);
    CHECK(link_text(link.last().bytes).find("\"command\":\"status\"") != std::string::npos);
}

TEST_CASE(
    "comms: a status push waits for the status reply the link holds, so the phone reads it last") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Airborne);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    link.hold_after(1);
    link.serve();
    config.on_rx(config_frame("{\"command\":\"get\"}"));
    config.on_rx(config_frame("{\"command\":\"status\"}"));
    REQUIRE(config.replying());
    link.clear();

    for (uint32_t now_ms = 10; now_ms <= 100; now_ms += 10) {
        link.serve();
        config.set_flight_state(flight::FlightState::Ground);
        config.resume_replies(now_ms);
        config.tick(now_ms);
    }

    std::vector<std::string> statuses;
    for (const platform::host::Link::Frame& frame : link.sent)
        if (link_text(frame.bytes).find("\"command\":\"status\"") != std::string::npos)
            statuses.push_back(link_text(frame.bytes));
    REQUIRE(statuses.size() == 2);
    CHECK(statuses.front().find("\"flight\":\"airborne\"") != std::string::npos);
    CHECK(statuses.back().find("\"flight\":\"ground\"") != std::string::npos);
    CHECK_FALSE(config.status_push_due());
    CHECK(config.link_drops() == 0);
}

TEST_CASE("comms: a set is refused on a critical cell, with the reason") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);

    power::BatteryState low{};
    low.valid = true;
    low.cell_mv = 3400;
    config.set_battery_state(low, power::PowerLevel::Critical);
    CHECK_FALSE(config.settings_writable());

    config.on_rx(config_frame("{\"command\":\"set\",\"aircraft_type\":4}"));
    CHECK(config.pending() == Pending::None);
    CHECK(link_text(link.last().bytes).find("low_power") != std::string::npos);
    CHECK(link_text(link.last().bytes).find("\"acknowledge\":false") != std::string::npos);
    CHECK(int(settings.flown().aircraft_type) == 1);
    CHECK_FALSE(config.settings_dirty());

    power::BatteryState charging{};
    charging.valid = true;
    charging.cell_mv = 3400;
    charging.external_power = true;
    charging.charging = true;
    config.set_battery_state(charging, power::PowerLevel::Normal);
    CHECK(config.settings_writable());
    config.on_rx(config_frame("{\"command\":\"set\",\"aircraft_type\":4}"));
    REQUIRE(config.pending() == Pending::Set);
    config.confirm();
    CHECK(int(settings.flown().aircraft_type) == 4);
}

TEST_CASE("comms: a cell that falls while the prompt stands cancels the change") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_rx(config_frame("{\"command\":\"set\",\"aircraft_type\":4}"));
    REQUIRE(config.pending() == Pending::Set);

    power::BatteryState low{};
    low.valid = true;
    low.cell_mv = 3100;
    config.set_battery_state(low, power::PowerLevel::Flat);
    config.confirm();
    CHECK(config.pending() == Pending::None);
    CHECK(int(settings.flown().aircraft_type) == 1);
    CHECK_FALSE(config.settings_dirty());
    CHECK(link_text(link.last().bytes).find("low_power") != std::string::npos);
}

TEST_CASE("comms: a fired power-failure comparator closes the door on its own") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    power::BatteryState healthy{};
    healthy.valid = true;
    healthy.cell_mv = 4000;
    config.set_battery_state(healthy, power::PowerLevel::Normal);
    REQUIRE(config.settings_writable());

    config.set_supply_warned(true);
    CHECK_FALSE(config.settings_writable());
    config.on_rx(config_frame("{\"command\":\"set\",\"aircraft_type\":4}"));
    CHECK(config.pending() == Pending::None);
    CHECK(link_text(link.last().bytes).find("low_power") != std::string::npos);
}

namespace {

std::string dump_of(platform::host::Link& link, ConfigService& config) {
    config.diagnostics().refreshes = 1;
    link.clear();
    config.on_rx(config_frame("{\"command\":\"diagnostics\"}"));
    std::string all;
    for (const platform::host::Link::Frame& frame : link.sent) all += link_text(frame.bytes);
    return all;
}

}

TEST_CASE("comms: the dump carries the die temperature, in whole degrees, and status does not") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);

    CHECK(dump_of(link, config).find("die_temperature_c") == std::string::npos);

    config.set_die_temperature(412, true);
    CHECK(dump_of(link, config).find("\"die_temperature_c\":41") != std::string::npos);
    config.on_rx(config_frame("{\"command\":\"status\"}"));
    CHECK(link_text(link.last().bytes).find("die_temperature") == std::string::npos);
}

TEST_CASE("comms: no reading is no key, never a zero") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);

    config.set_die_temperature(0, true);
    CHECK(dump_of(link, config).find("\"die_temperature_c\":0") != std::string::npos);

    config.set_die_temperature(0, false);
    CHECK(dump_of(link, config).find("die_temperature_c") == std::string::npos);
}

TEST_CASE("comms: the range gate's refusals read out with the radio's own counters") {
    platform::host::Link link;
    link.raise_link(1);
    link.declare_payload_bytes(kSmallestSupportedPayloadBytes);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);

    Diagnostics& dump = config.diagnostics();
    dump.refreshes = 1;
    dump.noise_dbm = -101;
    dump.rx_ok = 7;
    config.set_range_refused(0);
    link.sent.clear();
    config.on_rx(config_frame("{\"command\":\"radio\"}"));
    REQUIRE_FALSE(link.sent.empty());
    std::string idle;
    for (const platform::host::Link::Frame& frame : link.sent) {
        CHECK(frame.bytes.size() <= static_cast<size_t>(kSmallestSupportedPayloadBytes));
        const std::string text = link_text(frame.bytes);
        CHECK(text.find("\"command\":\"radio\"") != std::string::npos);
        CHECK(text.find("\"group\":\"radio\"") != std::string::npos);
        idle += text;
    }
    CHECK(idle.find("\"range_refused\":0") != std::string::npos);
    CHECK(idle.find("\"noise_dbm\":-101") != std::string::npos);
    CHECK(idle.find("\"rx_ok\":7") != std::string::npos);

    dump.rx_ok = dump.rx_bad = dump.tx_ok = 0xFFFFFFFFu;
    dump.rx_wait = dump.rx_type = dump.tx_lost = 0xFFFFFFFFu;
    config.set_range_refused(0xFFFFFFFFu);
    link.sent.clear();
    config.on_rx(config_frame("{\"command\":\"radio\"}"));
    std::string body;
    for (const platform::host::Link::Frame& frame : link.sent) {
        CHECK(frame.bytes.size() <= static_cast<size_t>(kSmallestSupportedPayloadBytes));
        const std::string text = link_text(frame.bytes);
        CHECK_FALSE(text.empty());
        body += text;
    }
    CHECK(body.find("\"range_refused\":4294967295") != std::string::npos);
    CHECK(body.find("\"more\":false") != std::string::npos);
    CHECK(config.link_drops() == 0);
}

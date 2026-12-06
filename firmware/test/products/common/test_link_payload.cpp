#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/comms/log_link.h"
#include "core/comms/timing_report.h"
#include "core/events/link.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/link.h"
#include "hardware/platform/host/platform.h"
#include "ports/null.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/config_frame.h"

using namespace skyblip;
using namespace skyblip::comms;
using namespace skyblip::common;

namespace {

const identity::Activation kWidestAddress{0xFFFF, 0xFFFF};

go::Settings widest_settings() {
    go::Settings settings = go::defaults();
    settings.flown().aircraft_type = 17;
    settings.alarm = go::Alarm::Loud;
    settings.units = go::Units::Nautical;
    std::memcpy(settings.flown().callsign, "ABCDEFGHI", 10);
    settings.flown().aircraft_address = 0xFFFFFE;
    settings.flown().flarm_id = 0xFFFFFF;
    settings.panel_drive = ports::PanelDrive::Full;
    settings.power_switch = power::Switch::Cable;
    settings.plot = go::RadarPlot::ToScale;
    settings.mode_s = false;
    for (uint32_t i = 1; i < go::kAircraftCeiling; i++) {
        go::Aircraft other{};
        other.aircraft_address = 0x3C0000 + i;
        REQUIRE(go::add_aircraft(settings, other, true) == Status::Ok);
    }
    go::use_aircraft(settings, 0);
    return settings;
}

power::BatteryState full_battery() {
    power::BatteryState battery{};
    battery.cell_mv = 4200;
    battery.percent = 100;
    battery.external_power = true;
    battery.charging = true;
    battery.valid = true;
    return battery;
}

void make_worst_case(ConfigService& config) {
    power::BatteryState unplugged = full_battery();
    unplugged.external_power = false;
    unplugged.charging = false;
    config.set_flight_state(flight::FlightState::Airborne);
    config.set_battery_state(unplugged, power::PowerLevel::Critical);
    config.set_die_temperature(INT16_MIN, true);
    config.set_bravo_state(BravoState::NoUtc);
    config.set_no_tx(timing::NoTx::Pps);
}

void run_bench(timing::SlotTimingStatistics& statistics) {
    for (uint32_t i = 0; i < 1200000u; i++) {
        statistics.record_edge(static_cast<uint64_t>(i) * 1000000u, true);
        statistics.record_dwell_phase(static_cast<int64_t>(i % 7) * 3000 - 9000);
    }
    statistics.record_missed();
    statistics.record_refused();
}

void run_widest_bench(timing::SlotTimingStatistics& statistics) {
    using Statistics = timing::SlotTimingStatistics;
    const int64_t past_the_guard = Statistics::kSwitchRetuneUs + 70000;
    const int64_t one_per_bucket[Statistics::kBuckets] = {
        -past_the_guard,       -Statistics::kSwitchMarginUs, -Statistics::kRetuneUs, 0,
        Statistics::kRetuneUs, Statistics::kSwitchMarginUs,  past_the_guard};
    const uint32_t samples = Statistics::kBuckets * 65536u;
    uint64_t edge_us = Statistics::kNominalSecondUs;
    statistics.record_edge(edge_us, true);
    for (uint32_t i = 0; i < samples; i++) {
        const int64_t error_us = one_per_bucket[i % Statistics::kBuckets];
        edge_us += static_cast<uint64_t>(Statistics::kNominalSecondUs + error_us);
        statistics.record_edge(edge_us, true);
        statistics.record_dwell_phase(error_us);
    }
    for (uint32_t i = 0; i < 65536u; i++) {
        statistics.record_edge(edge_us, false);
        edge_us += static_cast<uint64_t>(Statistics::kNominalSecondUs);
        statistics.record_edge(edge_us, true);
        statistics.record_missed();
        statistics.record_refused();
    }
    statistics.record_switching(UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX);
}

std::string joined(const platform::host::Link& link) {
    std::string all;
    for (const platform::host::Link::Frame& frame : link.sent) all += link_text(frame.bytes);
    return all;
}

int occurrences(const std::string& haystack, const char* needle) {
    int count = 0;
    for (size_t at = haystack.find(needle); at != std::string::npos;
         at = haystack.find(needle, at + 1))
        count++;
    return count;
}

}

TEST_CASE("link: a link that has not been told what it carries promises what BLE guarantees") {
    CHECK(ports::kMinimumLinkPayloadBytes == 20);
    ports::NullLink absent;
    CHECK(absent.payload_bytes() == ports::kMinimumLinkPayloadBytes);

    platform::host::Link link;

    link.raise_link(1);

    link.raise_link(1);
    link.declare_payload_bytes(4);
    CHECK(link.payload_bytes() == ports::kMinimumLinkPayloadBytes);

    const char* twenty_one = "123456789012345678901";
    const ConstByteSpan too_long(reinterpret_cast<const uint8_t*>(twenty_one), 21);
    CHECK(link.send(events::Endpoint::Config, too_long) == Status::OutOfRange);
    CHECK(link.sent.empty());
    CHECK(link.refused_oversize == 1);
}

TEST_CASE("comms: the status a phone is pushed fits the narrowest payload we support, worst case") {
    platform::host::Link link;
    link.raise_link(1);
    link.raise_link(1);
    link.declare_payload_bytes(kSmallestSupportedPayloadBytes);
    go::Settings settings = widest_settings();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    make_worst_case(config);

    link.clear();
    config.on_rx(config_frame("{\"command\":\"status\"}"));
    REQUIRE(link.sent.size() == 1);
    const std::string frame = link.last().bytes;
    CHECK(frame.size() <= static_cast<size_t>(kSmallestSupportedPayloadBytes));
    CHECK(frame.size() == 20);
    const std::string body = link_text(frame);
    CHECK(body.find("\"charging\":false") != std::string::npos);
    CHECK(body.find("\"power_level\":\"critical\"") != std::string::npos);
    CHECK(link.refused_oversize == 0);
    CHECK(config.link_drops() == 0);

    CHECK(body.find("\"no_tx\":\"pps\"}") != std::string::npos);
}

TEST_CASE("comms: the config reply fits it too, as one flat map, byte for byte") {
    platform::host::Link link;
    link.raise_link(1);
    link.raise_link(1);
    link.declare_payload_bytes(kSmallestSupportedPayloadBytes);
    go::Settings settings = widest_settings();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_firmware_channel(dfu::ChannelChoice{dfu::Channel::Development, UINT32_MAX});

    config.on_rx(config_frame("{\"command\":\"get\"}"));
    REQUIRE(link.sent.size() == 1);
    const std::string frame = link.last().bytes;
    CHECK(frame.size() <= static_cast<size_t>(kSmallestSupportedPayloadBytes));
    const uint32_t revision = go::aircraft_revision(settings);
    REQUIRE(revision > 0xFFFFu);
    const uint8_t golden[] = {
        0xB5, 0x00, 0x02, 0x01, 0x01, 0x02, 0x19, 0xFF, 0xFF, 0x03, 0x18, 0x3A, 0x04, 0x11,
        0x07, 0x00, 0x08, 0x69, 'A',  'B',  'C',  'D',  'E',  'F',  'G',  'H',  'I',  0x0B,
        0x1A, 0x00, 0xFF, 0xFF, 0xFE, 0x0C, 0x03, 0x0E, 0xF5, 0x10, 0x1A, 0x00, 0xFF, 0xFF,
        0xFF, 0x11, 0x03, 0x12, 0x01, 0x13, 0x03, 0x14, 0x1A, 0xFF, 0xFF, 0xFF, 0xFF, 0x15,
        0x01, 0x16, 0xF4, 0x17, 0x08, 0x18, 0x18, 0x00, 0x18, 0x19, 0x1A};
    std::string expected(reinterpret_cast<const char*>(golden), sizeof(golden));
    for (int shift = 24; shift >= 0; shift -= 8)
        expected += static_cast<char>((revision >> shift) & 0xFF);
    expected += std::string("\x18\x1E\x07", 3);
    CHECK(frame == expected);
    CHECK(frame.size() == 74);
    CHECK(config.link_drops() == 0);

    const std::string body = link_text(frame);
    CHECK(body.find("\"command\":\"config\"") != std::string::npos);
    CHECK(body.find("\"version\":1") != std::string::npos);
    CHECK(body.find("\"address\":65535") != std::string::npos);
    CHECK(body.find("\"address_mapping_table\":58") != std::string::npos);
    CHECK(body.find("\"callsign\":\"ABCDEFGHI\"") != std::string::npos);
    CHECK(body.find("\"aircraft_address\":16777214") != std::string::npos);
    CHECK(body.find("\"flarm_id\":16777215,\"panel_drive\":\"full\",\"power_switch\":\"cable\","
                    "\"firmware_channel\":\"development\",\"firmware_channel_at\":4294967295,"
                    "\"plot\":\"to_scale\",\"mode_s\":false,\"aircraft_count\":8,"
                    "\"aircraft_in_use\":0,\"aircraft_revision\":") != std::string::npos);
}

TEST_CASE("comms: the widest set, every key the unit stores, fits three 18-byte prepare segments") {
    constexpr int kDefaultAttMtu = 23;
    constexpr int kPrepareWriteHeaderBytes = 5;
    constexpr int kPrepareSegmentBytes = kDefaultAttMtu - kPrepareWriteHeaderBytes;
    constexpr int kPrepareSegments = 3;
    const events::RxFrame set = config_frame(
        "{\"command\":\"set\",\"aircraft_type\":17,\"units\":\"nautical\","
        "\"callsign\":\"ABCDEFGHI\",\"battery_offset_mv\":-250,\"frequency_trim_e1_ppm\":-100,"
        "\"aircraft_address\":16777214,\"alarm\":\"loud\",\"flarm_id\":16777215,"
        "\"panel_drive\":\"full\",\"power_switch\":\"cable\",\"plot\":\"to_scale\","
        "\"mode_s\":false}");
    CHECK(set.bytes == 46);
    CHECK(set.bytes <= kPrepareSegments * kPrepareSegmentBytes);

    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_rx(set);
    REQUIRE(config.pending() == Pending::Set);
    config.confirm();
    CHECK(settings.flown().aircraft_address == 0xFFFFFEu);
    CHECK(settings.frequency_trim_e1_ppm == -100);
    CHECK(settings.flown().flarm_id == 0xFFFFFFu);
    CHECK(settings.panel_drive == ports::PanelDrive::Full);
    CHECK(settings.power_switch == power::Switch::Cable);
    CHECK(settings.plot == go::RadarPlot::ToScale);
    CHECK_FALSE(settings.mode_s);

    const events::RxFrame edit = config_frame(
        "{\"command\":\"set\",\"aircraft_type\":17,\"callsign\":\"ABCDEFGHI\","
        "\"aircraft_address\":16777214,\"flarm_id\":16777215,\"aircraft_revision\":4294967295,"
        "\"edit_aircraft\":7}");
    CHECK(edit.bytes == 38);
    CHECK(edit.bytes <= kPrepareSegments * kPrepareSegmentBytes);
}

TEST_CASE("comms: the capture command is 6 bytes at its widest, inside any link's one write") {
    const events::RxFrame capture = config_frame("{\"command\":\"capture\",\"profile\":\"stop\"}");
    CHECK(std::string(reinterpret_cast<const char*>(capture.data.data()), capture.bytes) ==
          std::string("\xA2\x00\x18\x1D\x01\x03", 6));
    CHECK(capture.bytes <= ports::kMinimumLinkPayloadBytes);
}

namespace {

struct UpdateBench {
    platform::host::Link link;
    go::Settings settings = widest_settings();
    go::SettingsStore store{settings, kWidestAddress, kNoOwnTransponder, kNothingAboard};
    platform::host::Watchdog watchdog;
    platform::host::Dfu dfu{watchdog};
    ConfigService config{link, store, &dfu};

    explicit UpdateBench(bool allows_downgrade,
                         uint16_t payload_bytes = kSmallestSupportedPayloadBytes) {
        const ports::ImageVersion version = dfu::kWidestVersion;
        link.raise_link(1);
        link.raise_link(1);
        link.declare_payload_bytes(payload_bytes);
        dfu.running_key_valid = true;
        dfu.running_signer.fill(0xff);
        dfu.allows_downgrade = allows_downgrade;
        config.set_image_state(dfu::ImageState::Probation, dfu::UpdateRecord{version, version});
        config.set_settings_fallback(settings::Fallback::Defaults);
        config.set_battery_state(full_battery(), power::PowerLevel::Critical);
        dfu::HubImageReport held{};
        held.holding = dfu::HubImage::Held;
        for (uint8_t& byte : held.digest) byte = 0xAB;
        config.set_hub_image(held);
        ConfigService::PanelId panel{};
        panel.fill(0xEE);
        config.set_panel_id(panel);
        link.clear();
        config.on_rx(config_frame("{\"command\":\"update\"}"));
    }
};

}

TEST_CASE(
    "comms: the update report fits it too, widest versions, a settings fallback, a hub image, "
    "a key and a panel") {
    UpdateBench bench(false);
    REQUIRE(bench.link.sent.size() == 1);
    CHECK(bench.link.last().bytes.size() == 80);
    const std::string body = link_text(bench.link.last().bytes);
    CHECK(body.find("\"swap_powered\":false") != std::string::npos);
    CHECK(body.find("\"from\":\"9.99.99+99999\"") != std::string::npos);
    CHECK(body.find("\"to\":\"9.99.99+99999\"") != std::string::npos);
    CHECK(body.find("\"settings\":\"defaults\"") != std::string::npos);
    CHECK(body.find("\"imu\":\"held\",\"imu_digest\":\"abababababababab\"") != std::string::npos);
    CHECK(body.find("\"key\":\"ffffffff\"") != std::string::npos);
    CHECK(body.find("\"panel\":\"" + std::string(42, 'e') + "\"") != std::string::npos);
    CHECK(body.find("\"product\"") == std::string::npos);
    CHECK(bench.config.link_drops() == 0);
}

TEST_CASE(
    "comms: an update report too wide for the payload is refused small_mtu and counted, never "
    "sent without its key") {
    UpdateBench fits(true, 82);
    CHECK(fits.link.last().bytes.size() == 82);
    UpdateBench bench(true, 81);
    REQUIRE(bench.link.sent.size() == 1);
    CHECK(link_text(bench.link.last().bytes) == kSmallMtuRefusal);
    CHECK(bench.config.link_drops() == 1);
}

namespace {

std::string widest_install_report_on(uint16_t payload_bytes) {
    dfu::InstallReport widest{};
    widest.request = {ports::StagedCheck::Undigested, -32768, ports::SwapType::Panic};
    widest.boots = 255;
    widest.probation_boots = 255;
    widest.proof = dfu::Proof::ConfirmFailed;
    widest.reset = power::ResetReason::ChargerWake;
    platform::host::Link link;
    go::Settings settings = widest_settings();
    go::SettingsStore store{settings, kWidestAddress, kNoOwnTransponder, kNothingAboard};
    platform::host::Watchdog watchdog;
    platform::host::Dfu dfu{watchdog};
    dfu.staged_check = ports::StagedCheck::Undigested;
    dfu.staged_key_valid = true;
    ConfigService config{link, store, &dfu};
    link.raise_link(1);
    link.raise_link(1);
    config.set_install_report(&widest);
    config.on_rx(config_frame("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}"));
    config.confirm();
    dfu.finished_upload = true;
    config.tick(0);
    link.declare_payload_bytes(payload_bytes);
    config.on_rx(config_frame("{\"command\":\"install_report\"}"));
    return link.last().bytes;
}

}

TEST_CASE(
    "comms: the install report with a refused landing is 30 bytes at its widest, refused "
    "small_mtu a byte short") {
    CHECK(link_text(widest_install_report_on(30)).find("\"staged_key\"") != std::string::npos);
    CHECK(widest_install_report_on(30).size() == 30);
    CHECK(link_text(widest_install_report_on(29)) == kSmallMtuRefusal);
}

TEST_CASE("comms: the bench's timing report is one frame on a wide link and several on a narrow") {
    timing::SlotTimingStatistics statistics;
    run_bench(statistics);
    go::Settings settings = go::defaults();

    platform::host::Link wide;
    wide.raise_link(1);
    wide.declare_payload_bytes(495);
    go::SettingsStore store_on_wide(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService on_wide(wide, store_on_wide, nullptr, &statistics);
    on_wide.on_rx(config_frame("{\"command\":\"timing\"}"));
    REQUIRE(wide.sent.size() == 1);
    CHECK(link_text(wide.last().bytes).find("\"part\":0") != std::string::npos);
    CHECK(link_text(wide.last().bytes).find("\"more\":false") != std::string::npos);

    const uint16_t kNarrowBytes = 64;
    on_wide.on_rx(config_frame("{\"command\":\"timing\"}"));
    CHECK(wide.last().bytes.size() <= static_cast<size_t>(kSmallestSupportedPayloadBytes));
    platform::host::Link narrow;
    narrow.raise_link(1);
    narrow.declare_payload_bytes(kNarrowBytes);
    go::SettingsStore store_on_narrow(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService on_narrow(narrow, store_on_narrow, nullptr, &statistics);
    on_narrow.on_rx(config_frame("{\"command\":\"timing\"}"));
    REQUIRE(narrow.sent.size() > 1);
    CHECK(link_text(narrow.sent.back().bytes).find("\"more\":false") != std::string::npos);
    for (size_t i = 0; i < narrow.sent.size(); i++) {
        CHECK(narrow.sent[i].bytes.size() <= kNarrowBytes);
        const std::string body = link_text(narrow.sent[i].bytes);
        CHECK(body.find("\"command\":\"timing\"") != std::string::npos);
        if (i + 1 < narrow.sent.size()) CHECK(body.find("\"more\":true") != std::string::npos);
    }

    const std::string all = joined(narrow);
    CHECK(occurrences(all, "\"pps_us\":") == 1);
    CHECK(occurrences(all, "\"dwell_us\":") == 1);
    CHECK(occurrences(all, "\"holdover_events\":") == 1);
    CHECK(occurrences(all, "\"refused\":") == 1);
    CHECK(all.find("\"pps_samples\":1199999") != std::string::npos);
    CHECK(all.find("\"missed\":1") != std::string::npos);
    CHECK(all.find("\"refused\":1") != std::string::npos);
    CHECK(on_narrow.link_drops() == 0);
    CHECK(narrow.refused_oversize == 0);

    platform::host::Link hopeless;
    hopeless.raise_link(1);
    hopeless.declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    go::SettingsStore store_on_hopeless(settings, kWidestAddress, kNoOwnTransponder,
                                        kNothingAboard);
    ConfigService on_hopeless(hopeless, store_on_hopeless, nullptr, &statistics);
    on_hopeless.on_rx(config_frame("{\"command\":\"timing\"}"));
    REQUIRE(hopeless.sent.size() == 1);
    CHECK(link_text(hopeless.last().bytes) == kSmallMtuRefusal);
    CHECK(on_hopeless.link_drops() == 1);
}

TEST_CASE("comms: the widest timing report is 147 bytes, one frame on an iPhone's link") {
    timing::SlotTimingStatistics statistics;
    run_widest_bench(statistics);
    for (int i = 0; i < timing::SlotTimingStatistics::kBuckets; i++) {
        CHECK(statistics.pps_bucket(i) >= 65536u);
        CHECK(statistics.dwell_bucket(i) >= 65536u);
    }
    CHECK(statistics.holdover_events() == 65536u);
    CHECK(statistics.pps_worst_us() <= -65536);
    CHECK(statistics.dwell_worst_us() <= -65536);
    go::Settings settings = go::defaults();

    platform::host::Link iphone;
    iphone.raise_link(1);
    iphone.declare_payload_bytes(kSmallestSupportedPayloadBytes);
    go::SettingsStore store_on_iphone(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService on_iphone(iphone, store_on_iphone, nullptr, &statistics);
    on_iphone.on_rx(config_frame("{\"command\":\"timing\"}"));
    REQUIRE(iphone.sent.size() == 1);
    CHECK(iphone.last().bytes.size() == 147);

    platform::host::Link one_short;
    one_short.raise_link(1);
    one_short.declare_payload_bytes(146);
    go::SettingsStore store_on_one_short(settings, kWidestAddress, kNoOwnTransponder,
                                         kNothingAboard);
    ConfigService on_one_short(one_short, store_on_one_short, nullptr, &statistics);
    on_one_short.on_rx(config_frame("{\"command\":\"timing\"}"));
    CHECK(one_short.sent.size() == 2);
}

TEST_CASE("comms: a status push the controller could not take is retried, not lost") {
    platform::host::Link link;
    link.raise_link(1);
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    link.clear();

    link.force_status(Status::WouldBlock);
    config.set_battery_state(full_battery(), power::PowerLevel::Normal);
    CHECK(link.sent.empty());
    CHECK(config.link_drops() == 0);

    config.tick(10);
    REQUIRE(link.sent.size() == 1);
    CHECK(link_text(link.last().bytes).find("\"command\":\"status\"") != std::string::npos);
    CHECK(config.link_drops() == 0);

    config.tick(20);
    CHECK(link.sent.size() == 1);
}

TEST_CASE("comms: a status push no central subscribed to is neither counted nor retried") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    link.clear();

    link.subscribe(events::Endpoint::Config, false);
    config.set_battery_state(full_battery(), power::PowerLevel::Normal);
    link.subscribe(events::Endpoint::Config, true);
    for (uint32_t pass = 1; pass <= 100; pass++) config.tick(pass * 10);
    CHECK(link.sent.empty());
    CHECK(config.link_drops() == 0);

    config.set_battery_state(full_battery(), power::PowerLevel::Low);
    REQUIRE(link.sent.size() == 1);
    CHECK(link_text(link.last().bytes).find("\"command\":\"status\"") != std::string::npos);
}

TEST_CASE("comms: a status push no central subscribed to waits without counting a drop each pass") {
    platform::host::Link link;
    link.raise_link(1);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    link.clear();

    link.force_status(Status::WouldBlock, false);
    config.set_battery_state(full_battery(), power::PowerLevel::Normal);
    for (uint32_t pass = 1; pass <= 100; pass++) config.tick(pass * 10);
    CHECK(link.sent.empty());
    CHECK(config.link_drops() == 0);

    link.force_status(Status::Ok);
    config.tick(1010);
    REQUIRE(link.sent.size() == 1);
    CHECK(link_text(link.last().bytes).find("\"command\":\"status\"") != std::string::npos);
}

TEST_CASE(
    "comms: the widest status push without the transponder fits the twenty bytes of any link") {
    platform::host::Link link;
    link.raise_link(1);
    link.raise_link(1);
    link.declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    config.set_die_temperature(INT16_MIN, true);
    make_worst_case(config);

    REQUIRE_FALSE(link.sent.empty());
    CHECK(link.last().bytes.size() == ports::kMinimumLinkPayloadBytes);
    CHECK(link_text(link.last().bytes).find("\"no_tx\":\"pps\"}") != std::string::npos);
    CHECK(config.link_drops() == 0);
}

TEST_CASE("comms: a status naming the own transponder is dropped and counted on a 20-byte link") {
    platform::host::Link link;
    link.raise_link(1);
    link.declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.on_link_up(events::LinkUp{1, link.payload_bytes(), link.connection(1)});
    config.set_die_temperature(INT16_MIN, true);
    make_worst_case(config);
    const size_t before = link.sent.size();

    config.set_own_transponder(OwnTransponderHeard{0x3A4B5C, "", 0});
    CHECK(link.sent.size() == before);
    CHECK(config.link_drops() == 1);

    link.declare_payload_bytes(ports::kMinimumLinkPayloadBytes + 6);
    config.set_own_transponder(OwnTransponderHeard{0x3A4B5D, "", 0});
    REQUIRE(link.sent.size() == before + 1);
    CHECK(link.last().bytes.size() == ports::kMinimumLinkPayloadBytes + 6);
}

TEST_CASE("comms: a report the link takes one frame at a time arrives whole and in order") {
    timing::SlotTimingStatistics statistics;
    run_bench(statistics);
    go::Settings settings = go::defaults();

    platform::host::Link free_link;
    free_link.raise_link(1);
    free_link.declare_payload_bytes(64);
    go::SettingsStore store_free(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService on_free(free_link, store_free, nullptr, &statistics);
    on_free.on_rx(config_frame("{\"command\":\"timing\"}"));
    REQUIRE(free_link.sent.size() > 1);

    platform::host::Link busy;
    busy.raise_link(1);
    busy.declare_payload_bytes(64);
    busy.hold_after(1);
    go::SettingsStore store_busy(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService on_busy(busy, store_busy, nullptr, &statistics);
    on_busy.on_rx(config_frame("{\"command\":\"timing\"}"));
    CHECK(busy.sent.size() == 1);
    CHECK(on_busy.replying());
    for (uint32_t now_ms = 10; now_ms < 1000 && on_busy.replying(); now_ms += 10) {
        busy.serve();
        on_busy.resume_replies(now_ms);
    }
    CHECK_FALSE(on_busy.replying());
    CHECK(joined(busy) == joined(free_link));
    CHECK(on_busy.link_drops() == 0);
}

TEST_CASE("comms: a reply the link refused goes out once the central is served, not dropped") {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    link.raise_link(1);
    link.hold_after(1);
    config.on_rx(config_frame("{\"command\":\"get\"}"));
    config.on_rx(config_frame("{\"command\":\"status\"}"));
    REQUIRE(link.sent.size() == 1);
    CHECK(config.replying());

    config.resume_replies(10);
    CHECK(link.sent.size() == 1);
    link.serve();
    config.resume_replies(20);
    REQUIRE(link.sent.size() == 2);
    CHECK(link_text(link.last().bytes).find("\"command\":\"status\"") != std::string::npos);
    CHECK_FALSE(config.replying());
    CHECK(config.link_drops() == 0);
}

TEST_CASE("comms: a central that never takes its reply loses it, counted, and frees the service") {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kWidestAddress, kNoOwnTransponder, kNothingAboard);
    ConfigService config(link, store);
    config.set_flight_state(flight::FlightState::Ground);
    link.raise_link(1);
    link.hold_after(1);
    config.on_rx(config_frame("{\"command\":\"get\"}"));
    config.on_rx(config_frame("{\"command\":\"status\"}"));
    config.resume_replies(ports::kReplyWaitCeilingMs - 1);
    CHECK(config.replying());
    config.resume_replies(ports::kReplyWaitCeilingMs);
    CHECK_FALSE(config.replying());
    CHECK(config.link_drops() == 1);
    CHECK(link.sent.size() == 1);
}

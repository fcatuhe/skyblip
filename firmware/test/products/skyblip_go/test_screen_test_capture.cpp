#include <cstdio>
#include <string>
#include <vector>

#include "core/diagnostics/payload.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/link.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/services/diagnostics.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/capture_rig.h"
#include "test/support/config_frame.h"
#include "test/support/log_transfer.h"
#include "test/support/panel_records.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

constexpr uint32_t kRunCeilingMs = 300000;

std::vector<diagnostics::Record> offload(Rig& rig, uint32_t session) {
    std::vector<diagnostics::Record> found;
    uint32_t from = 0;
    for (int chunks = 0; chunks < 100; chunks++) {
        char command[128];
        std::snprintf(command, sizeof(command),
                      "{\"command\":\"read\",\"log\":\"diagnostics\",\"session\":%u,\"from\":%u}",
                      session, from);
        rig.platform.link().clear();
        rig.send_log(command);
        rig.run_for(200);
        const platform::host::Link::Frame* frame = last_log_frame(rig);
        REQUIRE(frame != nullptr);
        uint8_t raw[comms::kLogChunkRawBytes];
        const int bytes = chunk_records(frame->bytes, raw, sizeof(raw));
        REQUIRE(bytes >= 0);
        for (int at = 0; at < bytes; at += static_cast<int>(diagnostics::kRecordBytes)) {
            diagnostics::Record record{};
            REQUIRE(diagnostics::decode_record(raw + at, record) == Status::Ok);
            found.push_back(record);
        }
        from += static_cast<uint32_t>(bytes) / diagnostics::kRecordBytes;
        if (field(link_text(frame->bytes), "ends_session") == "true") break;
    }
    return found;
}

int count_of(const std::vector<diagnostics::Record>& records, diagnostics::Type type) {
    int count = 0;
    for (const diagnostics::Record& record : records) count += record.type == type ? 1 : 0;
    return count;
}

std::vector<std::string> statuses(Rig& rig) {
    std::vector<std::string> found;
    for (const auto& frame : rig.platform.link().sent) {
        const std::string text = link_text(frame.bytes);
        if (frame.endpoint == events::Endpoint::Config && field(text, "command") == "status")
            found.push_back(text);
    }
    return found;
}

std::string capture_group(Rig& rig) {
    for (const auto& frame : rig.platform.link().sent) {
        const std::string text = link_text(frame.bytes);
        if (frame.endpoint == events::Endpoint::Config && field(text, "command") == "diagnostics" &&
            field(text, "group") == "capture")
            return text;
    }
    return "";
}

std::string first_step(const std::vector<std::string>& pushed) {
    for (const std::string& status : pushed)
        if (!field(status, "screen_test").empty()) return field(status, "screen_test");
    return "";
}

void press_to_the_end(Rig& rig) {
    for (uint32_t ran_ms = 0; rig.product.capture().capturing() && ran_ms < kRunCeilingMs;
         ran_ms += 1000) {
        if (rig.product.screen().screen_test().holding()) rig.press();
        rig.run_for(1000);
    }
    REQUIRE_FALSE(rig.product.capture().capturing());
}

common::ConfigService& screen_ready_config(platform::host::Link& link,
                                           common::ConfigService& config) {
    link.raise_link(1);
    config.set_flight_state(flight::FlightState::Ground);
    config.serve_captures();
    config.set_capture(true, false, comms::CaptureProfile::Full);
    link.clear();
    return config;
}

}

TEST_CASE(
    "screen test: a Go runs one asked over the link, ends it on the press after the last drive, "
    "and the capture holds the panel records and no position" *
    doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    taxi(rig, 5);

    rig.send("{\"command\":\"capture\",\"profile\":\"screen\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Capture);
    CHECK(std::string(rig.product.config_link().config().prompt_detail()) ==
          "SCREEN FLICKERS, PRESS AFTER EACH OF 7 WAYS");
    rig.press();
    rig.run_for(1000);
    REQUIRE(rig.product.diagnostics().armed());
    CHECK(rig.product.diagnostics().profile() == diagnostics::Profile::Screen);
    const uint32_t session = rig.product.capture().session_id();

    for (uint32_t ran_ms = 0; rig.product.capture().capturing() && ran_ms < kRunCeilingMs;
         ran_ms += 1000) {
        if (rig.product.screen().screen_test().holding()) rig.press();
        rig.run_for(1000);
    }
    REQUIRE_FALSE(rig.product.capture().capturing());
    rig.run_for(2000);
    const std::vector<std::string> pushed = statuses(rig);

    const std::vector<diagnostics::Record> records = offload(rig, session);
    CHECK(count_of(records, diagnostics::Type::PanelRegister) == 4);
    CHECK(count_of(records, diagnostics::Type::PanelLoad) == 2 * go::ScreenTest::kTemperatures);
    CHECK(count_of(records, diagnostics::Type::PanelCrc) == 1);
    CHECK(count_of(records, diagnostics::Type::PanelVariant) == go::ScreenTest::kVariants);
    CHECK(count_of(records, diagnostics::Type::ScreenTest) == 1);
    CHECK(count_of(records, diagnostics::Type::Flight) == 0);
    CHECK(count_of(records, diagnostics::Type::Traffic) == 0);
    CHECK(count_of(records, diagnostics::Type::Gnss) == 0);
    CHECK(count_of(records, diagnostics::Type::End) == 1);

    REQUIRE_FALSE(pushed.empty());
    bool named_held = false;
    for (const std::string& status : pushed)
        named_held = named_held || field(status, "screen_test") == "held";
    CHECK(named_held);
    CHECK(field(pushed.back(), "screen_test").empty());
    CHECK(rig.platform.chips().epd.otp_commands == 0);
}

TEST_CASE(
    "screen test: every status that names a step says the Go draws the reference square and runs "
    "7 drives, and the status after the test says neither") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    taxi(rig, 5);
    arm_over_the_link(rig, "screen");
    press_to_the_end(rig);
    rig.run_for(2000);

    int named = 0;
    for (const std::string& status : statuses(rig)) {
        const bool step = !field(status, "screen_test").empty();
        named += step ? 1 : 0;
        CHECK(field(status, "screen_reference") == (step ? "true" : ""));
        CHECK(field(status, "screen_drives") == (step ? "7" : ""));
    }
    CHECK(named > 0);
    CHECK(field(statuses(rig).back(), "screen_reference").empty());
}

TEST_CASE(
    "screen test: once the status drops the step, the dump says no capture runs, however old the "
    "collector's snapshot") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    taxi(rig, 5);
    go::DiagnosticsCollector<Go> collector;
    arm_over_the_link(rig, "screen");
    collector.step(rig.product, rig.now_ms);
    REQUIRE(rig.product.config_link().config().diagnostics().capture_armed);

    press_to_the_end(rig);
    REQUIRE(field(statuses(rig).back(), "screen_test").empty());
    rig.platform.link().clear();
    rig.send("{\"command\":\"diagnostics\"}");
    rig.run_for(200);

    const std::string capture = capture_group(rig);
    REQUIRE_FALSE(capture.empty());
    CHECK(field(capture, "armed") == "false");
    CHECK(field(capture, "profile").empty());
}

TEST_CASE(
    "screen test: a second test in one boot reports its own first step, never the last drive of "
    "the test before") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.now_ms = 100;
    taxi(rig, 5);
    go::DiagnosticsCollector<Go> collector;
    collector.step(rig.product, rig.now_ms);
    arm_over_the_link(rig, "screen");
    press_to_the_end(rig);
    rig.run_for(2000);

    rig.platform.link().clear();
    arm_over_the_link(rig, "screen");

    CHECK(first_step(statuses(rig)) == "electrical");
}

TEST_CASE("screen test: a Go with no display refuses it as out_of_range") {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    common::ConfigService config(link, store);
    screen_ready_config(link, config);

    config.on_rx(config_frame("{\"command\":\"capture\",\"profile\":\"screen\"}"));

    CHECK(link_text(link.last().bytes) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"out_of_range\"}");
    CHECK(config.pending() == common::Pending::None);
}

TEST_CASE("screen test: a standing alarm refuses it as alarm, and a full capture still starts") {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    common::ConfigService config(link, store);
    screen_ready_config(link, config);
    config.serve_screen_test();
    config.set_alarm_standing(true);

    config.on_rx(config_frame("{\"command\":\"capture\",\"profile\":\"screen\"}"));
    CHECK(link_text(link.last().bytes) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"alarm\"}");
    CHECK(config.pending() == common::Pending::None);

    config.on_rx(config_frame("{\"command\":\"capture\",\"profile\":\"full\"}"));
    CHECK(config.pending() == common::Pending::Capture);
}

TEST_CASE("screen test: in flight it is refused as in_flight") {
    platform::host::Link link;
    go::Settings settings = go::defaults();
    go::SettingsStore store(settings, kTestActivation, kNoOwnTransponder, kNothingAboard);
    common::ConfigService config(link, store);
    screen_ready_config(link, config);
    config.serve_screen_test();
    config.set_flight_state(flight::FlightState::Airborne);

    config.on_rx(config_frame("{\"command\":\"capture\",\"profile\":\"screen\"}"));

    CHECK(link_text(link.last().bytes) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"reason\":\"in_flight\"}");
}

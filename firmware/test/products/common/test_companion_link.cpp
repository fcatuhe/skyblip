#include <cstring>
#include <string>

#include "core/events/link.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/confirm.h"
#include "test/support/confirm_glass.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

void taxi(Rig& rig, uint32_t seconds) { rig.seconds(seconds, 0, 300); }
void fly(Rig& rig, uint32_t seconds) { rig.seconds(seconds, 25000, 900); }

int config_frames(Rig& rig) { return rig.platform.link().count_on(events::Endpoint::Config); }

std::string last_frame_on(Rig& rig, events::Endpoint endpoint) {
    const auto& sent = rig.platform.link().sent;
    for (auto it = sent.rbegin(); it != sent.rend(); ++it)
        if (it->endpoint == endpoint) return link_text(it->bytes);
    return std::string();
}

}

TEST_CASE("companion link: the product raises LinkUp through its own platform, not by hand") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 3);
    REQUIRE_FALSE(rig.link_up());

    rig.raise_link(0x0042);
    CHECK(rig.platform.link().up());
    rig.run_for(100);
    CHECK(rig.link_up());
    CHECK_FALSE(rig.product.config_link().config().claim().held());
    rig.send("{\"command\":\"get\"}");
    rig.run_for(100);
    CHECK(rig.product.config_link().config().claim_holder() == 0x0042);

    rig.drop_link();
    CHECK_FALSE(rig.platform.link().up());
    rig.run(rig.now_ms, rig.now_ms + 100);
    CHECK_FALSE(rig.link_up());
    CHECK_FALSE(rig.product.config_link().config().claim().held());
}

TEST_CASE(
    "companion link: a connected tablet's gauge moves without asking, and stops when it goes") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 4);
    rig.platform.link().clear();

    rig.platform.battery().divider_mv = 3900;
    taxi(rig, 3);
    CHECK(config_frames(rig) == 0);

    rig.raise_link();
    rig.run_for(100);
    REQUIRE(rig.link_up());
    CHECK(config_frames(rig) == 0);

    rig.platform.battery().divider_mv = 3600;
    taxi(rig, 4);
    const int pushed = config_frames(rig);
    CHECK(pushed >= 1);
    const std::string status = last_frame_on(rig, events::Endpoint::Config);
    CHECK(status.find("\"command\":\"status\"") != std::string::npos);
    CHECK(status.find("\"battery_percent\"") != std::string::npos);

    rig.drop_link();
    rig.run_for(100);
    REQUIRE_FALSE(rig.link_up());

    rig.platform.battery().external_power = true;
    rig.platform.battery().divider_mv = 4100;
    taxi(rig, 5);
    CHECK(config_frames(rig) == pushed);
}

TEST_CASE("companion link: a callsign is written by an app and authorised on the glass" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 6);
    REQUIRE(rig.settings().flown().callsign[0] == 0);

    rig.send("{\"command\":\"set\",\"callsign\":\"F-JABC\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Set);
    CHECK(rig.settings().flown().callsign[0] == 0);
    go::ConfirmSnapshot expect;
    expect.title = common::pending_title(common::Pending::Set);
    expect.detail = "CALLSIGN F-JABC";
    expect.seconds_left = seconds_left_on(rig.product.screen().framebuffer());
    CHECK(expect.seconds_left > 0);
    go::Glass prompt_page;
    go::draw_confirm(prompt_page, expect);
    CHECK(std::memcmp(rig.product.screen().framebuffer().data(), prompt_page.data(),
                      go::Glass::kBytes) == 0);

    rig.press();
    rig.run_for(1000);
    CHECK(std::string(rig.settings().flown().callsign) == "F-JABC");
}

TEST_CASE("companion link: a Go arms a capture a page asks for once the glass is answered") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 3);
    rig.raise_link(1);
    rig.platform.link().push_rx(link_frame(events::Endpoint::Config, 1,
                                           "{\"command\":\"capture\",\"profile\":\"power_run\"}"));
    taxi(rig, 1);
    CHECK(last_frame_on(rig, events::Endpoint::Config) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"pending\":true,"
          "\"reason\":\"confirm_capture\"}");
    REQUIRE(rig.product.screen().prompt() == common::Pending::Capture);
    CHECK(std::string(rig.product.config_link().config().prompt_detail()) == "START A POWER RUN");
    CHECK_FALSE(rig.product.capture().capturing());

    rig.run_for(3000);
    rig.press();
    rig.run_for(1000);
    CHECK(last_frame_on(rig, events::Endpoint::Config) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":true,\"reason\":\"capture\"}");
    CHECK(rig.product.diagnostics().armed());
    CHECK(rig.product.diagnostics().profile() == diagnostics::Profile::PowerRun);
    rig.run(rig.now_ms, rig.now_ms + 2000);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::AliveCapturing);
}

TEST_CASE(
    "companion link: the capture prompt shows its own words, not the end of the settings one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 6);

    rig.send("{\"command\":\"set\",\"callsign\":\"F-JABC\",\"alarm\":2}");
    rig.run_for(3000);
    REQUIRE(std::string(rig.product.config_link().config().prompt_detail()) ==
            "CALLSIGN F-JABC\nALARM SOFT");
    rig.press();
    rig.run_for(1000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::None);

    rig.send("{\"command\":\"capture\",\"profile\":\"power_run\"}");
    rig.run_for(1000);
    REQUIRE(rig.product.screen().prompt() == common::Pending::Capture);
    CHECK(std::string(rig.product.config_link().config().prompt_detail()) == "START A POWER RUN");
}

TEST_CASE("companion link: a callsign written in flight is refused, not staged") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    fly(rig, 6);

    rig.send("{\"command\":\"set\",\"callsign\":\"F-JABC\"}");
    rig.run_for(3000);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
    rig.press();
    rig.run_for(200);
    CHECK(rig.settings().flown().callsign[0] == 0);
}

TEST_CASE("companion link: a connection that drops takes the standing prompt with it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    REQUIRE(rig.product.config_link().config().flight_state() == flight::FlightState::Ground);

    rig.raise_link();
    rig.send("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Dfu);
    REQUIRE(rig.product.screen().prompt() == common::Pending::Dfu);

    rig.drop_link();
    rig.run_for(200);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
    CHECK(rig.product.screen().prompt() == common::Pending::None);
    CHECK_FALSE(rig.product.config_link().config().upload_allowed());
}

TEST_CASE("companion link: a dropped connection closes the upload window it opened") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);

    rig.raise_link();
    rig.send("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Dfu);
    rig.press();
    rig.run_for(200);
    REQUIRE(rig.product.config_link().config().upload_allowed());

    rig.drop_link();
    rig.run_for(200);
    CHECK_FALSE(rig.product.config_link().config().upload_allowed());
}

TEST_CASE("companion link: a link dropped mid-offload leaves the log ready for the next one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    rig.seconds(60, 50000, 800);
    taxi(rig, 40);
    REQUIRE(rig.product.flight_log().records_written() > 0);

    rig.raise_link(11);
    rig.send_log("{\"command\":\"erase\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::EraseLog);

    rig.drop_link();
    rig.run_for(200);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
    CHECK_FALSE(rig.product.flight_log().erasing());

    rig.platform.link().clear();
    rig.raise_link(12);
    rig.send_log("{\"command\":\"list\"}");
    rig.run_for(200);
    REQUIRE(rig.link_up());
    CHECK(rig.product.config_link().config().claim_holder() == 12);
    CHECK(rig.platform.link().count_on(events::Endpoint::Log) >= 1);
    CHECK(last_frame_on(rig, events::Endpoint::Log).find("\"sessions\"") != std::string::npos);
}

TEST_CASE("companion link: a late MTU exchange is the same phone, not a new one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);

    rig.platform.link().declare_payload_bytes(ports::kMinimumLinkPayloadBytes);
    rig.raise_link(5);
    rig.send("{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    rig.run_for(3000);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Dfu);

    rig.platform.link().declare_payload_bytes(182);
    rig.run_for(200);
    CHECK(rig.link_up());
    CHECK(rig.product.config_link().config().claim_holder() == 5);
    CHECK(rig.product.config_link().config().pending() == common::Pending::Dfu);
}

TEST_CASE("companion link: two centrals read the same traffic stream" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 3);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.run_for(100);
    REQUIRE(rig.platform.link().links() == 2);

    rig.platform.link().clear();
    taxi(rig, 3);
    CHECK(rig.platform.link().count_to(0, events::Endpoint::Nmea) >= 3);
}

TEST_CASE("companion link: the first app to ask holds config, and the second is told who has it" *
          doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_from(1, "{\"command\":\"get\"}");
    rig.run_for(200);
    REQUIRE(rig.product.config_link().config().claim_holder() == 1);
    REQUIRE(rig.platform.link().count_to(1, events::Endpoint::Config) == 1);

    rig.platform.link().clear();
    rig.send_from(2, "{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    rig.run_for(200);
    const std::string refusal = rig.last_on(events::Endpoint::Config);
    CHECK(refusal.find("\"reason\":\"claimed\"") != std::string::npos);
    CHECK(rig.platform.link().count_to(2, events::Endpoint::Config) == 1);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
}

TEST_CASE("companion link: a reply is sized for the app that asked, not the narrowest link") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.platform.link().declare_payload_bytes(2, ports::kMinimumLinkPayloadBytes);
    rig.send_from(1, "{\"command\":\"get\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    REQUIRE(rig.platform.link().count_to(1, events::Endpoint::Config) == 1);
    CHECK(rig.last_on(events::Endpoint::Config).size() > ports::kMinimumLinkPayloadBytes);
    CHECK(rig.platform.link().refused_oversize == 0);
}

TEST_CASE("companion link: a second app leaving does not cancel the holder's prompt") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_from(1, "{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}");
    rig.run_for(200);
    REQUIRE(rig.product.config_link().config().pending() == common::Pending::Dfu);

    rig.drop_link(2);
    rig.run_for(200);
    CHECK(rig.product.config_link().config().pending() == common::Pending::Dfu);
    CHECK(rig.product.config_link().config().claim_holder() == 1);

    rig.drop_link(1);
    rig.run_for(200);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
    CHECK_FALSE(rig.product.config_link().config().claim().held());
    CHECK_FALSE(rig.link_up());

    rig.raise_link(2);
    rig.run_for(100);
    rig.send_from(2, "{\"command\":\"get\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(rig.product.config_link().config().claim_holder() == 2);
}

TEST_CASE("companion link: a set queued before its connection dropped claims nothing") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    common::ConfigService& config = rig.product.config_link().config();

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_from(1, "{\"command\":\"set\",\"aircraft_type\":4}");
    rig.run_for(3000);
    rig.tap();
    rig.run_for(1000);
    REQUIRE(last_frame_on(rig, events::Endpoint::Config).find("cancelled") != std::string::npos);

    rig.send_from(1, "{\"command\":\"set\",\"aircraft_type\":4}");
    rig.drop_link(1);
    rig.run_for(200);
    CHECK(config.pending() == common::Pending::None);
    CHECK(rig.product.screen().prompt() == common::Pending::None);
    CHECK_FALSE(config.claim().held());

    rig.send_from(2, "{\"command\":\"set\",\"aircraft_type\":4}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(config.claim_holder() == 2);
    CHECK(config.pending() == common::Pending::Set);
}

TEST_CASE(
    "companion link: a frame from the last connection on a reused session id reaches no one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    common::ConfigService& config = rig.product.config_link().config();

    rig.raise_link(1);
    rig.run_for(200);
    rig.send_from(1, "{\"command\":\"power_off\"}");
    rig.send_log_from(1, "{\"command\":\"erase\"}");
    rig.drop_link(1);
    rig.raise_link(1);
    rig.platform.link().clear();
    rig.run_for(200);
    CHECK(config.pending() == common::Pending::None);
    CHECK_FALSE(config.claim().held());
    CHECK(rig.platform.link().count_to(1, events::Endpoint::Config) == 0);

    rig.send_from(1, "{\"command\":\"get\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(config.claim_holder() == 1);
    CHECK(last_frame_on(rig, events::Endpoint::Config).find("\"command\":\"config\"") !=
          std::string::npos);
}

TEST_CASE("companion link: a log erase queued before its connection dropped claims nothing") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    common::ConfigService& config = rig.product.config_link().config();

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_log_from(1, "{\"command\":\"erase\"}");
    rig.drop_link(1);
    rig.run_for(200);
    CHECK(config.pending() == common::Pending::None);
    CHECK_FALSE(config.claim().held());

    rig.send_from(2, "{\"command\":\"get\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(config.claim_holder() == 2);
}

TEST_CASE("companion link: a second central leaving does not end the holder's refusal") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);

    rig.raise_link(1);
    rig.raise_link(2);
    rig.send_from(1, "{\"command\":\"set\",\"aircraft_type\":4}");
    rig.run_for(3000);
    rig.tap();
    rig.run_for(1000);
    REQUIRE(last_frame_on(rig, events::Endpoint::Config).find("cancelled") != std::string::npos);

    rig.drop_link(2);
    rig.run_for(200);
    rig.send_from(1, "{\"command\":\"set\",\"aircraft_type\":4}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(last_frame_on(rig, events::Endpoint::Config).find("refused_on_device") !=
          std::string::npos);
    CHECK(rig.product.config_link().config().pending() == common::Pending::None);
}

TEST_CASE("companion link: a config reply held for a phone that left never reaches the next one") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    taxi(rig, 20);
    rig.raise_link(1);
    rig.run_for(200);

    rig.platform.link().force_status(Status::WouldBlock, false);
    rig.send_from(1, "{\"command\":\"get\"}");
    rig.run_for(100);
    REQUIRE(rig.product.config_link().config().replying());

    rig.drop_link(1);
    rig.raise_link(1);
    rig.platform.link().force_status(Status::Ok);
    rig.platform.link().clear();
    rig.run(rig.now_ms, rig.now_ms + ports::kReplyWaitCeilingMs + 500);
    CHECK(rig.platform.link().count_to(1, events::Endpoint::Config) == 0);
}

#include <string>

#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"
#include "test/support/paired_link.h"
#include "test/support/registry_frames.h"

using namespace skyblip;

namespace {

constexpr const char* kAccepted = "{\"command\":\"acknowledgement\",\"acknowledge\":true}";

bool refused_with(const std::string& frame, const char* reason) {
    return frame.find("\"acknowledge\":false") != std::string::npos &&
           frame.find(reason) != std::string::npos;
}

void hold_through_power_off(BravoRig& rig) {
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.platform.set_button_down(true);
    rig.run_for(100);
    rig.send("{\"command\":\"power_off\"}");
    rig.run_for(1000);
    rig.platform.set_button_down(false);
}

std::string go_claim(bool paired, const char* call) {
    return complete_registry_frame(
        std::string("{\"command\":\"peer_claim\",\"boot_epoch\":7,\"alarm\":\"loud\",") + call +
        ",\"paired\":" + (paired ? "true" : "false") + "}");
}

constexpr const char* kNoCall =
    "\"announcing\":\"none\",\"announcement\":0,\"undismissed\":\"none\"";
constexpr const char* kAdvisory =
    "\"announcing\":\"advisory\",\"announcement\":1,\"undismissed\":\"advisory\"";

struct BlindPair {
    BravoRig rig{};
    PairedLink go{rig.platform.link()};

    BlindPair() {
        REQUIRE(rig.setup() == Status::Ok);
        rig.seconds_blind(2);
        REQUIRE(go.connect());
        REQUIRE(go.write(go_claim(false, kNoCall)) == Status::Ok);
        run_for(common::PromptAnswer::kAnswerSettleMs + 400);
        rig.press();
        REQUIRE(go.write(go_claim(true, kNoCall)) == Status::Ok);
        run_for(300);
        REQUIRE(rig.product.peer().paired());
    }

    void run_for(uint32_t span_ms) {
        for (uint32_t stepped = 0; stepped < span_ms; stepped += 10) {
            rig.step();
            go.pump();
            rig.now_ms += 10;
        }
    }

    void phone_sends(const char* json) {
        rig.platform.link().raise_link(2);
        rig.platform.link().push_rx(link_frame(events::Endpoint::Config, 2, json));
    }
};

uint32_t arming_pass_ms() {
    BravoRig dry;
    hold_through_power_off(dry);
    for (int pass = 0; pass < 200 && !dry.product.button().armed(); pass++) dry.run_for(10);
    REQUIRE(dry.product.button().armed());
    return dry.now_ms - 10;
}

}

TEST_CASE("bravo: a set from a phone blinks the prompt and one press stores it" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.send("{\"command\":\"set\",\"alarm\":\"visual\"}");
    rig.settle_prompt();
    REQUIRE(rig.product.button().prompt() == common::Pending::Set);
    CHECK(rig.lamp() == indication::Condition::Prompt);
    CHECK(rig.product.settings().alarm == bravo::Alarm::Loud);

    rig.press();
    rig.run_for(200);
    CHECK(rig.last_on(events::Endpoint::Config) == kAccepted);
    CHECK(rig.product.settings().alarm == bravo::Alarm::Visual);
    CHECK(rig.lamp() == indication::Condition::AliveLinked);
}

TEST_CASE("bravo: a prompt nobody answers expires, and nothing changes") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.send("{\"command\":\"set\",\"aircraft_address\":3958150}");
    rig.run_for(common::kPromptCeilingMs + 1000);
    CHECK(refused_with(rig.last_on(events::Endpoint::Config), "expired"));
    CHECK(rig.product.settings().aircraft_address == bravo::kAircraftAddressUnset);
    CHECK(rig.product.button().prompt() == common::Pending::None);
}

TEST_CASE("bravo: presses made before the prompt stood are never spent on it" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.send("{\"command\":\"power_off\"}");
    rig.step();
    rig.press();
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.button().prompt() == common::Pending::PowerOff);
}

TEST_CASE("bravo: with no fix since boot a power-off from the phone stands, and one press obeys") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_blind(2);
    REQUIRE(rig.state().flight.confirmed_state == flight::FlightState::Unknown);
    rig.send("{\"command\":\"power_off\"}");
    rig.settle_prompt();
    REQUIRE(rig.lamp() == indication::Condition::Prompt);

    rig.press();
    CHECK(rig.product.shutdown().going_down());
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LinkRequest);
}

TEST_CASE("bravo: in flight a prompt is refused before it stands" * doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(20, 25000);
    REQUIRE(rig.state().flight.confirmed_state == flight::FlightState::Airborne);
    rig.send("{\"command\":\"recovery\"}");
    rig.run_for(200);
    CHECK(refused_with(rig.last_on(events::Endpoint::Config), "in_flight"));
    CHECK(rig.product.button().prompt() == common::Pending::None);
}

TEST_CASE("bravo: in flight an advisory flickers the lamp and sounds, and one press dismisses it" *
          doctest::test_suite("main")) {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(20, 25000);
    REQUIRE(rig.state().flight.confirmed_state == flight::FlightState::Airborne);
    rig.hear_aircraft(0x3C6586, 800);
    rig.seconds_with_fix(1, 25000);
    REQUIRE(rig.state().alarm_undismissed == traffic::Level::Advisory);
    CHECK(rig.lamp() == indication::Condition::Alarm);
    CHECK(rig.platform.annunciator().tone_commands() > 0);

    rig.press();
    CHECK(rig.state().alarm_undismissed == traffic::Level::None);
    CHECK(rig.state().alarm_level == traffic::Level::Advisory);
    CHECK(rig.lamp() == indication::Condition::Alive);
}

TEST_CASE("bravo: visual flickers the lamp in silence, and off leaves the lamp to the fix") {
    for (const bravo::Alarm alarm : {bravo::Alarm::Visual, bravo::Alarm::Off}) {
        CAPTURE(static_cast<int>(alarm));
        BravoRig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.product.settings().alarm = alarm;
        rig.seconds_with_fix(20, 25000);
        rig.hear_aircraft(0x3C6586, 800);
        rig.seconds_with_fix(1, 25000);
        REQUIRE(rig.state().alarm_level == traffic::Level::Advisory);
        CHECK(rig.platform.annunciator().tone_commands() == 0);
        const bool shown = alarm == bravo::Alarm::Visual;
        CHECK((rig.lamp() == indication::Condition::Alarm) == shown);
        CHECK((rig.state().alarm_undismissed == traffic::Level::Advisory) == shown);
    }
}

TEST_CASE("bravo: a press held through a prompt's arrival, and one press after, allow nothing") {
    const char* const prompts[] = {
        "{\"command\":\"set\",\"alarm\":\"visual\"}",
        "{\"command\":\"dfu\",\"version\":\"0.2.0+15\"}",
        "{\"command\":\"recovery\"}",
        "{\"command\":\"power_off\"}",
        "{\"command\":\"gnss_cold_start\"}",
        "{\"command\":\"capture\",\"profile\":\"full\"}",
    };
    for (const char* prompt : prompts) {
        CAPTURE(prompt);
        BravoRig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.seconds_with_fix(2);
        rig.platform.set_button_down(true);
        rig.run_for(100);
        rig.send(prompt);
        rig.run_for(1000);
        REQUIRE(rig.product.button().answering());
        CHECK_FALSE(rig.product.button().armed());

        rig.platform.set_button_down(false);
        rig.run_for(100);
        rig.press();
        rig.run_for(2000);
        CHECK(rig.product.button().answering());
        CHECK_FALSE(rig.product.config_link().config().receiving_firmware());
        CHECK_FALSE(rig.product.shutdown().going_down());
        CHECK(rig.product.settings().alarm == bravo::Alarm::Loud);
        CHECK_FALSE(rig.product.capture().capturing());
        CHECK(rig.last_on(events::Endpoint::Config).find("\"acknowledge\":true") ==
              std::string::npos);
    }
}

TEST_CASE("bravo: the gesture stays disarmed while the button is down, and arms once it settles") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.platform.set_button_down(true);
    rig.run_for(100);
    rig.send("{\"command\":\"power_off\"}");
    rig.run_for(1500);
    CHECK_FALSE(rig.product.button().armed());
    rig.platform.set_button_down(false);
    rig.run_for(common::PromptAnswer::kAnswerSettleMs - 300);
    CHECK_FALSE(rig.product.button().armed());
    rig.run_for(500);
    REQUIRE(rig.product.button().armed());

    rig.press();
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LinkRequest);
}

TEST_CASE("bravo: a replaced prompt cannot spend a hold begun on the one it replaced") {
    BravoRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds_with_fix(2);
    rig.send("{\"command\":\"set\",\"aircraft_address\":3958150}");
    rig.run_for(1500);
    REQUIRE(rig.product.button().armed());
    rig.platform.set_button_down(true);
    rig.run_for(100);
    rig.platform.link().drop_link();
    rig.raise_link(2);
    rig.send("{\"command\":\"set\",\"alarm\":\"visual\"}");
    rig.run_for(800);
    REQUIRE(rig.product.config_link().config().claim_holder() == 2);
    REQUIRE(rig.product.button().prompt() == common::Pending::Set);
    rig.platform.set_button_down(false);
    rig.run_for(100);
    rig.press();
    rig.run_for(200);
    CHECK(rig.product.button().prompt() == common::Pending::Set);
    CHECK(rig.product.settings().alarm == bravo::Alarm::Loud);
}

TEST_CASE("bravo: a press that began before the gesture armed is never spent on it") {
    const uint32_t armed_ms = arming_pass_ms();

    BravoRig rig;
    hold_through_power_off(rig);
    rig.run_for(armed_ms - 20 - rig.now_ms);
    rig.platform.set_button_down(true);
    rig.run_for(100);
    CHECK_FALSE(rig.product.button().armed());
    rig.platform.set_button_down(false);
    rig.run_for(100);
    rig.press();
    rig.run_for(200);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.button().prompt() == common::Pending::PowerOff);
}

TEST_CASE(
    "bravo: after a press that began before arming, the accepting press waits a quiet window") {
    const uint32_t armed_ms = arming_pass_ms();

    BravoRig rig;
    hold_through_power_off(rig);
    rig.run_for(armed_ms - 20 - rig.now_ms);
    rig.platform.set_button_down(true);
    rig.run_for(100);
    rig.platform.set_button_down(false);
    rig.run_for(50);
    rig.press();
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.button().prompt() == common::Pending::PowerOff);

    rig.run_for(common::PromptAnswer::kAnswerSettleMs + 100);
    rig.press();
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LinkRequest);
}

TEST_CASE("bravo: an advisory outranks a prompt, and its press only dismisses") {
    BlindPair pair;
    BravoRig& rig = pair.rig;
    REQUIRE(rig.state().flight.confirmed_state == flight::FlightState::Unknown);
    pair.phone_sends("{\"command\":\"power_off\"}");
    pair.run_for(common::PromptAnswer::kAnswerSettleMs + 400);
    REQUIRE(rig.lamp() == indication::Condition::Prompt);
    REQUIRE(rig.product.button().armed());

    REQUIRE(pair.go.write(go_claim(true, kAdvisory)) == Status::Ok);
    pair.run_for(300);
    REQUIRE(rig.state().alarm_undismissed == traffic::Level::Advisory);
    CHECK(rig.lamp() == indication::Condition::Alarm);
    CHECK_FALSE(rig.product.button().armed());

    rig.press();
    CHECK(rig.state().alarm_undismissed == traffic::Level::None);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.button().prompt() == common::Pending::PowerOff);
}

TEST_CASE("bravo: a prompt back on the lamp after an advisory waits a quiet window for its press") {
    BlindPair pair;
    BravoRig& rig = pair.rig;
    pair.phone_sends("{\"command\":\"power_off\"}");
    REQUIRE(pair.go.write(go_claim(true, kAdvisory)) == Status::Ok);
    pair.run_for(common::PromptAnswer::kAnswerSettleMs + 400);
    REQUIRE(rig.lamp() == indication::Condition::Alarm);

    REQUIRE(pair.go.write(go_claim(true, kNoCall)) == Status::Ok);
    pair.run_for(100);
    REQUIRE(rig.lamp() == indication::Condition::Prompt);
    rig.press();
    CHECK_FALSE(rig.product.shutdown().going_down());

    pair.run_for(common::PromptAnswer::kAnswerSettleMs + 100);
    rig.press();
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LinkRequest);
}

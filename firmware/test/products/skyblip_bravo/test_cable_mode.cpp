#include "core/power/cable.h"
#include "core/power/shutdown.h"
#include "doctest/doctest.h"
#include "products/skyblip_bravo/settings.h"
#include "test/support/bravo_rig.h"

using namespace skyblip;

namespace {

void store_power_switch(BravoRig& rig, power::Switch power_switch) {
    bravo::Settings settings = bravo::defaults();
    settings.power_switch = power_switch;
    uint8_t blob[64];
    bravo::to_blob(settings, blob, sizeof(blob));
    REQUIRE(rig.platform.key_value().write("settings", blob, bravo::blob_size()) == Status::Ok);
}

void cable_wake(BravoRig& rig) {
    rig.platform.system_power().causes = power::ResetCause::UsbVbus | power::ResetCause::PowerOn;
    rig.platform.battery().external_power = true;
    rig.platform.battery().charger = events::ChargerLine::Charging;
}

void start_on_the_cable(BravoRig& rig) {
    store_power_switch(rig, power::Switch::Cable);
    rig.platform.battery().external_power = true;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(5000);
}

void pull_cable_for(BravoRig& rig, uint32_t span_ms) {
    rig.platform.battery().external_power = false;
    rig.run_for(span_ms, 1000);
}

int red_winks_over(BravoRig& rig, uint32_t span_ms) {
    int winks = 0;
    bool red = false;
    for (uint32_t spent_ms = 0; spent_ms < span_ms; spent_ms += 10) {
        rig.run_for(10, 10);
        const bool now_red = rig.platform.indicator().lamp() == indication::Colour::Red;
        if (now_red && !red) winks++;
        red = now_red;
    }
    return winks;
}

}

TEST_CASE("bravo: in cable mode the cable starts a switched-off unit, signed on as a press would" *
          doctest::test_suite("main")) {
    BravoRig rig;
    store_power_switch(rig, power::Switch::Cable);
    cable_wake(rig);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.boot_path() == power::BootPath::Run);
    CHECK(rig.product.reset_reason() == power::ResetReason::ChargerWake);
    CHECK(rig.state().started);
    rig.run_for(100, 10);
    CHECK(rig.platform.indicator().lamp() == indication::Colour::Green);
    CHECK(rig.platform.annunciator().vibrating());

    BravoRig button;
    cable_wake(button);
    REQUIRE(button.setup() == Status::Ok);
    CHECK(button.product.boot_path() == power::BootPath::Charge);
}

TEST_CASE(
    "bravo: in cable mode a cable gone for the hold winks the off sign in small, then "
    "switches the unit off for the cable" *
    doctest::test_suite("main")) {
    BravoRig rig;
    start_on_the_cable(rig);
    CHECK_FALSE(rig.state().power.cable_off_in_ms);
    CHECK(rig.product.alarm().indicator_condition() != indication::Condition::OffSoon);

    pull_cable_for(rig, 60000);
    REQUIRE(rig.state().power.cable_off_in_ms);
    CHECK(rig.product.alarm().indicator_condition() == indication::Condition::OffSoon);
    CHECK(red_winks_over(rig, 6000) == 6);

    pull_cable_for(rig, power::kCableGoneHoldMs - 60000 - 6000 - 5000);
    CHECK_FALSE(rig.product.shutdown().going_down());
    pull_cable_for(rig, 10000);
    REQUIRE(rig.product.shutdown().going_down());
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::CableGone);

    rig.run_for(10000);
    REQUIRE(rig.product.ready_to_power_off());
    CHECK_FALSE(rig.product.cable_returned());
    CHECK_FALSE(rig.product.charges_on_cable());
    rig.platform.system_power().system_off(rig.product.power_switch());
    CHECK(rig.platform.system_power().off_switch == power::Switch::Cable);
}

TEST_CASE("bravo: a cable back in the countdown puts the lamp back on the unit's state") {
    BravoRig rig;
    start_on_the_cable(rig);
    pull_cable_for(rig, 90000);
    REQUIRE(rig.product.alarm().indicator_condition() == indication::Condition::OffSoon);

    rig.platform.battery().external_power = true;
    rig.run_for(5000);
    CHECK_FALSE(rig.state().power.cable_off_in_ms);
    CHECK(rig.product.alarm().indicator_condition() != indication::Condition::OffSoon);
    pull_cable_for(rig, power::kCableGoneHoldMs - 10000);
    CHECK_FALSE(rig.product.shutdown().going_down());
}

TEST_CASE("bravo: on the button a pulled cable never counts down") {
    BravoRig rig;
    rig.platform.battery().external_power = true;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.power_switch() == power::Switch::Button);
    rig.run_for(5000);

    pull_cable_for(rig, 2 * power::kCableGoneHoldMs);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK_FALSE(rig.state().power.cable_off_in_ms);
    CHECK(rig.product.alarm().indicator_condition() != indication::Condition::OffSoon);
}

TEST_CASE("bravo: in cable mode a unit started by its button with no cable never counts down") {
    BravoRig rig;
    store_power_switch(rig, power::Switch::Cable);
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.boot_path() == power::BootPath::Run);

    pull_cable_for(rig, 2 * power::kCableGoneHoldMs);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK_FALSE(rig.state().power.cable_off_in_ms);
}

TEST_CASE(
    "bravo: a cable back while the unit parks for its loss restarts it, and a switch-off "
    "on the cable charges it switched off") {
    BravoRig rig;
    start_on_the_cable(rig);
    pull_cable_for(rig, power::kCableGoneHoldMs + 2000);
    REQUIRE(rig.product.shutdown().reason() == power::ShutdownReason::CableGone);
    rig.platform.battery().external_power = true;
    rig.run_for(10000);
    REQUIRE(rig.product.ready_to_power_off());
    CHECK(rig.product.cable_returned());

    BravoRig held;
    start_on_the_cable(held);
    held.product.shutdown().request(power::ShutdownReason::LongPress, held.now_ms);
    held.run_for(10000);
    REQUIRE(held.product.ready_to_power_off());
    CHECK_FALSE(held.product.cable_returned());
    CHECK(held.product.charges_on_cable());
}

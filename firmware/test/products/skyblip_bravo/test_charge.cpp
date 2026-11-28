// A switched-off Bravo on the cable: red while it charges, dark once it is charged or unplugged.
#include "doctest/doctest.h"
#include "test/support/bravo_rig.h"

using namespace skyblip;

namespace {

void cable_wake(BravoRig& rig, events::ChargerLine line) {
    rig.platform.system_power().causes = power::ResetCause::UsbVbus | power::ResetCause::PowerOn;
    rig.platform.battery().external_power = true;
    rig.platform.battery().charger = line;
}

power::ChargeVerdict charge_for(BravoRig& rig, uint32_t span_ms) {
    power::ChargeVerdict verdict = power::ChargeVerdict::Stay;
    const uint32_t until_ms = rig.now_ms + span_ms;
    for (; verdict == power::ChargeVerdict::Stay && rig.now_ms <= until_ms;
         rig.now_ms += power::kChargePassMs) {
        rig.platform.clock().set_milliseconds(rig.now_ms);
        verdict = rig.product.charge(rig.now_ms);
    }
    return verdict;
}

void run_until_off(BravoRig& rig) {
    for (int i = 0; i < 2000 && !rig.product.ready_to_power_off(); i++) rig.run_for(10);
}

}  // namespace

// The X1's charger drives no LED, so a cable into a switched-off Bravo showed nothing at all.
TEST_CASE("bravo: a cable into a switched-off unit lights the lamp red while the cell charges" *
          doctest::test_suite("main")) {
    BravoRig rig;
    cable_wake(rig, events::ChargerLine::Charging);
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.boot_path() == power::BootPath::Charge);
    CHECK(rig.platform.system_power().underway() == power::Underway::Charging);

    CHECK(charge_for(rig, 10000) == power::ChargeVerdict::Stay);
    CHECK(rig.platform.indicator().lamp() == indication::Colour::Red);
    CHECK(rig.product.charge_lit());
}

TEST_CASE("bravo: the charge path brings no part up, holds the radio in reset and signs nothing") {
    BravoRig rig;
    cable_wake(rig, events::ChargerLine::Charging);
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(charge_for(rig, 5000) == power::ChargeVerdict::Stay);
    CHECK(rig.platform.begins == 0);
    CHECK(rig.platform.radio().in_reset);
    CHECK(rig.platform.radio().commands_seen.empty());
    CHECK(rig.platform.link().advertise_calls == 0);
    CHECK_FALSE(rig.platform.haptic().enable_driven);
    CHECK(rig.platform.annunciator().motor_starts() == 0);
}

// SYSTEM OFF keeps the GPIOs, so a lamp left lit would run on the cell for days.
TEST_CASE("bravo: the end of the charge parks the lamp and switches the unit off" *
          doctest::test_suite("main")) {
    BravoRig rig;
    cable_wake(rig, events::ChargerLine::Charging);
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(charge_for(rig, 1000) == power::ChargeVerdict::Stay);

    rig.platform.battery().charger = events::ChargerLine::Released;
    CHECK(charge_for(rig, power::kChargerSettleMs + 1000) == power::ChargeVerdict::Off);
    CHECK_FALSE(rig.platform.indicator().lit());
    CHECK(rig.platform.indicator().parked());
}

TEST_CASE("bravo: a cable pulled in the charge path switches the unit off, lamp dark" *
          doctest::test_suite("main")) {
    BravoRig rig;
    cable_wake(rig, events::ChargerLine::Charging);
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(charge_for(rig, 1000) == power::ChargeVerdict::Stay);

    rig.platform.battery().external_power = false;
    rig.platform.battery().charger = events::ChargerLine::Released;
    CHECK(charge_for(rig, power::kChargePassMs) == power::ChargeVerdict::Off);
    CHECK_FALSE(rig.platform.indicator().lit());
}

// A cable into a full cell gets a moment for the charger to start, then the unit goes back off.
TEST_CASE("bravo: a cable into a full cell switches the unit back off, lamp never lit") {
    BravoRig rig;
    cable_wake(rig, events::ChargerLine::Released);
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(charge_for(rig, power::kChargerSettleMs + 1000) == power::ChargeVerdict::Off);
    CHECK(rig.platform.indicator().lightings() == 0);
}

TEST_CASE("bravo: a press in the charge path brings the device up and signs on" *
          doctest::test_suite("main")) {
    BravoRig rig;
    cable_wake(rig, events::ChargerLine::Charging);
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(charge_for(rig, 1000) == power::ChargeVerdict::Stay);

    rig.platform.set_button_down(true);
    CHECK(charge_for(rig, 200) == power::ChargeVerdict::Stay);
    rig.platform.set_button_down(false);
    CHECK(charge_for(rig, 1000) == power::ChargeVerdict::Run);
    CHECK(rig.product.boot_path() == power::BootPath::Run);
    CHECK(rig.product.flyable());
    CHECK(rig.platform.system_power().underway() == power::Underway::Running);

    rig.run_for(1000);
    CHECK(rig.platform.annunciator().motor_starts() > 0);
    CHECK(rig.platform.radio().listening_for_adsb());
}

// TLC's NoRetain: a watchdog in the charge path brought the device up on the cable by itself.
TEST_CASE("bravo: a fault in the charge path restarts into it, not into a running unit" *
          doctest::test_suite("main")) {
    BravoRig rig;
    rig.platform.system_power().causes = power::ResetCause::Watchdog;
    rig.platform.system_power().retained_underway = power::Underway::Charging;
    rig.platform.battery().external_power = true;
    rig.platform.battery().charger = events::ChargerLine::Charging;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.boot_path() == power::BootPath::Charge);
    CHECK(rig.platform.begins == 0);
}

// The 2 s hold with the cable in used to end in SYSTEM OFF, dark while the cell charged.
TEST_CASE("bravo: a switch-off with the cable in restarts into the charge path" *
          doctest::test_suite("main")) {
    for (const bool cable : {false, true}) {
        CAPTURE(cable);
        BravoRig rig;
        REQUIRE(rig.setup() == Status::Ok);
        rig.seconds_with_fix(1);
        rig.platform.battery().external_power = cable;
        rig.hold_button(power::kLongPressHoldMs + 200);
        run_until_off(rig);
        REQUIRE(rig.product.ready_to_power_off());
        CHECK(rig.product.charges_on_cable() == cable);
        CHECK(rig.platform.system_power().underway() == power::Underway::SwitchingOff);
    }
}

// TLC's CrashInShutdown: a fault during the park after a 2 s hold came back as a running unit.
TEST_CASE("bravo: a fault while switching off finishes switching off" *
          doctest::test_suite("main")) {
    for (const bool cable : {false, true}) {
        CAPTURE(cable);
        BravoRig rig;
        rig.platform.system_power().causes = power::ResetCause::Lockup;
        rig.platform.system_power().retained_underway = power::Underway::SwitchingOff;
        rig.platform.battery().external_power = cable;
        REQUIRE(rig.setup() == Status::Ok);
        CHECK(rig.product.boot_path() ==
              (cable ? power::BootPath::Charge : power::BootPath::SleepAgain));
        CHECK(rig.platform.begins == 0);
    }
}

TEST_CASE("bravo: a fault while running still runs, and leaves nothing under way") {
    BravoRig rig;
    rig.platform.system_power().causes = power::ResetCause::Watchdog;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.boot_path() == power::BootPath::Run);
    CHECK(rig.platform.system_power().underway() == power::Underway::Running);
}

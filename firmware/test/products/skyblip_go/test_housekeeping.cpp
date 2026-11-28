#include <cstring>

#include "core/events/link.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/platform.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/product.h"
#include "runtime/tasks.h"
#include "test/support/confirmed.h"
#include "test/support/housekeeping_rig.h"
#include "test/support/product_rig.h"

using namespace skyblip;

TEST_CASE("product: a long press parks the radio and the panel, then asks for the rails" *
          doctest::test_suite("main")) {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;
    REQUIRE(rig.product.board().rf().sleeps() == 0);

    rig.hold_button(power::kLongPressHoldMs + 200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LongPress);
    CHECK(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK(rig.product.board().rf().sleeps() == 1);
    CHECK_FALSE(rig.product.screen().powered());
    CHECK(rig.platform.chips().epd.last_full);

    rig.hold_button(power::kParkSettleMs + 1000);
    CHECK_FALSE(rig.product.ready_to_power_off());
    CHECK_FALSE(rig.platform.chips().epd.powered);

    rig.hold_button(power::kReleaseSettleMs + 200, false);
    CHECK(rig.product.ready_to_power_off());
}

TEST_CASE("product: a fault while switching off restarts into the refusal, not a device" *
          doctest::test_suite("main")) {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.platform.system_power().underway() == power::Underway::Running);
    rig.run(0, 1000);
    rig.now_ms = 1000;
    rig.hold_button(power::kLongPressHoldMs + 200);
    REQUIRE(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK(rig.platform.system_power().underway() == power::Underway::SwitchingOff);

    Rig restarted;
    restarted.platform.system_power().causes = power::ResetCause::Lockup;
    restarted.platform.system_power().retained_underway = power::Underway::SwitchingOff;
    REQUIRE(restarted.setup() == Status::Ok);
    CHECK(restarted.product.boot_path() == power::BootPath::SleepAgain);
    CHECK_FALSE(restarted.state().started);
}

TEST_CASE("product: the rails wait for the park frame, not only for the park window") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;

    rig.hold_button(power::kLongPressHoldMs + 200);
    REQUIRE(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    rig.platform.chips().epd.busy_stuck = true;

    rig.hold_button(power::kParkSettleMs, false);
    rig.hold_button(power::kReleaseSettleMs + 200, false);
    CHECK_FALSE(rig.product.ready_to_power_off());
    CHECK(rig.platform.chips().epd.powered);

    rig.platform.chips().epd.busy_stuck = false;
    rig.hold_button(200, false);
    CHECK(rig.product.ready_to_power_off());
    CHECK_FALSE(rig.platform.chips().epd.powered);
}

TEST_CASE("product: the rails wait for the radio to park, and go at the ceiling if it never does") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;
    rig.product.board().rf().defer_park = true;

    rig.hold_button(power::kLongPressHoldMs + 200);
    rig.hold_button(power::kParkSettleMs, false);
    rig.hold_button(power::kReleaseSettleMs + 200, false);
    REQUIRE_FALSE(rig.platform.chips().epd.powered);
    CHECK_FALSE(rig.product.ready_to_power_off());
    CHECK(rig.product.board().rf().abandons() == 0);

    rig.hold_button(go::kRadioParkCeilingMs + 100, false);
    CHECK(rig.product.ready_to_power_off());
    CHECK(rig.product.board().rf().abandons() == 1);
}

TEST_CASE("product: a radio that parks before the ceiling ends the wait without an abandon") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;
    rig.product.board().rf().defer_park = true;

    rig.hold_button(power::kLongPressHoldMs + 200);
    rig.hold_button(power::kParkSettleMs, false);
    rig.hold_button(power::kReleaseSettleMs + 200, false);
    REQUIRE_FALSE(rig.product.ready_to_power_off());

    rig.product.board().rf().finish_park();
    rig.hold_button(50, false);
    CHECK(rig.product.ready_to_power_off());
    CHECK(rig.product.board().rf().abandons() == 0);
}

TEST_CASE("product: a press while the radio parks holds the rails until the button is up again") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;
    rig.product.board().rf().defer_park = true;

    rig.hold_button(power::kLongPressHoldMs + 200);
    rig.hold_button(power::kParkSettleMs, false);
    rig.hold_button(power::kReleaseSettleMs + 200, false);
    REQUIRE(rig.product.shutdown().phase() == power::ShutdownPhase::Off);

    rig.hold_button(100);
    rig.product.board().rf().finish_park();
    rig.hold_button(50);
    CHECK_FALSE(rig.product.ready_to_power_off());

    rig.hold_button(power::kReleaseSettleMs / 2, false);
    CHECK_FALSE(rig.product.ready_to_power_off());
    rig.hold_button(power::kReleaseSettleMs, false);
    CHECK(rig.product.ready_to_power_off());
}

TEST_CASE("product: building the product touches no part, and setup probes the parts") {
    HousekeepingRig rig;
    const models::Bme280& barometer = rig.platform.barometer().chip;
    CHECK(rig.platform.chips().radio.commands_seen.empty());
    CHECK(rig.platform.chips().radio.reset_pulses == 0);
    CHECK(rig.platform.chips().haptic.enable_raises == 0);
    CHECK(rig.platform.chips().haptic.writes + rig.platform.chips().haptic.reads == 0);
    CHECK(barometer.writes + barometer.reads == 0);
    CHECK(rig.product.board().inventory().i2c_count == 0);

    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.platform.chips().radio.reset_pulses > 0);
    CHECK(rig.platform.chips().haptic.enable_raises > 0);
    CHECK(rig.product.board().inventory().i2c_count == 0);
    CHECK(ports::has(rig.product.capabilities(),
                     ports::Capability::Rf | ports::Capability::Barometer));
}

TEST_CASE("product: a radio that failed bring-up powers off with no wait and no abandon") {
    HousekeepingRig rig;
    rig.platform.chips().radio.fail_calibration = parts::sx1262::kErrorPllCalibration;
    REQUIRE(rig.setup() != Status::Ok);
    REQUIRE(ports::has(rig.product.capabilities(), ports::Capability::Rf));
    rig.run(0, 1000);
    rig.now_ms = 1000;
    rig.product.board().rf().defer_park = true;

    rig.hold_button(power::kLongPressHoldMs + 200);
    rig.hold_button(power::kParkSettleMs, false);
    rig.hold_button(power::kReleaseSettleMs + 200, false);
    CHECK(rig.product.ready_to_power_off());
    CHECK(rig.product.board().rf().abandons() == 0);
}

TEST_CASE("product: the hold that switches the device off does not page first") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 1000);
    rig.now_ms = 1000;
    const go::Page page = rig.product.screen().page();

    rig.hold_button(power::kLongPressHoldMs + 200);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LongPress);
    CHECK(rig.product.screen().page() == page);

    rig.hold_button(300, false);
    CHECK(rig.product.screen().page() == page);
    CHECK(rig.product.screen().mode() == go::Mode::Page);
}

TEST_CASE("product: a confirmed gnss_cold_start restarts the receiver once") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.on_ground();
    rig.run(rig.now_ms, 1000);

    rig.send("{\"command\":\"gnss_cold_start\"}");
    rig.run(1000, 1500);
    REQUIRE(rig.config().pending() == common::Pending::GnssColdStart);
    CHECK(rig.platform.chips().gnss.restarts == 0);

    rig.config().confirm();
    rig.run(1500, 3000);
    CHECK(rig.platform.chips().gnss.restarts == 1);
    CHECK(rig.platform.chips().gnss.factory_resets == 0);
    CHECK_FALSE(rig.product.shutdown().going_down());
}

TEST_CASE("product: a confirmed power_off over the link parks the device like a long press") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.on_ground();
    rig.run(rig.now_ms, 1000);

    rig.send("{\"command\":\"power_off\"}");
    rig.run(1000, 1500);
    CHECK(rig.config().pending() == common::Pending::PowerOff);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.board().rf().sleeps() == 0);

    rig.config().confirm();
    rig.run(1500, 2000);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LinkRequest);
    CHECK(rig.product.shutdown().phase() == power::ShutdownPhase::Parking);
    CHECK(rig.product.board().rf().sleeps() == 1);
    CHECK_FALSE(rig.product.screen().powered());

    CHECK_FALSE(taken(rig.config()));

    rig.run(2000, 2000 + power::kParkSettleMs + power::kReleaseSettleMs + 500);
    CHECK(rig.product.ready_to_power_off());
}

TEST_CASE("product: an unconfirmed power_off over the link turns nothing off") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.on_ground();
    rig.send("{\"command\":\"power_off\"}");
    rig.run(rig.now_ms, 5000);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.screen().powered());
    CHECK(rig.product.board().rf().sleeps() == 0);

    rig.config().cancel();
    rig.run(5000, 8000);
    CHECK_FALSE(rig.product.shutdown().going_down());

    HousekeepingRig flying;
    REQUIRE(flying.setup() == Status::Ok);
    flying.airborne();
    flying.send("{\"command\":\"power_off\"}");
    flying.run_for(2000);
    CHECK(flying.config().pending() == common::Pending::None);
    flying.config().confirm();
    flying.run(flying.now_ms, flying.now_ms + 2000);
    CHECK_FALSE(flying.product.shutdown().going_down());
}

TEST_CASE("product: a page tap is not a power-off") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.tap();
    rig.run(rig.now_ms, rig.now_ms + 2000);
    CHECK(rig.product.screen().page() == go::Page::Nearby);
    CHECK_FALSE(rig.product.shutdown().going_down());
    CHECK(rig.product.board().rf().sleeps() == 0);
}

TEST_CASE("product: a cell at its cutoff takes the device down on its own" *
          doctest::test_suite("main")) {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 2000);
    REQUIRE_FALSE(rig.product.power().cutoff());

    rig.platform.battery().divider_mv = 3100;
    rig.run(2000, 8000);
    CHECK(rig.product.power().cutoff());
    CHECK(rig.product.shutdown().going_down());
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LowBattery);
    CHECK(rig.product.board().rf().sleeps() == 1);

    rig.run(8000, 20000);
    CHECK(rig.product.ready_to_power_off());
}

TEST_CASE("product: a cell too flat to run refuses the boot instead of spending it") {
    HousekeepingRig rig;
    rig.platform.battery().divider_mv = power::kBootLockoutMv - 1;
    CHECK(rig.setup() == Status::Ok);
    CHECK(rig.product.boot_path() == power::BootPath::SleepAgain);
    CHECK(rig.platform.chips().epd.present_count == 0);
    CHECK_FALSE(rig.state().started);

    HousekeepingRig on_charge;
    on_charge.platform.battery().divider_mv = power::kBootLockoutMv - 1;
    on_charge.platform.battery().external_power = true;
    CHECK(on_charge.setup() == Status::Ok);
    CHECK(on_charge.product.boot_path() == power::BootPath::Run);

    HousekeepingRig healthy;
    healthy.platform.battery().divider_mv = power::kBootLockoutMv;
    CHECK(healthy.setup() == Status::Ok);
    CHECK(healthy.product.boot_path() == power::BootPath::Run);
}

TEST_CASE("product: a device that cannot fly still switches itself off on a flat cell") {
    constexpr ports::Capabilities kNoGnss = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Gnss));
    HousekeepingRig rig(kNoGnss);
    REQUIRE(rig.setup() == Status::Down);
    REQUIRE_FALSE(rig.product.flyable());

    rig.platform.battery().divider_mv = 3100;
    rig.run(0, 8000);
    CHECK(rig.product.power().cutoff());
    CHECK(rig.state().power.battery.valid);
    CHECK(rig.product.shutdown().reason() == power::ShutdownReason::LowBattery);

    rig.run(8000, 20000);
    CHECK(rig.product.ready_to_power_off());
}

TEST_CASE("product: critical comes before the cutoff, and a floating sense never acts") {
    HousekeepingRig warned;
    REQUIRE(warned.setup() == Status::Ok);
    warned.platform.battery().divider_mv = 3400;
    warned.run(0, 8000);
    CHECK(warned.state().power.level == power::PowerLevel::Critical);
    CHECK_FALSE(warned.product.power().cutoff());
    CHECK_FALSE(warned.product.shutdown().going_down());

    HousekeepingRig floating;
    REQUIRE(floating.setup() == Status::Ok);
    floating.platform.battery().divider_mv = 200;
    floating.run(0, 20000);
    CHECK(floating.product.power().implausible_samples() > 3);
    CHECK_FALSE(floating.product.power().cutoff());
    CHECK_FALSE(floating.product.shutdown().going_down());
}

TEST_CASE("product: the loop feeds the watchdog while it is flying and through a shutdown") {
    HousekeepingRig rig;
    REQUIRE(rig.setup() == Status::Ok);
    for (uint32_t now_ms = 0; now_ms <= 3 * runtime::kServiceSilenceCeilingMs; now_ms += 100) {
        rig.platform.clock().set_milliseconds(now_ms);
        rig.product.run_pass(now_ms);
        CHECK(rig.product.may_feed_watchdog(now_ms));
    }

    rig.now_ms = 3 * runtime::kServiceSilenceCeilingMs;
    rig.hold_button(power::kLongPressHoldMs + 200);
    REQUIRE(rig.product.shutdown().going_down());
    rig.hold_button(2 * runtime::kServiceSilenceCeilingMs);
    CHECK(rig.product.may_feed_watchdog(rig.now_ms));
}

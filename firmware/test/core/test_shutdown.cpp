#include <initializer_list>

#include "core/power/shutdown.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

TEST_CASE("shutdown: a short press is not a shutdown, a long one is" *
          doctest::test_suite("main")) {
    ShutdownSequencer shutdown;
    uint32_t now_ms = 0;
    shutdown.tick(now_ms, false);

    for (now_ms = 10; now_ms < 500; now_ms += 10) shutdown.tick(now_ms, true);
    shutdown.tick(now_ms, false);
    CHECK(shutdown.phase() == ShutdownPhase::Running);
    CHECK(shutdown.reason() == ShutdownReason::None);

    for (now_ms = 1000; now_ms < 1000 + kLongPressHoldMs + 100; now_ms += 10)
        shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);
    CHECK(shutdown.reason() == ShutdownReason::LongPress);
}

TEST_CASE("shutdown: the pad held through the press asks to be stowed, not switched off" *
          doctest::test_suite("main")) {
    ShutdownSequencer shutdown;
    uint32_t now_ms = 0;
    shutdown.tick(now_ms, false);
    for (now_ms = 10; now_ms <= 10 + kLongPressHoldMs; now_ms += 10)
        shutdown.tick(now_ms, true, true);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);
    CHECK(shutdown.reason() == ShutdownReason::Stow);
}

TEST_CASE("shutdown: a pad that was not held throughout is an ordinary power-off") {
    ShutdownSequencer late;
    uint32_t now_ms = 0;
    late.tick(now_ms, false);
    for (now_ms = 10; now_ms < 10 + kLongPressHoldMs / 2; now_ms += 10)
        late.tick(now_ms, true, true);
    for (; now_ms <= 10 + kLongPressHoldMs; now_ms += 10) late.tick(now_ms, true, false);
    CHECK(late.reason() == ShutdownReason::LongPress);

    ShutdownSequencer brushed;
    now_ms = 0;
    brushed.tick(now_ms, false);
    for (now_ms = 10; now_ms < 10 + kLongPressHoldMs / 2; now_ms += 10)
        brushed.tick(now_ms, true, false);
    for (; now_ms <= 10 + kLongPressHoldMs; now_ms += 10) brushed.tick(now_ms, true, true);
    CHECK(brushed.reason() == ShutdownReason::LongPress);
}

TEST_CASE("shutdown: a pad never seen up since boot is not a stow") {
    ShutdownSequencer stuck;
    uint32_t now_ms = 0;
    stuck.tick(now_ms, false, true);
    for (now_ms = 10; now_ms <= 10 + kLongPressHoldMs; now_ms += 10) stuck.tick(now_ms, true, true);
    CHECK(stuck.phase() == ShutdownPhase::Parking);
    CHECK(stuck.reason() == ShutdownReason::LongPress);

    ShutdownSequencer seen_up;
    seen_up.tick(0, false, false);
    seen_up.tick(10, false, true);
    for (now_ms = 20; now_ms <= 20 + kLongPressHoldMs; now_ms += 10)
        seen_up.tick(now_ms, true, true);
    CHECK(seen_up.reason() == ShutdownReason::Stow);
}

TEST_CASE("shutdown: the pad on its own switches nothing off" * doctest::test_suite("main")) {
    ShutdownSequencer shutdown;
    shutdown.tick(0, false);
    for (uint32_t now_ms = 10; now_ms < 30000; now_ms += 10) shutdown.tick(now_ms, false, true);
    CHECK(shutdown.phase() == ShutdownPhase::Running);
    CHECK(shutdown.reason() == ShutdownReason::None);
}

TEST_CASE("shutdown: a stow waits for the button like any other press") {
    ShutdownSequencer shutdown;
    shutdown.request(ShutdownReason::Stow, 0);
    for (uint32_t now_ms = 0; now_ms <= kParkSettleMs; now_ms += 10)
        shutdown.tick(now_ms, true, true);
    CHECK(shutdown.phase() == ShutdownPhase::AwaitRelease);
}

TEST_CASE("shutdown: the wake pin waits for the button to come up") {
    ShutdownSequencer shutdown;
    uint32_t now_ms = 0;
    shutdown.tick(now_ms, false);
    for (now_ms = 10; now_ms <= 10 + kLongPressHoldMs; now_ms += 10) shutdown.tick(now_ms, true);
    REQUIRE(shutdown.phase() == ShutdownPhase::Parking);

    for (; now_ms < 10 + kLongPressHoldMs + kParkSettleMs; now_ms += 10)
        shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);

    for (; now_ms < 30000; now_ms += 10) shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::AwaitRelease);
    CHECK_FALSE(shutdown.ready_to_power_off());

    const uint32_t released = now_ms;
    for (; now_ms < released + kReleaseSettleMs; now_ms += 10) shutdown.tick(now_ms, false);
    CHECK_FALSE(shutdown.ready_to_power_off());
    shutdown.tick(now_ms + kReleaseSettleMs, false);
    CHECK(shutdown.phase() == ShutdownPhase::Off);
    CHECK(shutdown.ready_to_power_off());
}

TEST_CASE("shutdown: a low-battery shutdown waits for the button it arms") {
    ShutdownSequencer shutdown;
    shutdown.request(ShutdownReason::LowBattery, 0);
    uint32_t now_ms = 0;
    for (; now_ms <= kParkSettleMs + 1000; now_ms += 10) shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::AwaitRelease);
    CHECK_FALSE(shutdown.ready_to_power_off());

    const uint32_t released = now_ms;
    for (; now_ms <= released + kReleaseSettleMs + 10; now_ms += 10) shutdown.tick(now_ms, false);
    CHECK(shutdown.ready_to_power_off());
}

TEST_CASE("shutdown: an install parks the panel like a power-off") {
    ShutdownSequencer shutdown;
    shutdown.request(ShutdownReason::Install, 0);
    CHECK(shutdown.going_down());
    uint32_t now_ms = 0;
    for (; now_ms < kParkSettleMs; now_ms += 10) shutdown.tick(now_ms, false);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);
    for (; now_ms < kParkSettleMs + kReleaseSettleMs + 50; now_ms += 10)
        shutdown.tick(now_ms, false);
    CHECK(shutdown.phase() == ShutdownPhase::Off);
    CHECK(shutdown.ready_to_power_off());
}

TEST_CASE("shutdown: a recovery leaves the button armed, since a press may be what finishes it") {
    ShutdownSequencer shutdown;
    shutdown.request(ShutdownReason::Recovery, 0);
    uint32_t now_ms = 0;
    for (; now_ms < kParkSettleMs + kReleaseSettleMs + 50; now_ms += 10)
        shutdown.tick(now_ms, false);
    CHECK(shutdown.ready_to_power_off());
}

TEST_CASE("shutdown: a device woken by the button does not switch itself off again") {
    ShutdownSequencer shutdown;
    for (uint32_t now_ms = 0; now_ms < 10000; now_ms += 10) shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::Running);

    uint32_t now_ms = 10000;
    shutdown.tick(now_ms, false);
    for (; now_ms <= 10000 + kLongPressHoldMs + 10; now_ms += 10) shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);
}

TEST_CASE("shutdown: low battery and the link take the same road as the button") {
    for (const ShutdownReason reason : {ShutdownReason::LowBattery, ShutdownReason::LinkRequest}) {
        ShutdownSequencer shutdown;
        shutdown.request(reason, 0);
        CHECK(shutdown.phase() == ShutdownPhase::Parking);
        CHECK(shutdown.reason() == reason);
        CHECK(shutdown.going_down());

        uint32_t now_ms = 0;
        for (; now_ms < kParkSettleMs + kReleaseSettleMs + 100; now_ms += 10)
            shutdown.tick(now_ms, false);
        CHECK(shutdown.ready_to_power_off());
    }
}

TEST_CASE(
    "shutdown: every road that leaves the unit off is signed, an install and a reboot are not") {
    using power::ShutdownReason;
    for (const ShutdownReason reason :
         {ShutdownReason::LongPress, ShutdownReason::Stow, ShutdownReason::LowBattery,
          ShutdownReason::LinkRequest, ShutdownReason::PeerPowerOff})
        CHECK(power::ends_switched_off(reason, false));
    CHECK_FALSE(power::ends_switched_off(ShutdownReason::Install, true));
    CHECK(power::ends_switched_off(ShutdownReason::Recovery, true));
    CHECK_FALSE(power::ends_switched_off(ShutdownReason::Recovery, false));
}

TEST_CASE("shutdown: only a physical button hold asks a paired peer to power off") {
    using power::ShutdownReason;
    for (const ShutdownReason reason : {ShutdownReason::LongPress, ShutdownReason::Stow})
        CHECK(power::asks_peer_to_power_off(reason));
    for (const ShutdownReason reason :
         {ShutdownReason::None, ShutdownReason::LowBattery, ShutdownReason::LinkRequest,
          ShutdownReason::Install, ShutdownReason::Recovery, ShutdownReason::CableGone,
          ShutdownReason::PeerPowerOff})
        CHECK_FALSE(power::asks_peer_to_power_off(reason));
}

TEST_CASE("shutdown: nothing cancels a shutdown once it has started") {
    ShutdownSequencer shutdown;
    shutdown.request(ShutdownReason::LowBattery, 0);
    shutdown.request(ShutdownReason::LinkRequest, 10);
    CHECK(shutdown.reason() == ShutdownReason::LowBattery);

    for (uint32_t now_ms = 0; now_ms < 20000; now_ms += 10) shutdown.tick(now_ms, false);
    CHECK(shutdown.phase() == ShutdownPhase::Off);
    shutdown.tick(20000, true);
    CHECK(shutdown.phase() == ShutdownPhase::Off);
}

TEST_CASE("shutdown: the hold is readable while it fills up") {
    ShutdownSequencer shutdown;
    shutdown.tick(0, false);
    CHECK(shutdown.held_ms(0) == 0);
    shutdown.tick(100, true);
    shutdown.tick(600, true);
    CHECK(shutdown.held_ms(600) == 500);
    shutdown.tick(700, false);
    CHECK(shutdown.held_ms(700) == 0);
}

TEST_CASE("shutdown: the press, the park and the settle span the 49.7-day wrap") {
    ShutdownSequencer shutdown;
    const uint32_t before = 0xFFFFFF00u;
    uint32_t now_ms = before;
    shutdown.tick(now_ms, false);

    shutdown.tick(now_ms, true);
    CHECK(shutdown.held_ms(before + 500u) == 500);
    for (now_ms = before; now_ms != before + kLongPressHoldMs - 10u; now_ms += 10)
        shutdown.tick(now_ms, true);
    CHECK(shutdown.phase() == ShutdownPhase::Running);
    shutdown.tick(before + kLongPressHoldMs, true);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);
    CHECK(shutdown.reason() == ShutdownReason::LongPress);

    const uint32_t parking_since = before + kLongPressHoldMs;
    shutdown.tick(parking_since + kParkSettleMs - 1u, true);
    CHECK(shutdown.phase() == ShutdownPhase::Parking);
    shutdown.tick(parking_since + kParkSettleMs, true);
    CHECK(shutdown.phase() == ShutdownPhase::AwaitRelease);

    const uint32_t released = parking_since + kParkSettleMs + 40u;
    shutdown.tick(released, false);
    shutdown.tick(released + kReleaseSettleMs - 1u, false);
    CHECK_FALSE(shutdown.ready_to_power_off());
    shutdown.tick(released + kReleaseSettleMs, false);
    CHECK(shutdown.phase() == ShutdownPhase::Off);
    CHECK(shutdown.ready_to_power_off());
}

namespace {

class RecordingSink : public power::PowerDownSink {
   public:
    void perform(power::PowerDownStep step) override {
        if (count < power::kPowerDownStepCount) steps[count++] = step;
    }
    int at(power::PowerDownStep step) const {
        for (int i = 0; i < count; i++)
            if (steps[i] == step) return i;
        return -1;
    }
    power::PowerDownStep steps[power::kPowerDownStepCount]{};
    int count{0};
};

}

TEST_CASE("power down: every step runs once, in the order the table declares") {
    RecordingSink sink;
    power_down(sink);
    REQUIRE(sink.count == kPowerDownStepCount);
    for (int i = 0; i < kPowerDownStepCount; i++) {
        CHECK(sink.steps[i] == kPowerDownOrder[i]);
        CHECK(sink.at(kPowerDownOrder[i]) == i);
    }
}

TEST_CASE("power down: the external flash is told to sleep while it still has a rail") {
    RecordingSink sink;
    power_down(sink);
    CHECK(sink.at(PowerDownStep::ExternalFlashDeepPowerDown) <
          sink.at(PowerDownStep::PeripheralRailOff));
    CHECK(sink.at(PowerDownStep::ExternalFlashDeepPowerDown) <
          sink.at(PowerDownStep::ExternalFlashLinesReleased));
}

TEST_CASE("power down: the panel's lines are released before its rail, not after") {
    RecordingSink sink;
    power_down(sink);
    CHECK(sink.at(PowerDownStep::PanelLinesReleased) < sink.at(PowerDownStep::PeripheralRailOff));
}

TEST_CASE("power down: the order lowers one rail and contains no regulator step") {
    constexpr PowerDownStep expected[] = {
        PowerDownStep::RadioSleep,
        PowerDownStep::ExternalFlashDeepPowerDown,
        PowerDownStep::ExternalFlashLinesReleased,
        PowerDownStep::PanelLinesReleased,
        PowerDownStep::SensorBusReleased,
        PowerDownStep::GnssStandby,
        PowerDownStep::GnssLinesReleased,
        PowerDownStep::PeripheralRailOff,
        PowerDownStep::WakePinArmed,
    };
    RecordingSink sink;
    power_down(sink);
    REQUIRE(sink.count == static_cast<int>(sizeof(expected) / sizeof(expected[0])));
    for (int i = 0; i < sink.count; i++) CHECK(sink.steps[i] == expected[i]);
}

TEST_CASE("power down: the GNSS is asked into standby before its lines and its rail go") {
    RecordingSink sink;
    power_down(sink);
    REQUIRE(sink.at(PowerDownStep::GnssStandby) >= 0);
    CHECK(sink.at(PowerDownStep::GnssStandby) < sink.at(PowerDownStep::GnssLinesReleased));
    CHECK(sink.at(PowerDownStep::GnssLinesReleased) < sink.at(PowerDownStep::PeripheralRailOff));
}

TEST_CASE("power down: the sensor bus is let go before the rail") {
    RecordingSink sink;
    power_down(sink);
    REQUIRE(sink.at(PowerDownStep::SensorBusReleased) >= 0);
    CHECK(sink.at(PowerDownStep::SensorBusReleased) < sink.at(PowerDownStep::PeripheralRailOff));
}

TEST_CASE("power down: every part is told before the rail drops, and the wake pin is armed after") {
    RecordingSink sink;
    power_down(sink);
    const int rail = sink.at(PowerDownStep::PeripheralRailOff);
    for (const PowerDownStep step :
         {PowerDownStep::RadioSleep, PowerDownStep::ExternalFlashDeepPowerDown,
          PowerDownStep::ExternalFlashLinesReleased, PowerDownStep::PanelLinesReleased,
          PowerDownStep::SensorBusReleased, PowerDownStep::GnssStandby,
          PowerDownStep::GnssLinesReleased}) {
        CHECK(sink.at(step) < rail);
    }
    CHECK(rail == kPowerDownStepCount - 2);
    CHECK(sink.at(PowerDownStep::WakePinArmed) == kPowerDownStepCount - 1);
}

TEST_CASE("power down: a switch-off asks the bootloader to skip DFU only where a press enters it") {
    CHECK(boot_magic_for_system_off(DfuButton::PressEntersDfu, false, Switch::Button) == 0x6d);
    CHECK(boot_magic_for_system_off(DfuButton::HoldEntersDfu, false, Switch::Button) == 0x00);
}

TEST_CASE("power down: a recovery asks every factory bootloader for the UF2 drive" *
          doctest::test_suite("main")) {
    CHECK(boot_magic_for_system_off(DfuButton::PressEntersDfu, true, Switch::Button) == 0x57);
    CHECK(boot_magic_for_system_off(DfuButton::HoldEntersDfu, true, Switch::Button) == 0x57);
}

TEST_CASE("power down: a cable-mode switch-off leaves no skip for the cable wake to meet" *
          doctest::test_suite("main")) {
    CHECK(boot_magic_for_system_off(DfuButton::PressEntersDfu, false, Switch::Cable) == 0x00);
    CHECK(boot_magic_for_system_off(DfuButton::HoldEntersDfu, false, Switch::Cable) == 0x00);
    CHECK(boot_magic_for_system_off(DfuButton::PressEntersDfu, true, Switch::Cable) == 0x57);
}

TEST_CASE("power down: the button stays unarmed where its wake press would enter DFU" *
          doctest::test_suite("main")) {
    CHECK_FALSE(button_wakes(DfuButton::PressEntersDfu, false, Switch::Cable));
    CHECK(button_wakes(DfuButton::PressEntersDfu, false, Switch::Button));
    CHECK(button_wakes(DfuButton::HoldEntersDfu, false, Switch::Cable));
    CHECK(ends_switched_off(ShutdownReason::CableGone, false));
}

TEST_CASE("power down: a cable-mode recovery still arms the wake button that starts it" *
          doctest::test_suite("main")) {
    CHECK(button_wakes(DfuButton::PressEntersDfu, true, Switch::Cable));
    CHECK(button_wakes(DfuButton::PressEntersDfu, true, Switch::Button));
    CHECK(button_wakes(DfuButton::HoldEntersDfu, true, Switch::Cable));
}

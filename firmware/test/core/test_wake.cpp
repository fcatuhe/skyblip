#include <initializer_list>
#include <string>

#include "core/power/cutoff.h"
#include "core/power/reset_reason.h"
#include "core/power/wake.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

TEST_CASE("reset: a fault cause outranks the benign one that came with it") {
    CHECK(classify(ResetCause::Watchdog | ResetCause::Software) == ResetReason::Watchdog);
    CHECK(classify(ResetCause::Lockup | ResetCause::Pin) == ResetReason::Lockup);
    CHECK(classify(ResetCause::Brownout | ResetCause::PowerOn) == ResetReason::Brownout);
    CHECK(classify(ResetCause::Watchdog | ResetCause::Lockup) == ResetReason::Watchdog);
}

TEST_CASE("reset: every cause the silicon can raise has one name") {
    CHECK(classify(ResetCause::None) == ResetReason::Unknown);
    CHECK(classify(ResetCause::PowerOn) == ResetReason::PowerOn);
    CHECK(classify(ResetCause::Pin) == ResetReason::Pin);
    CHECK(classify(ResetCause::Brownout) == ResetReason::Brownout);
    CHECK(classify(ResetCause::Software) == ResetReason::Software);
    CHECK(classify(ResetCause::Watchdog) == ResetReason::Watchdog);
    CHECK(classify(ResetCause::Lockup) == ResetReason::Lockup);
    CHECK(classify(ResetCause::LowPowerWake) == ResetReason::LowPowerWake);
    CHECK(classify(ResetCause::UsbVbus) == ResetReason::ChargerWake);
    CHECK(classify(ResetCause::Debug) == ResetReason::Debug);

    for (uint8_t i = 0; i <= static_cast<uint8_t>(ResetReason::Debug); i++) {
        const char* name = to_string(static_cast<ResetReason>(i));
        CHECK(name[0] != '\0');
    }
}

static BootCell healthy(uint16_t cell_mv = 3900) { return BootCell{cell_mv, true, false}; }

TEST_CASE("wake: a charger plugged into a sleeping device does not switch it on" *
          doctest::test_suite("main")) {
    const ResetCause charger = ResetCause::UsbVbus | ResetCause::PowerOn;
    CHECK(boot_path(charger, false, healthy()) == BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::UsbVbus, false, healthy()) == BootPath::SleepAgain);
    CHECK(classify(charger) == ResetReason::ChargerWake);
    CHECK(std::string(to_string(ResetReason::ChargerWake)) == "CHARGER WAKE");
}

TEST_CASE("wake: a pilot holding the button while plugging in gets the device" *
          doctest::test_suite("main")) {
    const ResetCause charger = ResetCause::UsbVbus | ResetCause::PowerOn;
    CHECK(boot_path(charger, true, healthy()) == BootPath::Run);
}

TEST_CASE("wake: no cause that could be a first power-on refuses a boot by itself") {
    CHECK(boot_path(ResetCause::PowerOn, false, healthy()) == BootPath::Run);
    CHECK(boot_path(ResetCause::None, false, healthy()) == BootPath::Run);
    CHECK(boot_path(ResetCause::Brownout, false, healthy()) == BootPath::Run);
}

TEST_CASE("wake: on a cell that can run, the button and the reset pin ask for a device") {
    CHECK(boot_path(ResetCause::LowPowerWake, false, healthy()) == BootPath::Run);
    CHECK(boot_path(ResetCause::Pin, false, BootCell{3900, true, true}) == BootPath::Run);
    CHECK(boot_path(ResetCause::Pin, false, healthy()) == BootPath::Run);
    CHECK(boot_path(ResetCause::Watchdog | ResetCause::UsbVbus, false, healthy()) == BootPath::Run);
    CHECK(boot_path(ResetCause::Software | ResetCause::UsbVbus | ResetCause::PowerOn, false,
                    healthy()) == BootPath::Run);
}

TEST_CASE("wake: a flat cell refuses the boot, whoever asks and however they ask" *
          doctest::test_suite("main")) {
    const BootCell flat = healthy(power::kFlatMv);
    CHECK(boot_path(ResetCause::LowPowerWake, true, flat) == BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::Pin, false, flat) == BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::PowerOn, false, flat) == BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::Watchdog, false, healthy(power::kFlatMv - 1)) ==
          BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::Brownout, false, flat) == BootPath::SleepAgain);

    CHECK(boot_path(ResetCause::PowerOn, false, healthy(kBootLockoutMv - 1)) ==
          BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::PowerOn, false, healthy(kBootLockoutMv)) == BootPath::Run);
}

TEST_CASE("wake: a unit that reset itself runs on any cell the cutoff would have kept flying") {
    const BootCell low = healthy((power::kFlatMv + kBootLockoutMv) / 2);
    for (const ResetCause fault :
         {ResetCause::Watchdog, ResetCause::Lockup, ResetCause::Software}) {
        CAPTURE(static_cast<uint32_t>(fault));
        CHECK(boot_path(fault, false, low) == BootPath::Run);
        CHECK(boot_path(fault, false, healthy(power::kFlatMv)) == BootPath::Run);
        CHECK(boot_path(fault, false, healthy(power::kFlatMv - 1)) == BootPath::SleepAgain);
    }
    CHECK(boot_path(ResetCause::PowerOn, false, low) == BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::LowPowerWake, true, low) == BootPath::SleepAgain);
    CHECK(boot_path(ResetCause::Pin, false, low) == BootPath::SleepAgain);
}

TEST_CASE("wake: a flat cell on the cable gets a device when a person asks for one") {
    BootCell on_charge = healthy(3000);
    on_charge.external_power = true;
    CHECK(boot_path(ResetCause::Pin, true, on_charge) == BootPath::Run);
    CHECK(boot_path(ResetCause::UsbVbus | ResetCause::PowerOn, false, on_charge) ==
          BootPath::SleepAgain);
}

TEST_CASE("wake: a cell nobody read never refuses a boot") {
    CHECK(boot_path(ResetCause::PowerOn, false, BootCell{}) == BootPath::Run);
    CHECK(boot_path(ResetCause::PowerOn, false, BootCell{3000, false, false}) == BootPath::Run);
    CHECK(boot_path(ResetCause::PowerOn, false, healthy(200)) == BootPath::Run);
    CHECK(boot_path(ResetCause::PowerOn, false, healthy(kImplausibleFloorMv)) == BootPath::Run);
}

TEST_CASE("wake: the boot a flat cell refuses names it for the unit that never shut down") {
    CHECK(refused_frame(healthy(power::kFlatMv), CellOnGlass::None) == RefusedFrame::FlatCell);
    CHECK(refused_frame(healthy(kBootLockoutMv - 1), CellOnGlass::None) == RefusedFrame::FlatCell);

    CHECK(refused_frame(healthy(power::kFlatMv), CellOnGlass::Flat) == RefusedFrame::Leave);
}

TEST_CASE("wake: a flat cell refused under the low word names itself instead") {
    CHECK(refused_frame(healthy(kBootLockoutMv - 1), CellOnGlass::Low) == RefusedFrame::FlatCell);
    CHECK(refused_frame(healthy(power::kFlatMv), CellOnGlass::Low) == RefusedFrame::FlatCell);
}

TEST_CASE("wake: a charger wake that reaches the refusal takes the word back off the glass") {
    BootCell on_charge = healthy(3000);
    on_charge.external_power = true;
    CHECK(refused_frame(on_charge, CellOnGlass::Flat) == RefusedFrame::Wordmark);
    CHECK(refused_frame(on_charge, CellOnGlass::Low) == RefusedFrame::Wordmark);
    CHECK(refused_frame(on_charge, CellOnGlass::None) == RefusedFrame::Leave);

    CHECK(refused_frame(BootCell{}, CellOnGlass::Flat) == RefusedFrame::Wordmark);
    CHECK(refused_frame(healthy(200), CellOnGlass::None) == RefusedFrame::Leave);
}

TEST_CASE("wake: a charger wake is named without hiding a fault that came with it") {
    CHECK(classify(ResetCause::Watchdog | ResetCause::UsbVbus) == ResetReason::Watchdog);
    CHECK(classify(ResetCause::Pin | ResetCause::UsbVbus) == ResetReason::Pin);
}

TEST_CASE("wake: in cable mode a cable plugged into a sleeping device switches it on" *
          doctest::test_suite("main")) {
    const ResetCause cable = ResetCause::UsbVbus | ResetCause::PowerOn;
    BootCell on_cable = healthy(3000);
    on_cable.external_power = true;
    CHECK(boot_path(cable, false, healthy(), Switch::Cable) == BootPath::Run);
    CHECK(boot_path(cable, false, on_cable, Switch::Cable) == BootPath::Run);
    CHECK(boot_path(cable, false, healthy(), Switch::Button) == BootPath::SleepAgain);
    CHECK(boot_path(cable, false, healthy(kBootLockoutMv - 1), Switch::Cable) ==
          BootPath::SleepAgain);
}

TEST_CASE("wake: on a board that shows its own charge, a cable wake runs the charge path" *
          doctest::test_suite("main")) {
    const ResetCause cable = ResetCause::UsbVbus | ResetCause::PowerOn;
    BootCell on_cable = healthy(3900);
    on_cable.external_power = true;
    CHECK(boot_path(cable, false, on_cable, Switch::Button, Underway::Running, true) ==
          BootPath::Charge);
    CHECK(boot_path(cable, false, healthy(), Switch::Button, Underway::Running, true) ==
          BootPath::Charge);
    CHECK(boot_path(cable, true, on_cable, Switch::Button, Underway::Running, true) ==
          BootPath::Run);
    CHECK(boot_path(cable, false, on_cable, Switch::Cable, Underway::Running, true) ==
          BootPath::Run);
}

TEST_CASE("wake: a restart in the charge path goes back to it, never to a running device" *
          doctest::test_suite("main")) {
    BootCell on_cable = healthy(3900);
    on_cable.external_power = true;
    for (const ResetCause fault :
         {ResetCause::Watchdog, ResetCause::Lockup, ResetCause::Software}) {
        CAPTURE(static_cast<uint32_t>(fault));
        CHECK(boot_path(fault, false, on_cable, Switch::Button, Underway::Charging, true) ==
              BootPath::Charge);
        CHECK(boot_path(fault, false, healthy(), Switch::Button, Underway::Charging, true) ==
              BootPath::Charge);
        CHECK(boot_path(fault, false, on_cable, Switch::Button, Underway::Charging, false) ==
              BootPath::SleepAgain);
        CHECK(boot_path(fault, true, on_cable, Switch::Button, Underway::Charging, true) ==
              BootPath::Run);
    }
}

TEST_CASE("wake: a restart while the unit switched itself off finishes switching off" *
          doctest::test_suite("main")) {
    BootCell on_cable = healthy(3900);
    on_cable.external_power = true;
    for (const ResetCause fault :
         {ResetCause::Watchdog, ResetCause::Lockup, ResetCause::Software}) {
        CAPTURE(static_cast<uint32_t>(fault));
        CHECK(boot_path(fault, false, healthy(), Switch::Button, Underway::SwitchingOff) ==
              BootPath::SleepAgain);
        CHECK(boot_path(fault, false, on_cable, Switch::Cable, Underway::SwitchingOff) ==
              BootPath::SleepAgain);
        CHECK(boot_path(fault, false, on_cable, Switch::Button, Underway::SwitchingOff, true) ==
              BootPath::Charge);
        CHECK(boot_path(fault, false, healthy(), Switch::Button, Underway::SwitchingOff, true) ==
              BootPath::SleepAgain);
        CHECK(boot_path(fault, true, healthy(), Switch::Button, Underway::SwitchingOff) ==
              BootPath::Run);
    }
    CHECK(boot_path(ResetCause::Pin, false, healthy(), Switch::Button, Underway::SwitchingOff) ==
          BootPath::Run);
}

TEST_CASE("wake: what a path leaves under way is what a restart from it goes back to") {
    CHECK(underway_for(BootPath::Run) == Underway::Running);
    CHECK(underway_for(BootPath::SleepAgain) == Underway::SwitchingOff);
    CHECK(underway_for(BootPath::Charge) == Underway::Charging);
}

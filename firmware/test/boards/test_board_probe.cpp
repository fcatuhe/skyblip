#include <string>

#include "boards/lilygo/t_echo_plus/board.h"
#include "core/bus/bus.h"
#include "doctest/doctest.h"
#include "hardware/platform/host/platform.h"

using namespace skyblip;

namespace {

using Board = boards::TEchoPlus<platform::host::Platform>;
using boards::t_echo_plus::kRtcAddress;

}

TEST_CASE("board: one scan, taken when the page asks, names everything on the sensor bus") {
    platform::host::Platform platform;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();
    CHECK(board.inventory().i2c_count == 0);
    CHECK(board.take_bus_inventory());
    CHECK_FALSE(board.take_bus_inventory());

    const ports::Inventory& inventory = board.inventory();

    CHECK(int(inventory.barometer_address) == 0x76);
    CHECK(inventory.has_i2c_address(0x76));
    CHECK_FALSE(inventory.has_i2c_address(0x77));

    CHECK(inventory.has_i2c_address(parts::Drv2605::kAddress));

    CHECK(inventory.has_i2c_address(kRtcAddress));
    CHECK(inventory.rtc_fitted);
    CHECK(inventory.has_i2c_address(parts::Bhi260::kAddress));

    for (uint8_t i = 1; i < inventory.i2c_count; i++)
        CHECK(inventory.i2c_addresses[i - 1] < inventory.i2c_addresses[i]);
}

TEST_CASE("board: a haptic that answers the bus is a capability, and it is the part" *
          doctest::test_suite("main")) {
    platform::host::Platform platform;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();

    CHECK(ports::has(board.capabilities(), ports::Capability::Haptic));
    CHECK(board.inventory().haptic == ports::HapticKind::WaveformDriver);
    CHECK(board.haptic().ready());

    ports::Roles roles = board.roles();
    models::Drv2605& chip = platform.chips().haptic;
    CHECK_FALSE(chip.moving());

    roles.annunciator.vibrate();
    CHECK(chip.moving());
    roles.annunciator.still();
    CHECK_FALSE(chip.moving());
}

TEST_CASE("board: the T-Echo Plus drives its motor as an ERM in open loop, uncalibrated") {
    platform::host::Platform platform;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();
    models::Drv2605& chip = platform.chips().haptic;

    CHECK(chip.erm_selected());
    CHECK(chip.open_loop());
    CHECK(chip.calibrations == 0);
    CHECK_FALSE(board.haptic().calibration().ran);
}

TEST_CASE("board: an output left on past its ceiling is cut, the motor and the buzzer both") {
    platform::host::Platform platform;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();
    ports::Roles roles = board.roles();
    models::Drv2605& chip = platform.chips().haptic;
    bus::State state{};

    roles.annunciator.vibrate();
    board.poll(state, 100);
    board.poll(state, 100 + annunciation::kAnnunciatorOnCeilingMs - 10);
    CHECK(chip.moving());
    board.poll(state, 100 + annunciation::kAnnunciatorOnCeilingMs);
    CHECK_FALSE(chip.moving());

    roles.annunciator.tone(annunciation::kNoteA7Hz, ports::Loudness::Loud);
    board.poll(state, 3000);
    board.poll(state, 3000 + annunciation::kAnnunciatorOnCeilingMs - 10);
    CHECK(platform.annunciator().sounding());
    board.poll(state, 3000 + annunciation::kAnnunciatorOnCeilingMs);
    CHECK_FALSE(platform.annunciator().sounding());
    CHECK(platform.annunciator().guard_cuts() == 2);
}

TEST_CASE("board: the guard counts from turn-on: an off re-arms it, a pitch change does not") {
    platform::host::Platform platform;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();
    ports::Roles roles = board.roles();
    models::Drv2605& chip = platform.chips().haptic;
    bus::State state{};
    constexpr uint32_t kCeilingMs = annunciation::kAnnunciatorOnCeilingMs;

    roles.annunciator.vibrate();
    board.poll(state, 100);
    roles.annunciator.still();
    board.poll(state, 100 + kCeilingMs + 10);
    CHECK(platform.annunciator().guard_cuts() == 0);

    roles.annunciator.vibrate();
    board.poll(state, 2500);
    roles.annunciator.still();
    roles.annunciator.vibrate();
    board.poll(state, 4000);
    board.poll(state, 2500 + kCeilingMs + 10);
    CHECK(chip.moving());
    CHECK(platform.annunciator().guard_cuts() == 0);
    roles.annunciator.still();

    roles.annunciator.tone(annunciation::kNoteA7Hz, ports::Loudness::Loud);
    board.poll(state, 8000);
    roles.annunciator.tone(annunciation::kNoteCSharp8Hz, ports::Loudness::Loud);
    board.poll(state, 8000 + kCeilingMs - 10);
    CHECK(platform.annunciator().sounding());
    board.poll(state, 8000 + kCeilingMs);
    CHECK_FALSE(platform.annunciator().sounding());
    CHECK(platform.annunciator().guard_cuts() == 1);
}

TEST_CASE("board: a Plus with no haptic driver does not claim a vibration motor") {
    platform::host::Platform platform;
    platform.chips().haptic.answers = false;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();

    CHECK_FALSE(ports::has(board.capabilities(), ports::Capability::Haptic));
    CHECK(board.inventory().haptic == ports::HapticKind::None);

    ports::Roles roles = board.roles();
    roles.annunciator.vibrate();
    CHECK_FALSE(platform.chips().haptic.moving());
}

TEST_CASE("board: the panel it identified is on the inventory by name") {
    platform::host::Platform platform;
    platform.chips().epd.panel_id = parts::panels::kGdeh0154D67Syx2118;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();

    CHECK(board.display().panel() == parts::Panel::Gdeh0154D67Syx2118);
    CHECK(std::string(board.inventory().panel_name) == "D67/2118");
}

TEST_CASE("board: a panel nobody has fingerprinted is named, not guessed at") {
    platform::host::Platform platform;
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();

    CHECK(board.display().panel() == parts::Panel::Unknown);
    CHECK(std::string(board.inventory().panel_name) == "NO ID");
    CHECK(ports::has(board.capabilities(), ports::Capability::Display));
}

TEST_CASE("board: a buzzer pin held down by its drive stage is a fitted buzzer") {
    platform::host::Platform platform;
    platform.set_buzzer_pin_held_low(true);
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();

    CHECK(ports::has(board.capabilities(), ports::Capability::Buzzer));
}

TEST_CASE("board: a buzzer pin that follows the pull-up is an empty pad, and the haptic stays") {
    platform::host::Platform platform;
    platform.set_buzzer_pin_held_low(false);
    bus::GoBus bus;
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();

    CHECK_FALSE(ports::has(board.capabilities(), ports::Capability::Buzzer));
    CHECK(ports::has(board.capabilities(), ports::Capability::Haptic));

    ports::Roles roles = board.roles();
    roles.annunciator.vibrate();
    CHECK(platform.chips().haptic.moving());
}

TEST_CASE("board: a barometer at LilyGO's address is the one reported") {
    platform::host::Platform platform;
    bus::GoBus bus;
    platform.i2c_bus().answer(0x76, false);
    platform.i2c_bus().answer(0x77, true);
    Board board{platform, bus, ports::SolutionRate::Half};
    board.probe();
    REQUIRE(board.take_bus_inventory());

    CHECK(int(board.inventory().barometer_address) == 0x77);
}

TEST_CASE("board: the status lamp is a devicetree fact, and a board without one says so") {
    platform::host::Platform fitted;
    bus::GoBus bus;
    Board with_a_lamp{fitted, bus, ports::SolutionRate::Half};
    with_a_lamp.probe();
    CHECK(ports::has(with_a_lamp.capabilities(), ports::Capability::Indicator));

    constexpr ports::Capabilities kNoLamp = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Indicator));
    platform::host::Platform bare{kNoLamp};
    bus::GoBus bare_bus;
    Board without{bare, bare_bus, ports::SolutionRate::Half};
    without.probe();
    CHECK_FALSE(ports::has(without.capabilities(), ports::Capability::Indicator));
    CHECK(ports::has(without.capabilities(), ports::Capability::Rf | ports::Capability::Gnss));
}

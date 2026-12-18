#include <algorithm>
#include <cstdint>
#include <vector>

#include "core/diagnostics/payload.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/pages/screen_test.h"
#include "products/skyblip_go/services/screen_test.h"
#include "test/support/glass_text.h"
#include "test/support/panel_records.h"
#include "test/support/screen_rig.h"

using namespace skyblip;
using diagnostics::queued_as;

namespace {

constexpr parts::PanelId kFadingLot{
    {0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00},
    {0xCA, 0xFE, 0x00, 0x16, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00},
    true};

constexpr uint32_t kTickMs = 10;
constexpr uint32_t kRunCeilingMs = 400000;

void arm_screen_test(ScreenRig& rig) {
    rig.chip.panel_id = kFadingLot;
    rig.run_seconds(2);
    rig.recorder.arm(diagnostics::Profile::Screen);
}

void run_until(ScreenRig& rig, bool (*done)(const ScreenRig&)) {
    const uint32_t until_ms = rig.now_ms + kRunCeilingMs;
    while (!done(rig) && rig.now_ms < until_ms) rig.tick(rig.now_ms += kTickMs);
    REQUIRE(done(rig));
}

void run_to_the_hold(ScreenRig& rig) {
    run_until(rig, [](const ScreenRig& at) {
        return at.screen.screen_test().holding() || !at.recorder.armed();
    });
}

void run_to_drive(ScreenRig& rig, comms::ScreenTestStep drive) {
    while (rig.screen.screen_test().step() != drive) {
        run_to_the_hold(rig);
        REQUIRE(rig.recorder.armed());
        rig.press();
    }
}

void run_to_the_end(ScreenRig& rig) {
    for (run_to_the_hold(rig); rig.recorder.armed(); run_to_the_hold(rig)) rig.press();
}

std::vector<uint8_t> drive_sequences() {
    std::vector<uint8_t> expected;
    const auto partials = [&expected](std::initializer_list<uint8_t> each,
                                      int count = go::ScreenTest::kPartialsPerVariant) {
        for (int i = 0; i < count; i++) expected.insert(expected.end(), each);
    };
    expected.push_back(0xF7);
    partials({0xFF});
    expected.push_back(0xF7);
    partials({0xFC});
    expected.push_back(0x03);
    expected.insert(expected.end(), {0xF7, 0xC0});
    partials({0x3C});
    expected.push_back(0x03);
    expected.push_back(0xF7);
    partials({0xCF});
    expected.push_back(0xF7);
    partials({0xCF});
    expected.push_back(0xF7);
    for (int group = 0;
         group < go::ScreenTest::kPartialsPerVariant / go::ScreenTest::kRestedPeriodPartials;
         group++) {
        partials({0xFC}, go::ScreenTest::kRestedPeriodPartials);
        expected.push_back(0x03);
    }
    return expected;
}

std::vector<uint8_t> load_sequences() {
    std::vector<uint8_t> expected;
    for (int i = 0; i < go::ScreenTest::kWrittenTemperatures; i++)
        expected.insert(expected.end(), {0x99, 0xCF, 0x91, 0xC7});
    expected.insert(expected.end(), {0xB9, 0xCF, 0xB1, 0xC7, 0xB9});
    return expected;
}

std::vector<diagnostics::PanelLoad> loads_of(ScreenRig& rig) {
    run_to_the_hold(rig);
    return queued_as<diagnostics::PanelLoad>(rig.recorder);
}

diagnostics::ScreenTest outcome_of(ScreenRig& rig) {
    const std::vector<diagnostics::ScreenTest> ends =
        queued_as<diagnostics::ScreenTest>(rig.recorder);
    REQUIRE(ends.size() == 1);
    return ends.front();
}

}

TEST_CASE(
    "screen test: it reads the panel's registers, then loads both modes at every "
    "temperature from -10 to 50 C and at the sensor's own") {
    ScreenRig rig;
    rig.chip.sensed_celsius = 23;
    arm_screen_test(rig);
    run_to_the_end(rig);

    const auto registers = queued_as<diagnostics::PanelRegister>(rig.recorder);
    REQUIRE(registers.size() == 4);
    CHECK(registers[0].which == 0x2D);
    CHECK(registers[0].length == 11);
    CHECK(registers[0].bytes[2] == 0x04);
    CHECK(registers[1].which == 0x2E);
    CHECK(registers[1].bytes[0] == 0xCA);
    CHECK(registers[2].which == 0x2F);
    CHECK(registers[3].which == 0x1B);
    CHECK(std::all_of(registers.begin(), registers.end(),
                      [](const diagnostics::PanelRegister& read) { return read.answered; }));

    const auto loads = queued_as<diagnostics::PanelLoad>(rig.recorder);
    REQUIRE(loads.size() == 12);
    REQUIRE(loads.size() == 2 * go::ScreenTest::kTemperatures);
    for (int i = 0; i < go::ScreenTest::kWrittenTemperatures; i++) {
        CAPTURE(i);
        CHECK(loads[2 * i].temperature_dc == (-10 + 15 * i) * 10);
        CHECK(loads[2 * i].lut_mode == 2);
        CHECK(loads[2 * i].vcom == rig.chip.otp_vcom_mode2);
        CHECK(loads[2 * i + 1].lut_mode == 1);
        CHECK(loads[2 * i + 1].vcom == rig.chip.otp_vcom_mode1);
        CHECK_FALSE(loads[2 * i].sensed);
    }
    CHECK(loads.back().sensed);
    CHECK(loads.back().temperature_dc == 230);
    CHECK(std::all_of(loads.begin(), loads.end(), [](const diagnostics::PanelLoad& load) {
        return load.refreshed && !load.timed_out;
    }));

    CHECK(queued_as<diagnostics::PanelCrc>(rig.recorder).empty());
}

TEST_CASE(
    "screen test: each load times one refresh of the table it loaded, the same at every "
    "temperature on a panel whose table does not follow it, and longer when colder on one whose "
    "table does") {
    ScreenRig constant;
    arm_screen_test(constant);
    const std::vector<diagnostics::PanelLoad> same = loads_of(constant);
    REQUIRE(same.size() == 2 * go::ScreenTest::kTemperatures);
    for (const diagnostics::PanelLoad& load : same) {
        CAPTURE(load.temperature_dc);
        CHECK(load.refresh_ms == (load.lut_mode == 1 ? models::Ssd1681::kFullBusyMs
                                                     : models::Ssd1681::kPartialBusyMs));
    }

    ScreenRig follows;
    follows.chip.cold_table_ms_per_celsius = 20;
    follows.chip.sensed_celsius = 23;
    arm_screen_test(follows);
    const std::vector<diagnostics::PanelLoad> colder = loads_of(follows);
    REQUIRE(colder.size() == 2 * go::ScreenTest::kTemperatures);
    for (int i = 0; i < go::ScreenTest::kTemperatures; i++) {
        CAPTURE(i);
        const uint32_t extra_ms =
            20 * static_cast<uint32_t>(50 - colder[2 * i].temperature_dc / 10);
        CHECK(colder[2 * i].refresh_ms == models::Ssd1681::kPartialBusyMs + extra_ms);
        CHECK(colder[2 * i + 1].refresh_ms == models::Ssd1681::kFullBusyMs + extra_ms);
    }
    CHECK(colder[1].refresh_ms > colder[3].refresh_ms);
    CHECK(colder.back().refresh_ms == models::Ssd1681::kFullBusyMs + 20 * (50 - 23));
}

TEST_CASE(
    "screen test: a table that runs past the busy ceiling reads as timed out, though its load "
    "held the loop before the refresh started") {
    ScreenRig rig;
    rig.chip.cold_table_ms_per_celsius = 200;
    arm_screen_test(rig);
    constexpr uint32_t kLoadHeldMs = 200;
    for (int i = 0; i < 3000; i++) {
        rig.now_ms += kTickMs;
        rig.clock.set_milliseconds(rig.now_ms + kLoadHeldMs);
        rig.screen.tick(rig.now_ms);
    }

    const auto loads = queued_as<diagnostics::PanelLoad>(rig.recorder);
    REQUIRE(loads.size() >= 2);
    for (int i = 0; i < 2; i++) {
        CAPTURE(i);
        CHECK(loads[i].timed_out);
        CHECK(loads[i].refresh_ms >= parts::Ssd1681::kBusyTimeoutMs);
    }
}

TEST_CASE(
    "screen test: a test halted while a load's refresh runs still records that load, untimed") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_until(rig, [](const ScreenRig& at) { return at.chip.sequences.back() == 0xC7; });
    rig.state.flight.confirmed_state = flight::FlightState::Airborne;
    rig.run_seconds(4);

    const auto loads = queued_as<diagnostics::PanelLoad>(rig.recorder);
    REQUIRE(loads.size() == 2);
    CHECK(loads[0].refreshed);
    CHECK(loads[1].lut_mode == 1);
    CHECK(loads[1].answered);
    CHECK_FALSE(loads[1].refreshed);
    CHECK(outcome_of(rig).outcome == diagnostics::ScreenTestOutcome::Airborne);
}

TEST_CASE(
    "screen test: each drive starts on a full refresh, then runs its 20 partials a second "
    "apart, and no page presents until the page comes back on a full refresh") {
    ScreenRig rig;
    arm_screen_test(rig);
    const size_t before = rig.chip.sequences.size();
    run_to_the_end(rig);

    std::vector<uint8_t> expected = load_sequences();
    const std::vector<uint8_t> drives = drive_sequences();
    expected.insert(expected.end(), drives.begin(), drives.end());
    expected.push_back(0xF7);
    const std::vector<uint8_t> ran(rig.chip.sequences.begin() + static_cast<std::ptrdiff_t>(before),
                                   rig.chip.sequences.end());
    CHECK(ran == expected);

    const auto variants = queued_as<diagnostics::PanelVariant>(rig.recorder);
    REQUIRE(variants.size() == go::ScreenTest::kVariants);
    const comms::ScreenTestStep order[] = {
        comms::ScreenTestStep::Stock,      comms::ScreenTestStep::Held,
        comms::ScreenTestStep::Split,      comms::ScreenTestStep::Lilygo,
        comms::ScreenTestStep::LilygoFast, comms::ScreenTestStep::Rested};
    for (int i = 0; i < go::ScreenTest::kVariants; i++) {
        CAPTURE(i);
        CHECK(variants[i].variant == order[i]);
        CHECK(variants[i].completed);
        CHECK(variants[i].partials == go::ScreenTest::kPartialsPerVariant);
        CHECK(variants[i].full_busy_ms >= models::Ssd1681::kFullBusyMs);
        CHECK(variants[i].quickest_partial_ms > 0);
        CHECK(variants[i].span_ms >=
              go::ScreenTest::kPartialsPerVariant * go::ScreenTest::kPartialPeriodMs);
    }
    CHECK(variants[0].slowest_partial_ms >= models::Ssd1681::kPartialBusyMs);
}

TEST_CASE("screen test: the whole run sends no opcode that programs the OTP, nor 0x37" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_the_end(rig);
    rig.run_seconds(3);

    CHECK(rig.chip.lut_loads > 0);
    CHECK(rig.chip.otp_commands == 0);
    for (const uint8_t opcode : {0x08, 0x2A, 0x30, 0x36, 0x37, 0x38, 0x39}) {
        CAPTURE(opcode);
        CHECK_FALSE(rig.chip.saw_command(opcode));
    }
}

TEST_CASE(
    "screen test: it ends on the press after the last drive, then the page comes back after a "
    "reset and a full refresh") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_drive(rig, comms::ScreenTestStep::Rested);
    rig.run_seconds(6);
    const int resets = rig.chip.reset_pulses;
    run_to_the_end(rig);

    const diagnostics::ScreenTest outcome = outcome_of(rig);
    CHECK(outcome.outcome == diagnostics::ScreenTestOutcome::Finished);
    CHECK(outcome.variants == go::ScreenTest::kVariants);
    CHECK(outcome.step == comms::ScreenTestStep::Rested);
    CHECK_FALSE(rig.screen.screen_test().running());
    CHECK(rig.chip.reset_pulses == resets + 1);
    CHECK(rig.chip.sequences.back() == 0xF7);
    CHECK_FALSE(reads_in(rig.chip.framebuffer(), go::kScreenTestTitle, 0, 0, go::kGlassWidth,
                         go::kGlassHeight, go::kFrameScale));
}

TEST_CASE("screen test: the glass names the drive on it and counts its partials") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_drive(rig, comms::ScreenTestStep::Held);
    rig.run_seconds(6);

    const parts::Ssd1681Glass& glass = rig.chip.framebuffer();
    CHECK(reads_in(glass, "2/6 HELD", 0, 140, go::kGlassWidth, go::kGlassHeight, go::kFrameScale));
    CHECK(reads_in(glass, go::kScreenTestTitle, 0, 0, go::kGlassWidth, 30, go::kFrameScale));
    CHECK_FALSE(reads_in(glass, go::kScreenTestPress, 0, 0, go::kGlassWidth, go::kGlassHeight,
                         go::kFrameScale));
    CHECK(glass.get_pixel(go::kScreenTestBlockX + go::kScreenTestBlockSide / 2,
                          go::kScreenTestBlockY + go::kScreenTestBlockSide / 2));
    CHECK(rig.state.screen_test == comms::ScreenTestStep::Held);

    run_to_drive(rig, comms::ScreenTestStep::LilygoFast);
    rig.run_seconds(6);
    CHECK(reads_in(rig.chip.framebuffer(), "5/6 LILYGO F", go::kScreenTestBlockX, 140,
                   go::kGlassWidth, go::kGlassHeight, go::kFrameScale));
    CHECK(rig.chip.lut[60] == 0x07);

    run_to_drive(rig, comms::ScreenTestStep::Rested);
    rig.run_seconds(6);
    CHECK(reads_in(rig.chip.framebuffer(), "6/6 RESTED", go::kScreenTestBlockX, 140,
                   go::kGlassWidth, go::kGlassHeight, go::kFrameScale));
}

TEST_CASE("screen test: an alarm standing when it would start refuses it, and nothing is driven") {
    ScreenRig rig;
    rig.alarm(traffic::Level::Advisory);
    arm_screen_test(rig);
    const int loads = rig.chip.lut_loads;
    run_to_the_end(rig);

    const diagnostics::ScreenTest outcome = outcome_of(rig);
    CHECK(outcome.outcome == diagnostics::ScreenTestOutcome::Alarm);
    CHECK(outcome.variants == 0);
    CHECK(queued_as<diagnostics::PanelLoad>(rig.recorder).empty());
    CHECK(rig.chip.lut_loads == loads);
}

TEST_CASE("screen test: an alarm rising during a drive stops the test and gives the glass back") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_drive(rig, comms::ScreenTestStep::Split);
    rig.run_seconds(7);
    rig.alarm(traffic::Level::Advisory);
    run_to_the_end(rig);

    const diagnostics::ScreenTest outcome = outcome_of(rig);
    CHECK(outcome.outcome == diagnostics::ScreenTestOutcome::Alarm);
    CHECK(outcome.step == comms::ScreenTestStep::Split);
    CHECK(outcome.variants == 2);
    const auto variants = queued_as<diagnostics::PanelVariant>(rig.recorder);
    REQUIRE(variants.size() == 3);
    CHECK_FALSE(variants.back().completed);
    CHECK(variants.back().partials > 0);

    rig.run_seconds(3);
    CHECK_FALSE(rig.chip.rails_on);
    CHECK_FALSE(reads_in(rig.chip.framebuffer(), go::kScreenTestTitle, 0, 0, go::kGlassWidth, 30,
                         go::kFrameScale));
}

TEST_CASE("screen test: a hot die holds the glass, so the test stops instead of refreshing") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_until(rig, [](const ScreenRig& at) {
        return at.screen.screen_test().step() == comms::ScreenTestStep::Stock;
    });
    rig.die_temperature(go::ScreenService::kRefreshCeilingDeciCelsius + 10);
    const int presents = rig.chip.present_count;
    run_to_the_end(rig);

    CHECK(outcome_of(rig).outcome == diagnostics::ScreenTestOutcome::RefreshHeld);
    CHECK(rig.chip.present_count <= presents + 1);
}

TEST_CASE(
    "screen test: each drive holds its last frame, PRESS beside the 20, until a press, so the "
    "pilot can judge it, then the next drive starts") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_the_hold(rig);
    const int presents = rig.chip.present_count;
    rig.run_seconds(120);

    CHECK(rig.screen.screen_test().holding());
    CHECK(rig.chip.present_count == presents);
    CHECK(rig.state.screen_test == comms::ScreenTestStep::Stock);
    CHECK(reads_in(rig.chip.framebuffer(), "20", go::kScreenTestBlockX + go::kScreenTestBlockSide,
                   go::kScreenTestBlockY, go::kGlassWidth,
                   go::kScreenTestBlockY + go::kScreenTestBlockSide, 4));
    CHECK(reads_in(rig.chip.framebuffer(), go::kScreenTestPress,
                   go::kScreenTestBlockX + go::kScreenTestBlockSide, go::kScreenTestBlockY,
                   go::kGlassWidth, go::kScreenTestBlockY + go::kScreenTestBlockSide,
                   go::kFrameScale));
    CHECK(queued_as<diagnostics::PanelVariant>(rig.recorder).size() == 1);

    rig.press();
    rig.run_seconds(2);
    CHECK_FALSE(rig.screen.screen_test().holding());
    CHECK(rig.state.screen_test == comms::ScreenTestStep::Held);
    CHECK(rig.screen.mode() == go::Mode::Page);
}

TEST_CASE("screen test: the last drive holds too, and the glass comes back only on the press") {
    ScreenRig rig;
    arm_screen_test(rig);
    for (int drive = 1; drive < go::ScreenTest::kVariants; drive++) {
        run_to_the_hold(rig);
        rig.press();
    }
    run_to_the_hold(rig);
    rig.run_seconds(120);

    CHECK(rig.recorder.armed());
    CHECK(rig.state.screen_test == comms::ScreenTestStep::Rested);
    CHECK(reads_in(rig.chip.framebuffer(), go::kScreenTestTitle, 0, 0, go::kGlassWidth, 30,
                   go::kFrameScale));

    rig.press();
    rig.run_seconds(3);
    CHECK_FALSE(rig.recorder.armed());
    CHECK(outcome_of(rig).outcome == diagnostics::ScreenTestOutcome::Finished);
    CHECK_FALSE(rig.screen.screen_test().running());
}

TEST_CASE("screen test: a hold nobody answers goes on by itself after ten minutes") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_the_hold(rig);
    rig.run_seconds(static_cast<int>(go::ScreenTest::kHoldCeilingMs / 1000) - 5);
    CHECK(rig.state.screen_test == comms::ScreenTestStep::Stock);

    rig.run_seconds(10);
    CHECK(rig.state.screen_test == comms::ScreenTestStep::Held);
}

TEST_CASE(
    "screen test: each drive paints the reference square on its full refresh only, and the glass "
    "scans all 200 gates while a drive holds and once the test ends") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_the_hold(rig);
    const auto stock = rig.chip.gate_drives;
    CHECK(rig.chip.scanned_gates == 200);
    CHECK(rig.chip.framebuffer().get_pixel(go::kScreenTestReferenceX + 2,
                                           go::kScreenTestReferenceY + 2));

    rig.press();
    run_to_the_hold(rig);

    const size_t square = go::kScreenTestReferenceY + 2;
    const size_t block = go::kScreenTestBlockY + 2;
    CHECK(rig.chip.gate_drives[square] == stock[square] + 1);
    CHECK(rig.chip.gate_drives[block] == stock[block] + 1 + go::ScreenTest::kPartialsPerVariant);
    CHECK(rig.chip.scanned_gates == 200);

    run_to_the_end(rig);
    CHECK(rig.chip.scanned_gates == 200);
}

TEST_CASE(
    "screen test: RESTED drops rails for five seconds after every 5th partial and re-inks the "
    "first partial after the full refresh and after each rest, while the other drives never "
    "re-ink") {
    ScreenRig rig;
    arm_screen_test(rig);
    const size_t before = rig.chip.inverted_displays.size();
    run_to_drive(rig, comms::ScreenTestStep::Rested);

    std::vector<uint32_t> partial_times;
    int last_presents = rig.chip.present_count;
    bool saw_rails_down_in_pause = false;
    uint32_t pause_due_ms = 0;
    const uint32_t until_ms = rig.now_ms + kRunCeilingMs;
    while (!rig.screen.screen_test().holding() && rig.now_ms < until_ms) {
        rig.tick(rig.now_ms += kTickMs);
        if (rig.chip.present_count != last_presents) {
            last_presents = rig.chip.present_count;
            if (!rig.chip.last_full) partial_times.push_back(rig.now_ms);
        }
        if (partial_times.size() == 5 && !rig.chip.rails_on) {
            saw_rails_down_in_pause = true;
            pause_due_ms = std::max(pause_due_ms, rig.screen.due_in_ms(rig.now_ms));
        }
    }
    REQUIRE(rig.screen.screen_test().holding());
    REQUIRE(partial_times.size() == go::ScreenTest::kPartialsPerVariant);
    CHECK(saw_rails_down_in_pause);
    CHECK(pause_due_ms >= go::ScreenTest::kRestedPauseMs - 100);
    for (int i = 1; i < go::ScreenTest::kPartialsPerVariant; i++) {
        CAPTURE(i);
        const uint32_t gap_ms =
            partial_times[static_cast<size_t>(i)] - partial_times[static_cast<size_t>(i - 1)];
        if (i % go::ScreenTest::kRestedPeriodPartials == 0)
            CHECK(gap_ms >= go::ScreenTest::kRestedPauseMs);
        else
            CHECK(gap_ms == go::ScreenTest::kPartialPeriodMs);
    }

    rig.press();
    run_to_the_end(rig);

    const auto loads_from =
        rig.chip.inverted_displays.begin() + static_cast<std::ptrdiff_t>(before);
    const auto drives_from = loads_from + 2 * go::ScreenTest::kTemperatures;
    CHECK(std::count(loads_from, drives_from, true) == 0);
    const std::vector<bool> displays(drives_from, rig.chip.inverted_displays.end() - 1);
    const size_t per_drive = 1 + go::ScreenTest::kPartialsPerVariant;
    REQUIRE(displays.size() == go::ScreenTest::kVariants * per_drive);
    const size_t rested = 5 * per_drive;
    CHECK(std::count(displays.begin(), displays.begin() + rested, true) == 0);
    CHECK_FALSE(displays[rested]);
    for (int partial = 1; partial <= go::ScreenTest::kPartialsPerVariant; partial++) {
        CAPTURE(partial);
        CHECK(displays[rested + static_cast<size_t>(partial)] ==
              ((partial - 1) % go::ScreenTest::kRestedPeriodPartials == 0));
    }

    const auto variants = queued_as<diagnostics::PanelVariant>(rig.recorder);
    REQUIRE(variants.size() == go::ScreenTest::kVariants);
    for (int i = 0; i < 5; i++) CHECK(variants[i].reink_every == 0);
    CHECK(variants[5].reink_every == go::ScreenTest::kRestedPeriodPartials);
}

TEST_CASE("screen test: halting during a RESTED pause still records the incomplete drive") {
    ScreenRig rig;
    arm_screen_test(rig);
    run_to_drive(rig, comms::ScreenTestStep::Rested);
    run_until(rig, [](const ScreenRig& at) {
        return at.chip.sequences.size() >= 6 &&
               at.chip.sequences[at.chip.sequences.size() - 2] == 0xFC &&
               at.chip.sequences.back() == 0x03;
    });
    rig.alarm(traffic::Level::Advisory);
    run_to_the_end(rig);

    const diagnostics::ScreenTest outcome = outcome_of(rig);
    CHECK(outcome.outcome == diagnostics::ScreenTestOutcome::Alarm);
    CHECK(outcome.step == comms::ScreenTestStep::Rested);
    CHECK(outcome.variants == 5);
    const auto variants = queued_as<diagnostics::PanelVariant>(rig.recorder);
    REQUIRE(variants.size() == 6);
    CHECK(variants.back().variant == comms::ScreenTestStep::Rested);
    CHECK_FALSE(variants.back().completed);
    CHECK(variants.back().partials == go::ScreenTest::kRestedPeriodPartials);
    CHECK_FALSE(rig.chip.rails_on);
}

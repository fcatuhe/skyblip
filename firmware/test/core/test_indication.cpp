#include <string>

#include "core/indication/lamp.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::indication;
using skyblip::traffic::Level;

namespace {

constexpr uint32_t kStepMs = 10;

Situation everything_at_once() {
    Situation situation{};
    situation.running = true;
    situation.alarm_level = Level::Advisory;
    situation.power_level = power::PowerLevel::Flat;
    situation.fix_valid = false;
    return situation;
}

struct LampRig {
    Policy policy{};
    timing::ClockState clock{};
    indication::Colour shown{indication::Colour::None};
    uint32_t shows{0};
    uint32_t lit_ms{0};
    uint32_t total_ms{0};
    uint32_t flashes{0};

    void step(const Situation& situation, uint32_t now_ms) {
        const Command command = policy.update(situation, now_ms, clock);
        if (shown != indication::Colour::None) lit_ms += kStepMs;
        total_ms += kStepMs;
        if (!command.changed) return;
        shows++;
        if (command.lamp != indication::Colour::None && shown == indication::Colour::None)
            flashes++;
        shown = command.lamp;
    }

    void run(const Situation& situation, uint32_t from, uint32_t to) {
        for (uint32_t now_ms = from; now_ms <= to; now_ms += kStepMs) step(situation, now_ms);
    }

    uint32_t duty_permille() const { return total_ms == 0 ? 0 : 1000u * lit_ms / total_ms; }
};

constexpr uint64_t kMinuteMs = 1699999980000ull;

timing::ClockState locked_at(uint64_t utc_ms) {
    timing::ClockState clock{};
    clock.utc_valid = true;
    clock.pps_locked = true;
    clock.utc_s = static_cast<uint32_t>(utc_ms / 1000);
    clock.since_edge_ms = static_cast<uint32_t>(utc_ms % 1000);
    return clock;
}

const char* meaning_of(Condition condition) {
    switch (condition) {
        case Condition::Off: return "dark: off, or on its way down";
        case Condition::Alarm: return "red, fast flicker: a traffic advisory stands";
        case Condition::Prompt: return "green, fast blink: a phone asks, one press allows";
        case Condition::Pairing:
            return "blue, fast blink: a skyBlip Go asks to pair, one press pairs";
        case Condition::OffSoon:
            return "red, three winks every 3 s: USB power went in cable mode, off within 5 min";
        case Condition::Critical:
            return "red, blinking every 600 ms: cell critical, land and charge";
        case Condition::Low:
            return "red, one wink every 3 s: cell low, past the knee and into the last of its "
                   "charge";
        case Condition::NoFixCapturing:
            return "blue, two winks every 3 s: a diagnostics capture is armed, no GNSS fix yet";
        case Condition::AliveCapturing:
            return "green, two winks every 3 s: a diagnostics capture is armed, fix valid";
        case Condition::NoFixLinked:
            return "blue, one wink every 1.5 s: a phone is connected, no GNSS fix yet";
        case Condition::AliveLinked:
            return "green, one wink every 1.5 s: a phone is connected, fix valid";
        case Condition::NoFix: return "blue, one wink every 3 s: running, no GNSS fix yet";
        case Condition::Alive: return "green, one wink every 3 s: running, fix valid";
        case Condition::Count: break;
    }
    return "";
}

}

TEST_CASE("indication: the whole state-to-indicator table, in priority order") {
    for (int i = 0; i < kRowCount; i++) {
        const Row& row = kTable[i];
        MESSAGE(i, ": ", std::string(to_string(row.condition)), " -> ",
                std::string(to_string(row.indication.lamp)),
                " flashes=", static_cast<int>(row.indication.flashes), " on=", row.indication.on_ms,
                "ms between=", row.indication.between_ms, "ms off=", row.indication.off_ms,
                "ms duty=", indication::duty_permille(row.indication),
                "/1000 : ", std::string(meaning_of(row.condition)));
        CHECK(meaning_of(row.condition)[0] != 0);
        CHECK(indication_for(row.condition).lamp == row.indication.lamp);
    }
    CHECK(kRowCount == static_cast<int>(Condition::Count));
}

TEST_CASE("indication: no row spends more of the pack than the budget it declares") {
    for (int i = 0; i < kRowCount; i++) {
        const Row& row = kTable[i];
        const uint16_t duty = indication::duty_permille(row.indication);
        CHECK(duty <= duty_ceiling_permille(row.budget));
        if (row.budget != Budget::Dark) CHECK(row.indication.off_ms > 0);
        if (row.indication.lamp != indication::Colour::None)
            CHECK(row.indication.on_ms >= kShortestFlashEyeCanCatchMs);
    }
}

TEST_CASE("indication: traffic outranks everything the device has to say about itself" *
          doctest::test_suite("main")) {
    Situation situation = everything_at_once();
    CHECK(condition_for(situation) == Condition::Alarm);
    CHECK(indication_for(Condition::Alarm).lamp == indication::Colour::Red);

    situation.alarm_level = Level::None;
    CHECK(condition_for(situation) != Condition::Alarm);
    situation.alarm_level = kAlarmTakesLamp;
    CHECK(condition_for(situation) == Condition::Alarm);
}

TEST_CASE("indication: the priority order is the table, top row first") {
    Situation situation = everything_at_once();

    situation.running = false;
    CHECK(condition_for(situation) == Condition::Off);
    situation.running = true;

    CHECK(condition_for(situation) == Condition::Alarm);
    situation.alarm_level = Level::None;

    CHECK(condition_for(situation) == Condition::Critical);
    situation.power_level = power::PowerLevel::Low;

    CHECK(condition_for(situation) == Condition::Low);
    situation.power_level = power::PowerLevel::Normal;

    CHECK(condition_for(situation) == Condition::NoFix);
    situation.fix_valid = true;
    CHECK(condition_for(situation) == Condition::Alive);
}

TEST_CASE(
    "indication: a prompt yields only to traffic, and a link keeps the fix colour twice as fast" *
    doctest::test_suite("main")) {
    Situation situation = everything_at_once();
    situation.prompting = true;
    situation.linked = true;
    CHECK(condition_for(situation) == Condition::Alarm);
    situation.alarm_level = Level::None;
    CHECK(condition_for(situation) == Condition::Prompt);
    situation.prompting = false;
    CHECK(condition_for(situation) == Condition::Critical);
    situation.power_level = power::PowerLevel::Normal;
    CHECK(condition_for(situation) == Condition::NoFixLinked);
    situation.fix_valid = true;
    CHECK(condition_for(situation) == Condition::AliveLinked);

    const Indication& alive = indication_for(Condition::Alive);
    const Indication& linked = indication_for(Condition::AliveLinked);
    CHECK(linked.lamp == alive.lamp);
    CHECK(2 * (linked.on_ms + linked.off_ms) == alive.on_ms + alive.off_ms);
    CHECK(indication_for(Condition::NoFixLinked).lamp == indication_for(Condition::NoFix).lamp);
}

TEST_CASE("indication: a capture winks twice in the fix colour, below a prompt and above a link") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.prompting = true;
    situation.linked = true;
    situation.capturing = true;
    CHECK(condition_for(situation) == Condition::Prompt);
    situation.prompting = false;
    CHECK(condition_for(situation) == Condition::NoFixCapturing);
    situation.fix_valid = true;
    CHECK(condition_for(situation) == Condition::AliveCapturing);
    situation.power_level = power::PowerLevel::Low;
    CHECK(condition_for(situation) == Condition::Low);
    situation.power_level = power::PowerLevel::Normal;

    LampRig lamp;
    lamp.run(situation, 0, 30000);
    CHECK(lamp.policy.condition() == Condition::AliveCapturing);
    CHECK(indication_for(Condition::AliveCapturing).lamp == indication::Colour::Green);
    CHECK(indication_for(Condition::NoFixCapturing).lamp == indication::Colour::Blue);
    CHECK(lamp.flashes >= 19);
    CHECK(lamp.flashes <= 21);
    CHECK(lamp.duty_permille() <= kSteadyDutyCeilingPermille);
    CHECK(cycle_ms(indication_for(Condition::AliveCapturing)) ==
          cycle_ms(indication_for(Condition::Alive)));
}

TEST_CASE("indication: the cutoff monitor decides what low means, not a second threshold") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Critical;
    CHECK(condition_for(situation) == Condition::Critical);
    situation.power_level = power::PowerLevel::Flat;
    CHECK(condition_for(situation) == Condition::Critical);
    situation.power_level = power::PowerLevel::Low;
    CHECK(condition_for(situation) == Condition::Low);
    situation.power_level = power::PowerLevel::Unknown;
    CHECK(condition_for(situation) == Condition::NoFix);
}

TEST_CASE("indication: alive is a wink, not an LED left on" * doctest::test_suite("main")) {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;

    LampRig lamp;
    lamp.run(situation, 0, 30000);
    CHECK(lamp.policy.condition() == Condition::Alive);
    CHECK(lamp.duty_permille() <= kSteadyDutyCeilingPermille);
    CHECK(lamp.flashes >= 9);
    CHECK(lamp.flashes <= 11);
}

TEST_CASE("indication: no fix is the same wink in another colour") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = false;

    LampRig lamp;
    lamp.run(situation, 0, 30000);
    CHECK(lamp.policy.condition() == Condition::NoFix);
    CHECK(lamp.duty_permille() <= kSteadyDutyCeilingPermille);
    CHECK(indication_for(Condition::NoFix).lamp == indication::Colour::Blue);
    CHECK(indication_for(Condition::NoFix).on_ms == indication_for(Condition::Alive).on_ms);
    CHECK(indication_for(Condition::NoFix).off_ms == indication_for(Condition::Alive).off_ms);
}

TEST_CASE("indication: a critical cell keeps SoftRF's blink rate at a tenth of its duty") {
    const Indication& low = indication_for(Condition::Critical);
    CHECK(low.on_ms + low.off_ms == 600);
    CHECK(indication::duty_permille(low) <= 100);

    Situation situation{};
    situation.power_level = power::PowerLevel::Critical;
    LampRig lamp;
    lamp.run(situation, 0, 6000);
    CHECK(lamp.policy.condition() == Condition::Critical);
    CHECK(lamp.flashes >= 9);
    CHECK(lamp.duty_permille() <= kTransientDutyCeilingPermille);
}

TEST_CASE("indication: no row is held, so every lit row is paid for in winks") {
    for (int i = 0; i < kRowCount; i++)
        if (kTable[i].indication.lamp != indication::Colour::None)
            CHECK(kTable[i].indication.off_ms > 0);

    Situation situation{};
    situation.alarm_level = Level::Advisory;
    LampRig lamp;
    lamp.run(situation, 0, 5000);
    CHECK(lamp.policy.condition() == Condition::Alarm);
    CHECK(lamp.duty_permille() <= kTransientDutyCeilingPermille);
}

TEST_CASE("indication: the lamp goes dark the moment the device starts going down") {
    Situation situation{};
    situation.alarm_level = Level::Advisory;
    LampRig lamp;
    lamp.step(situation, 0);
    REQUIRE(lamp.shown == indication::Colour::Red);

    situation.running = false;
    lamp.step(situation, 1010);
    CHECK(lamp.shown == indication::Colour::None);
    CHECK(lamp.policy.condition() == Condition::Off);
    situation.power_level = power::PowerLevel::Critical;
    lamp.run(situation, 1010, 5000);
    CHECK(lamp.shown == indication::Colour::None);
}

TEST_CASE("indication: a change shows itself at once, not at the end of the cycle") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;
    LampRig lamp;
    lamp.run(situation, 0, 1000);
    REQUIRE(lamp.shown == indication::Colour::None);

    situation.alarm_level = Level::Advisory;
    lamp.step(situation, 1010);
    CHECK(lamp.shown == indication::Colour::Red);
}

TEST_CASE("indication: two units locked to UTC wink together, whenever each condition began") {
    constexpr uint64_t kUtcAtZeroMs = kMinuteMs + 1234;
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;

    LampRig early;
    LampRig late;
    int together = 0;
    for (uint32_t now_ms = 0; now_ms <= 30000; now_ms += kStepMs) {
        early.clock = late.clock = locked_at(kUtcAtZeroMs + now_ms);
        early.step(situation, now_ms);
        if (now_ms >= 1700) late.step(situation, now_ms);
        if (now_ms < 10000) continue;
        CHECK(early.shown == late.shown);
        if (early.shown != indication::Colour::None) together++;
    }
    CHECK(early.policy.on_utc_grid());
    CHECK(late.policy.on_utc_grid());
    CHECK(together == 7 * 3);
}

TEST_CASE("indication: every row's flash starts on second 00 of the UTC minute") {
    Situation alive{};
    alive.power_level = power::PowerLevel::Normal;
    alive.fix_valid = true;
    Situation linked = alive;
    linked.linked = true;
    Situation capturing = alive;
    capturing.capturing = true;
    Situation prompting = alive;
    prompting.prompting = true;
    Situation low{};
    low.power_level = power::PowerLevel::Low;
    Situation critical{};
    critical.power_level = power::PowerLevel::Critical;
    Situation alarm{};
    alarm.alarm_level = Level::Advisory;

    for (const Situation& situation : {alive, linked, capturing, prompting, low, critical, alarm}) {
        LampRig lamp;
        for (uint32_t now_ms = 0; now_ms < 10000; now_ms += kStepMs) {
            lamp.clock = locked_at(kMinuteMs - 10000 + now_ms);
            lamp.step(situation, now_ms);
        }
        CAPTURE(to_string(lamp.policy.condition()));
        CHECK(lamp.shown == indication::Colour::None);
        lamp.clock = locked_at(kMinuteMs);
        lamp.step(situation, 10000);
        CHECK(lamp.shown != indication::Colour::None);
    }
}

TEST_CASE("indication: the grid takes over after the change's own flash, and cuts no flash short") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;
    constexpr uint64_t kGridHalfwayMs = kMinuteMs + 1500;

    LampRig lamp;
    uint32_t lit_run_ms = 0;
    bool cut_short = false;
    for (uint32_t now_ms = 0; now_ms <= 10000; now_ms += kStepMs) {
        lamp.clock = locked_at(kGridHalfwayMs + now_ms);
        lamp.step(situation, now_ms);
        if (now_ms == 0) CHECK(lamp.shown == indication::Colour::Green);
        if (lamp.shown != indication::Colour::None) {
            lit_run_ms += kStepMs;
        } else {
            cut_short = cut_short || (lit_run_ms != 0 && lit_run_ms != 30);
            lit_run_ms = 0;
        }
    }
    CHECK_FALSE(cut_short);
    CHECK(lamp.policy.on_utc_grid());
    CHECK(lamp.flashes == 4);
}

TEST_CASE("indication: a lost PPS lock keeps the rhythm it was winking on") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;
    constexpr uint64_t kGridHalfwayMs = kMinuteMs + 1500;

    LampRig lamp;
    for (uint32_t now_ms = 0; now_ms <= 5000; now_ms += kStepMs) {
        lamp.clock = locked_at(kGridHalfwayMs + now_ms);
        lamp.step(situation, now_ms);
    }
    REQUIRE(lamp.policy.on_utc_grid());

    lamp.clock = timing::ClockState{};
    lamp.run(situation, 5010, 7490);
    CHECK(lamp.shown == indication::Colour::None);
    CHECK_FALSE(lamp.policy.on_utc_grid());
    lamp.step(situation, 7500);
    CHECK(lamp.shown == indication::Colour::Green);
}

TEST_CASE("indication: two units with NMEA UTC and no PPS wink blue together on the UTC grid") {
    constexpr uint32_t kMinuteS = static_cast<uint32_t>(kMinuteMs / 1000);
    Situation no_fix{};
    no_fix.power_level = power::PowerLevel::Normal;
    no_fix.fix_valid = false;

    LampRig early;
    LampRig late;
    int together = 0;
    for (uint32_t now_ms = 0; now_ms <= 30000; now_ms += kStepMs) {
        timing::ClockState clock{};
        clock.utc_valid = true;
        clock.solution_utc_s = kMinuteS + 1;
        clock.solution_opened_ms = 0;
        early.clock = clock;
        early.step(no_fix, now_ms);
        if (now_ms >= 1700) {
            clock.solution_opened_ms = 0;
            late.clock = clock;
            late.step(no_fix, now_ms);
        }
        if (now_ms < 10000) continue;
        CHECK(early.shown == late.shown);
        if (early.shown == indication::Colour::Blue) together++;
    }
    CHECK(early.policy.on_utc_grid());
    CHECK(late.policy.on_utc_grid());
    CHECK(together == 7 * 3);
}

TEST_CASE("indication: losing fix and PPS keeps a unit on the UTC grid from its held edge") {
    constexpr uint32_t kMinuteS = static_cast<uint32_t>(kMinuteMs / 1000);
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;

    LampRig lamp;
    for (uint32_t now_ms = 0; now_ms <= 4000; now_ms += kStepMs) {
        lamp.clock = locked_at(kMinuteMs + 1000 + now_ms);
        lamp.clock.utc_edge_us = uint64_t{now_ms / 1000 * 1000} * 1000;
        lamp.step(situation, now_ms);
    }
    REQUIRE(lamp.policy.on_utc_grid());

    situation.fix_valid = false;
    lamp.clock.pps_locked = false;
    lamp.clock.utc_s = kMinuteS + 5;
    lamp.clock.utc_edge_us = 4'000'000;
    lamp.run(situation, 4010, 7990);
    CHECK(lamp.policy.on_utc_grid());
    CHECK(lamp.shown == indication::Colour::None);
    lamp.step(situation, 8000);
    CHECK(lamp.shown == indication::Colour::Blue);
}

TEST_CASE("indication: the lamp is told only when the answer changes") {
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;
    LampRig lamp;
    lamp.run(situation, 0, 30000);
    CHECK(lamp.shows <= 2 * (lamp.flashes + 1));
}

TEST_CASE("indication: the millisecond counter wrapping costs one flash, not a stuck lamp") {
    constexpr uint32_t kJustBeforeWrap = 0xFFFFF000u;
    constexpr uint32_t kMsAcrossTheWrap = 0x3000u;
    Situation situation{};
    situation.power_level = power::PowerLevel::Normal;
    situation.fix_valid = true;

    LampRig lamp;
    uint32_t now_ms = kJustBeforeWrap;
    for (uint32_t elapsed = 0; elapsed < kMsAcrossTheWrap; elapsed += kStepMs, now_ms += kStepMs)
        lamp.step(situation, now_ms);
    const uint32_t flashes_across_the_wrap = lamp.flashes;
    lamp.run(situation, now_ms, now_ms + 30000);
    CHECK(lamp.flashes > flashes_across_the_wrap);
    CHECK(lamp.duty_permille() <= kSteadyDutyCeilingPermille);
}

TEST_CASE("indication: every condition has a name and a lamp that can be named") {
    for (int i = 0; i < kRowCount; i++) {
        CHECK(std::string(to_string(kTable[i].condition)) != "?");
        CHECK(std::string(to_string(kTable[i].indication.lamp)) != "?");
    }
    CHECK(std::string(to_string(indication::Colour::None)) == "dark");
}

TEST_CASE("indication: the next edge is the next flash start or end, then the next cycle") {
    const Indication twice{Colour::Blue, 30, 2790, 2, 150};
    CHECK(until_edge_ms(twice, 0) == 30);
    CHECK(until_edge_ms(twice, 29) == 1);
    CHECK(until_edge_ms(twice, 30) == 150);
    CHECK(until_edge_ms(twice, 180) == 30);
    CHECK(until_edge_ms(twice, 210) == cycle_ms(twice) - 210);

    Policy policy{};
    Situation running{};
    running.power_level = power::PowerLevel::Normal;
    (void)policy.update(running, 1000, timing::ClockState{});
    const Indication& shown = indication_for(policy.condition());
    CHECK(policy.until_change_ms(1000) == shown.on_ms);
    CHECK(policy.until_change_ms(1000 + shown.on_ms) == cycle_ms(shown) - shown.on_ms);
}

TEST_CASE(
    "indication: a countdown to a switch-off winks red three times every 3 s, below a "
    "prompt and above the cell" *
    doctest::test_suite("main")) {
    Situation situation{};
    situation.power_level = power::PowerLevel::Critical;
    situation.fix_valid = true;
    situation.off_soon = true;
    situation.pairing = true;
    CHECK(condition_for(situation) == Condition::Pairing);
    situation.pairing = false;
    CHECK(condition_for(situation) == Condition::OffSoon);
    situation.alarm_level = Level::Advisory;
    CHECK(condition_for(situation) == Condition::Alarm);
    situation.alarm_level = Level::None;
    situation.running = false;
    CHECK(condition_for(situation) == Condition::Off);
    situation.running = true;

    LampRig lamp;
    lamp.run(situation, 0, 30000);
    CHECK(lamp.policy.condition() == Condition::OffSoon);
    CHECK(lamp.flashes >= 29);
    CHECK(lamp.flashes <= 31);
    CHECK(lamp.duty_permille() <= kTransientDutyCeilingPermille);
    CHECK(cycle_ms(indication_for(Condition::OffSoon)) == cycle_ms(indication_for(Condition::Low)));
}

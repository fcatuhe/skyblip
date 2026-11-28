#include "core/annunciation/annunciator.h"
#include "core/power/shutdown.h"
#include "doctest/doctest.h"
#include "simulator/simulator.h"
#include "test/support/product_rig.h"

using namespace skyblip;

namespace {

constexpr uint32_t kStepMs = simulator::Simulator::kStepMs;

struct Sky {
    simulator::Simulator simulator{};

    platform::host::Annunciator& buzzer() { return simulator.platform().annunciator(); }
    uint32_t tone_commands() { return buzzer().tone_commands(); }
    uint8_t sounding_level() { return simulator.buzzer_level(); }
    traffic::Level announcing_level() { return simulator.announcing_level(); }

    void run(uint32_t from, uint32_t to) {
        for (uint32_t now_ms = from; now_ms <= to; now_ms += kStepMs) simulator.step(now_ms);
    }

    uint32_t with_a_target_in_the_window() {
        REQUIRE(simulator.setup() == Status::Ok);
        run(0, 2000);
        simulator.world().add_threat();
        run(2000, 6000);
        REQUIRE(int(announcing_level()) == 1);
        return 6000;
    }

    uint32_t sounding_again(uint32_t from) {
        simulator.world().add_aircraft(1500, 500, 0, 30, 180);
        return step_until_sounding(from, from + 6000);
    }

    uint32_t step_until_sounding(uint32_t from, uint32_t to) {
        for (uint32_t now_ms = from; now_ms <= to; now_ms += kStepMs) {
            simulator.step(now_ms);
            if (sounding_level() > 0) return now_ms;
        }
        return 0;
    }
};

}

TEST_CASE("product: an advisory is two calls, and the target standing says nothing more" *
          doctest::test_suite("main")) {
    Sky sky;
    uint32_t now_ms = sky.with_a_target_in_the_window();

    const uint32_t before = sky.tone_commands();
    sky.run(now_ms + kStepMs, now_ms + 20000);
    now_ms += 20000;
    CHECK(sky.tone_commands() == before);
    CHECK(int(sky.sounding_level()) == 0);

    CHECK(int(sky.announcing_level()) == 1);
    CHECK(sky.simulator.product().state().traffic.count() == 1);
}

TEST_CASE("product: an empty sky releases the buzzer and does not re-announce anything") {
    Sky sky;
    uint32_t now_ms = sky.with_a_target_in_the_window();
    REQUIRE(sky.tone_commands() > 0);

    sky.simulator.world().clear_aircraft();
    sky.run(now_ms, now_ms + 10000);
    now_ms += 10000;
    CHECK(int(sky.announcing_level()) == 0);
    CHECK(int(sky.sounding_level()) == 0);

    const uint32_t before = sky.tone_commands();
    sky.run(now_ms + kStepMs, now_ms + 20000);
    CHECK(sky.tone_commands() == before);
    CHECK(int(sky.sounding_level()) == 0);
}

TEST_CASE("product: a long touch of the pad dismisses a standing alarm" *
          doctest::test_suite("main")) {
    Sky sky;
    uint32_t now_ms = sky.with_a_target_in_the_window();

    sky.simulator.world().hold_pad(true);
    sky.run(now_ms, now_ms + go::Controls::kLongTouchHoldMs + 500);
    now_ms += go::Controls::kLongTouchHoldMs + 500;
    sky.simulator.world().hold_pad(false);
    sky.run(now_ms, now_ms + 500);
    now_ms += 500;

    CHECK(int(sky.announcing_level()) == 0);
    CHECK(int(sky.sounding_level()) == 0);
    CHECK(int(sky.simulator.product().state().alarm_undismissed) == 0);
    CHECK(sky.simulator.product().alarm().indicator_condition() != indication::Condition::Alarm);
    CHECK(int(sky.simulator.product().state().alarm_level) == 1);

    const uint32_t before = sky.tone_commands();
    sky.run(now_ms, now_ms + 8000);
    CHECK(sky.tone_commands() == before);
}

TEST_CASE(
    "product: switching the alarm to visual silences the buzzer and stills the motor at once") {
    Sky sky;
    models::Drv2605& chip = sky.simulator.platform().chips().haptic;
    uint32_t now_ms = sky.with_a_target_in_the_window();

    now_ms = sky.sounding_again(now_ms);
    REQUIRE(now_ms > 0);
    REQUIRE(chip.moving());
    const uint32_t silences = sky.buzzer().silences();

    sky.simulator.product().settings().alarm = go::Alarm::Visual;
    sky.simulator.step(now_ms + kStepMs);
    CHECK(int(sky.sounding_level()) == 0);
    CHECK(sky.buzzer().silences() == silences + 1);
    CHECK_FALSE(chip.moving());
    CHECK(sky.buzzer().guard_cuts() == 0);

    const uint32_t before = sky.tone_commands();
    sky.run(now_ms + kStepMs, now_ms + 10000);
    CHECK(sky.tone_commands() == before);
    CHECK(int(sky.announcing_level()) == 0);

    sky.simulator.product().settings().alarm = go::Alarm::Loud;
    sky.run(now_ms + 10000, now_ms + 13000);
    CHECK(sky.tone_commands() > before);
}

TEST_CASE("product: soft or loud, the advisory is called at that loudness and felt" *
          doctest::test_suite("main")) {
    for (const go::Alarm volume : {go::Alarm::Soft, go::Alarm::Loud}) {
        Sky sky;
        REQUIRE(sky.simulator.setup() == Status::Ok);
        sky.simulator.product().settings().alarm = volume;
        sky.run(0, 2000);
        sky.simulator.world().add_threat();
        REQUIRE(sky.step_until_sounding(2000, 8000) > 0);

        CHECK(sky.buzzer().pitch_hz() == annunciation::kNoteA7Hz);
        CHECK(sky.buzzer().motor_starts() == 1);
        CHECK(sky.buzzer().vibrating());
        CHECK(sky.buzzer().loudness() ==
              (volume == go::Alarm::Soft ? ports::Loudness::Soft : ports::Loudness::Loud));
    }
}

TEST_CASE("product: visual shows the advisory and sounds neither the buzzer nor the motor" *
          doctest::test_suite("main")) {
    Sky sky;
    REQUIRE(sky.simulator.setup() == Status::Ok);
    sky.simulator.product().settings().alarm = go::Alarm::Visual;
    sky.run(0, 2000);
    sky.simulator.world().add_threat();
    sky.run(2000, 8000);

    CHECK(sky.simulator.product().state().alarm_undismissed == traffic::Level::Advisory);
    CHECK(sky.buzzer().motor_starts() == 0);
    CHECK(sky.tone_commands() == 0);
    CHECK_FALSE(sky.simulator.product().alarm().sounding());
}

TEST_CASE("product: off raises no advisory and sounds nothing, and the target keeps its level" *
          doctest::test_suite("main")) {
    Sky sky;
    REQUIRE(sky.simulator.setup() == Status::Ok);
    sky.simulator.product().settings().alarm = go::Alarm::Off;
    sky.run(0, 2000);
    sky.simulator.world().add_threat();
    sky.run(2000, 8000);

    CHECK(sky.simulator.product().state().alarm_level == traffic::Level::Advisory);
    CHECK(sky.simulator.product().state().alarm_undismissed == traffic::Level::None);
    CHECK(sky.buzzer().motor_starts() == 0);
    CHECK(sky.tone_commands() == 0);
}

TEST_CASE("product: a device on its way down does not leave the buzzer sounding") {
    Sky sky;
    uint32_t now_ms = sky.with_a_target_in_the_window();

    now_ms = sky.sounding_again(now_ms);
    REQUIRE(now_ms > 0);

    REQUIRE(sky.simulator.platform().chips().haptic.moving());
    sky.simulator.product().shutdown().request(power::ShutdownReason::LongPress, now_ms);
    sky.simulator.step(now_ms + kStepMs);
    CHECK_FALSE(sky.simulator.platform().chips().haptic.moving());
    REQUIRE(sky.simulator.product().shutdown().going_down());
    CHECK(int(sky.sounding_level()) == 0);
    CHECK_FALSE(sky.simulator.product().alarm().sounding());

    const uint32_t before = sky.tone_commands();
    sky.run(now_ms + kStepMs, now_ms + 20000);
    CHECK(sky.tone_commands() == before);
    CHECK(int(sky.sounding_level()) == 0);
    CHECK(int(sky.announcing_level()) == 0);
    CHECK_FALSE(sky.simulator.platform().chips().haptic.moving());
    CHECK_FALSE(sky.simulator.backlight());
}

TEST_CASE("product: a standing advisory shakes the motor with its two calls, and once only") {
    Sky sky;
    uint32_t now_ms = sky.with_a_target_in_the_window();
    const uint32_t pulses = sky.buzzer().motor_starts();
    CHECK(pulses == 2);
    CHECK(sky.buzzer().guard_cuts() == 0);

    sky.run(now_ms, now_ms + 20000);
    CHECK(sky.buzzer().motor_starts() == pulses);
}

TEST_CASE("product: a unit on the ground says nothing of the circuit, and one thing at liftoff" *
          doctest::test_suite("main")) {
    Sky sky;
    sky.simulator.world().set_speed_kt(0);
    REQUIRE(sky.simulator.setup() == Status::Ok);
    sky.run(0, 5000);

    sky.simulator.world().add_aircraft(1500, 0, 150, 35, 270, -1, -1, protocol::System::AdslDirect,
                                       -1.34);
    sky.simulator.world().add_aircraft(0, 2000, 200, 35, 0, -1, -1, protocol::System::AdslDirect,
                                       -1.0);
    const uint32_t pulses = sky.buzzer().motor_starts();
    const uint32_t tones = sky.tone_commands();
    sky.run(5000, 45000);
    CHECK(sky.simulator.product().state().traffic.count() == 2);
    CHECK(sky.buzzer().motor_starts() == pulses);
    CHECK(sky.tone_commands() == tones);

    sky.simulator.world().set_speed_kt(90);
    sky.run(45000, 60000);
    CHECK(sky.buzzer().motor_starts() == pulses + 2);
    CHECK(int(sky.announcing_level()) == 1);
}

TEST_CASE("product: the first fix plays its tune, and traffic takes the buzzer off it") {
    Sky sky;
    REQUIRE(sky.simulator.setup() == Status::Ok);

    uint32_t started = 0;
    uint16_t first_note_hz = 0;
    uint16_t lowest_hz = 0xFFFF, highest_hz = 0;
    uint32_t sounding_ms = 0;
    for (uint32_t now_ms = 0; now_ms <= 5000; now_ms += kStepMs) {
        sky.simulator.step(now_ms);
        if (!sky.buzzer().sounding()) continue;
        const uint16_t pitch_hz = sky.buzzer().pitch_hz();
        if (started == 0) {
            started = now_ms;
            first_note_hz = pitch_hz;
        }
        if (pitch_hz < lowest_hz) lowest_hz = pitch_hz;
        if (pitch_hz > highest_hz) highest_hz = pitch_hz;
        sounding_ms += kStepMs;
    }
    uint32_t tone_ms = 0;
    for (const annunciation::Note& note : annunciation::kFirstFixJingle) tone_ms += note.tone_ms;

    CHECK(sky.tone_commands() == annunciation::kFirstFixTune.count);
    CHECK(started > 0);
    CHECK(first_note_hz == annunciation::kNoteE7Hz);
    CHECK(lowest_hz == annunciation::kNoteC7Hz);
    CHECK(highest_hz == annunciation::kNoteG7Hz);
    CHECK(sounding_ms >= tone_ms - annunciation::kFirstFixTune.count * kStepMs);
    CHECK(sounding_ms <= tone_ms + annunciation::kFirstFixTune.count * kStepMs);
    CHECK(sky.buzzer().motor_starts() == 0);
    CHECK(int(sky.sounding_level()) == 0);
    CHECK(sky.buzzer().silences() == annunciation::kFirstFixTune.count);

    sky.simulator.world().add_threat();
    sky.run(5000, 9000);
    CHECK(int(sky.announcing_level()) == 1);
}

TEST_CASE("product: an announcement reaches the haptic driver's registers") {
    Sky sky;
    models::Drv2605& chip = sky.simulator.platform().chips().haptic;

    REQUIRE(sky.simulator.setup() == Status::Ok);
    CHECK(chip.standby());
    CHECK_FALSE(chip.moving());

    sky.run(0, 2000);
    sky.simulator.world().add_threat();

    int starts = 0;
    bool was_moving = false;
    for (uint32_t now_ms = 2000; now_ms <= 8000; now_ms += kStepMs) {
        sky.simulator.step(now_ms);
        if (chip.moving() && !was_moving) starts++;
        was_moving = chip.moving();
    }
    CHECK(int(sky.announcing_level()) == 1);
    CHECK(starts == 2);
    CHECK(sky.buzzer().motor_starts() == 2);
}

TEST_CASE("product: the motor is not left running after its calls") {
    Sky sky;
    models::Drv2605& chip = sky.simulator.platform().chips().haptic;
    uint32_t now_ms = sky.with_a_target_in_the_window();

    sky.run(now_ms, now_ms + 3000);
    CHECK_FALSE(chip.moving());
    CHECK(chip.standby());
    CHECK(sky.buzzer().guard_cuts() == 0);
}

TEST_CASE("product: a unit with no haptic driver flies, sounds, and says what is missing") {
    constexpr ports::Capabilities kNoHaptic = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Haptic));
    Rig rig{kNoHaptic};
    REQUIRE(rig.setup() == Status::Ok);

    CHECK(rig.product.flyable());
    CHECK_FALSE(ports::has(rig.product.capabilities(), ports::Capability::Haptic));

    rig.push_timed_fix(0, 300);
    rig.run(rig.now_ms, rig.now_ms + 1000);
    CHECK(rig.platform.annunciator().tone_commands() >= 1);
    CHECK(rig.platform.chips().haptic.moving() == false);
}

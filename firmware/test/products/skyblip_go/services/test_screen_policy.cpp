#include "core/events/input.h"
#include "test/support/screen_rig.h"

TEST_CASE("screen policy: a static frame is re-presented once, as its redrive, and never again") {
    ScreenRig rig;
    rig.run_seconds(3);
    CHECK(rig.chip.present_count == 2);
    CHECK_FALSE(rig.chip.last_full);

    rig.run_seconds(30);
    CHECK(rig.chip.present_count == 3);
    rig.run_seconds(60);
    CHECK(rig.chip.present_count == 3);
}

TEST_CASE("screen policy: a minute of changing frames costs partials and no full") {
    ScreenRig rig;
    rig.run_seconds(3);

    rig.churn(60);
    CHECK(rig.chip.present_count > 1);
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: hours of changing frames never cost a full refresh") {
    ScreenRig rig;
    rig.run_seconds(3);
    const int boot = rig.chip.present_count;

    rig.churn_at(60000, 180);
    CHECK(rig.chip.present_count > boot);
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: a page change goes through black, not through the full waveform") {
    ScreenRig rig;
    rig.run_seconds(3);
    const int before = rig.chip.present_count;

    rig.screen.next_page();
    rig.tick(rig.now_ms += 1000);
    CHECK(rig.chip.present_count == before + 1);
    CHECK_FALSE(rig.chip.last_full);
    CHECK(rig.glass_all_black());

    rig.tick(rig.now_ms += 600);
    CHECK(rig.chip.present_count == before + 2);
    CHECK_FALSE(rig.glass_all_black());
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: a wipe leaves the rails up, and the page behind it puts them down") {
    ScreenRig rig;
    rig.run_seconds(3);

    rig.screen.next_page();
    rig.tick(rig.now_ms += 1000);
    REQUIRE(rig.glass_all_black());
    CHECK(rig.chip.rails_on);

    rig.tick(rig.now_ms += 400);
    REQUIRE_FALSE(rig.glass_all_black());
    CHECK_FALSE(rig.chip.rails_on);
}

TEST_CASE("screen policy: a second page change on a black glass costs no second wipe") {
    ScreenRig rig;
    rig.run_seconds(3);
    const int before = rig.chip.present_count;

    rig.screen.next_page();
    rig.tick(rig.now_ms += 1000);
    REQUIRE(rig.glass_all_black());

    rig.screen.next_page();
    rig.tick(rig.now_ms += 600);
    CHECK(rig.chip.present_count == before + 2);
    CHECK_FALSE(rig.glass_all_black());
    CHECK(rig.screen.page() == go::Page::SixPack);
}

TEST_CASE("screen policy: a fix arriving is a data change, presented as a partial") {
    ScreenRig rig;
    rig.state.own.fix_valid = false;
    rig.run_seconds(3);
    const int before = rig.chip.present_count;

    rig.state.own.fix_valid = true;
    rig.tick(rig.now_ms += 1000);
    CHECK(rig.chip.present_count == before + 1);
    CHECK_FALSE(rig.glass_all_black());
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: the loudest alarm standing still gets the page its black") {
    ScreenRig rig;
    rig.run_seconds(3);

    rig.alarm(traffic::Level::Advisory);
    rig.screen.next_page();
    rig.tick(rig.now_ms += 1000);
    CHECK(rig.glass_all_black());
    CHECK_FALSE(rig.chip.last_full);

    rig.tick(rig.now_ms += 400);
    CHECK_FALSE(rig.glass_all_black());
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: converging traffic takes a flying page back to the radar" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    rig.run_seconds(3);
    rig.screen.next_page();
    rig.run_seconds(2);
    REQUIRE(rig.screen.page() != go::Page::Radar);

    rig.alarm(go::ScreenService::kAlarmTakesGlass);
    rig.run_seconds(2);
    CHECK(rig.screen.page() == go::Page::Radar);

    rig.screen.next_page();
    rig.run_seconds(2);
    CHECK(rig.screen.page() != go::Page::Radar);
}

TEST_CASE("screen policy: converging traffic leaves the diagnostics pages standing") {
    ScreenRig rig;
    rig.run_seconds(3);
    rig.show(go::Page::Status);
    rig.run_seconds(2);
    REQUIRE(rig.screen.page() == go::Page::Status);

    rig.alarm(go::ScreenService::kAlarmTakesGlass);
    rig.run_seconds(2);
    CHECK(rig.screen.page() == go::Page::Status);
}

TEST_CASE("screen policy: converging traffic leaves the diagnostics menu standing") {
    ScreenRig rig;
    rig.run_seconds(3);
    rig.tap();
    REQUIRE(rig.screen.page() == go::Page::Nearby);
    rig.press();
    rig.run_seconds(2);
    REQUIRE(rig.screen.editor().page() == go::Page::Nearby);

    rig.alarm(go::ScreenService::kAlarmTakesGlass);
    rig.run_seconds(2);
    CHECK(rig.screen.mode() == go::Mode::Menu);
    CHECK(rig.screen.editor().active());
}

TEST_CASE("screen policy: converging traffic takes the settings mode back off the glass" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    rig.run_seconds(3);
    rig.bus.input.push(events::ContactEvent{events::Contact::Button, true, rig.now_ms});
    rig.bus.input.push(events::ContactEvent{events::Contact::Button, false, rig.now_ms + 100});
    rig.run_seconds(2);
    REQUIRE(rig.screen.mode() == go::Mode::Menu);
    REQUIRE(rig.screen.editor().active());

    rig.alarm(go::ScreenService::kAlarmTakesGlass);
    rig.run_seconds(2);
    CHECK(rig.screen.mode() == go::Mode::Page);
    CHECK(rig.screen.page() == go::Page::Radar);
    CHECK_FALSE(rig.screen.editor().active());
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: presents wait for the panel, none is issued mid-refresh") {
    ScreenRig rig;
    rig.tick(rig.now_ms += 1000);
    const int count = rig.chip.present_count;

    rig.state.own.satellites = 8;
    rig.screen.mark_dirty();
    rig.tick(rig.now_ms += 100);
    CHECK(rig.chip.present_count == count);

    rig.tick(rig.now_ms += 2700);
    CHECK(rig.chip.present_count == count + 1);
}

TEST_CASE("screen policy: the long touch that silences an alarm costs no wipe and no page") {
    ScreenRig rig;
    rig.run_seconds(3);
    rig.screen.next_page();
    rig.run_seconds(2);
    REQUIRE(rig.screen.page() != go::Page::Radar);

    rig.threat(traffic::Level::Advisory, 0, 1500, rig.now_ms);
    rig.run_seconds(2);
    const go::Page chosen = rig.screen.page();

    rig.long_touch();
    CHECK(rig.screen.page() == chosen);
    CHECK_FALSE(rig.glass_all_black());

    rig.dismiss();
    rig.run_seconds(2);
    rig.long_touch();
    CHECK(rig.screen.page() == go::Page::Radar);
}

TEST_CASE("screen policy: the walk is every picture the board can draw, and every tap changes it" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    rig.run_seconds(3);

    const go::Page walk[3] = {go::Page::Nearby, go::Page::SixPack, go::Page::Radar};
    for (go::Page expected : walk) {
        rig.screen.next_page();
        rig.run_seconds(2);
        CHECK(rig.screen.page() == expected);
    }
}

TEST_CASE("screen policy: the g-meter is on the walk only where the sensor is fitted" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    rig.roles.capabilities = rig.roles.capabilities | ports::Capability::Inclinometer;
    rig.run_seconds(3);

    const go::Page walk[4] = {go::Page::Nearby, go::Page::SixPack, go::Page::GMeter,
                              go::Page::Radar};
    for (go::Page expected : walk) {
        rig.screen.next_page();
        rig.run_seconds(2);
        CHECK(rig.screen.page() == expected);
    }
}

TEST_CASE("screen policy: an alarm arriving on a radar already read leaves the glass standing") {
    ScreenRig rig;
    rig.run_seconds(3);
    REQUIRE(rig.screen.page() == go::Page::Radar);

    rig.threat(go::ScreenService::kAlarmTakesGlass, 0, 1500, rig.now_ms);
    rig.tick(rig.now_ms += 1000);
    CHECK_FALSE(rig.glass_all_black());
    CHECK(rig.screen.page() == go::Page::Radar);
}

TEST_CASE("screen policy: the long touch on the radar takes the picture through black") {
    ScreenRig rig;
    rig.run_seconds(3);
    REQUIRE(rig.screen.page() == go::Page::Radar);
    const int settled = rig.chip.present_count;

    rig.long_touch();
    CHECK(rig.glass_all_black());

    rig.run_seconds(2);
    CHECK(rig.screen.page() == go::Page::Radar);
    CHECK_FALSE(rig.glass_all_black());
    CHECK(rig.chip.present_count == settled + 2);
    CHECK_FALSE(rig.chip.last_full);
}

TEST_CASE("screen policy: an alarm flashes the wedge at a flip a second" *
          doctest::test_suite("main")) {
    ScreenRig rig;
    rig.run_seconds(3);
    const int settled = rig.chip.present_count;

    rig.threat(traffic::Level::Advisory, 0, 1500, rig.now_ms);
    for (int i = 0; i < 100; i++) rig.tick(rig.now_ms += 100);
    const int flips = rig.chip.present_count - settled;
    CHECK(flips >= 9);
    CHECK(flips <= 11);

    rig.dismiss();
    for (int i = 0; i < 20; i++) rig.tick(rig.now_ms += 100);
    const int held = rig.chip.present_count;
    for (int i = 0; i < 100; i++) rig.tick(rig.now_ms += 100);
    CHECK(rig.chip.present_count == held);
}

TEST_CASE("screen policy: an alarm past twelve quiet aircraft still flashes its wedge") {
    ScreenRig rig;
    rig.run_seconds(3);
    for (uint32_t i = 0; i < go::kMaxRadarTargets; i++) {
        model::AircraftObservation observation{};
        observation.address = 0x500000 + i;
        observation.position_valid = true;
        observation.latitude_1e7 = rig.state.own.latitude_1e7 + 90000 + 1000 * int32_t(i);
        observation.longitude_1e7 = rig.state.own.longitude_1e7;
        observation.altitude_m = 3000;
        observation.received.at_s = rig.now_ms / 1000;
        observation.at_ms = rig.now_ms;
        rig.state.traffic.update(observation, rig.now_ms / 1000);
    }
    rig.run_seconds(2);
    const int settled = rig.chip.present_count;

    rig.threat(traffic::Level::Advisory, 0, 1500, rig.now_ms);
    for (int i = 0; i < 100; i++) rig.tick(rig.now_ms += 100);
    CHECK(rig.chip.present_count - settled >= 9);
}

namespace {

constexpr uint32_t kPassMs = 11;
constexpr uint32_t kSecondMs = 1000;

void locked_tick(ScreenRig& rig, uint32_t now_ms) {
    rig.state.clock.utc_valid = true;
    rig.state.clock.pps_locked = true;
    rig.state.clock.since_edge_ms = now_ms % kSecondMs;
    rig.tick(now_ms);
}

bool on_the_redraw_phase(uint32_t now_ms) {
    return now_ms % kSecondMs >= go::ScreenService::kLockedRedrawWindowStartMs &&
           now_ms % kSecondMs < go::ScreenService::kLockedRedrawWindowStartMs + kPassMs;
}

int locked_presents(ScreenRig& rig, uint32_t for_ms) {
    int presents = 0;
    for (const uint32_t end = rig.now_ms + for_ms; rig.now_ms < end; rig.now_ms += kPassMs) {
        if (rig.now_ms % kSecondMs < kPassMs) rig.state.flight.seconds += 60;
        const int before = rig.chip.present_count;
        locked_tick(rig, rig.now_ms);
        if (rig.chip.present_count == before) continue;
        presents++;
        CAPTURE(rig.now_ms);
        CHECK(on_the_redraw_phase(rig.now_ms));
    }
    return presents;
}

}

TEST_CASE("screen policy: under a PPS lock a moving page is redrawn once a second, on one phase") {
    ScreenRig rig;
    rig.run_seconds(3);

    const int presents = locked_presents(rig, 100 * kSecondMs);
    CHECK(presents >= 99);
    CHECK(presents <= 101);
}

TEST_CASE("screen policy: under a PPS lock an alarm flashes the wedge on the redraw phase") {
    ScreenRig rig;
    rig.run_seconds(3);
    rig.threat(traffic::Level::Advisory, 0, 1500, rig.now_ms);
    for (const uint32_t end = rig.now_ms + 2 * kSecondMs; rig.now_ms < end; rig.now_ms += kPassMs)
        locked_tick(rig, rig.now_ms);

    int flips = 0;
    for (const uint32_t end = rig.now_ms + 60 * kSecondMs; rig.now_ms < end;
         rig.now_ms += kPassMs) {
        const int before = rig.chip.present_count;
        locked_tick(rig, rig.now_ms);
        if (rig.chip.present_count == before) continue;
        flips++;
        CAPTURE(rig.now_ms);
        CHECK(on_the_redraw_phase(rig.now_ms));
    }
    CHECK(flips >= 59);
    CHECK(flips <= 61);
}

TEST_CASE("screen policy: under a PPS lock a redraw the busy glass refused lands the next second") {
    ScreenRig rig;
    rig.run_seconds(3);
    for (const uint32_t end = rig.now_ms + 3 * kSecondMs; rig.now_ms < end; rig.now_ms += kPassMs)
        locked_tick(rig, rig.now_ms);

    rig.now_ms = (rig.now_ms / kSecondMs + 1) * kSecondMs +
                 go::ScreenService::kLockedRedrawWindowStartMs - 50;
    const int before = rig.chip.present_count;
    rig.state.flight.seconds += 60;
    rig.screen.mark_dirty();
    locked_tick(rig, rig.now_ms);
    REQUIRE(rig.chip.present_count == before + 1);
    rig.now_ms += kPassMs;

    CHECK(locked_presents(rig, 5 * kSecondMs) == 4);
}

TEST_CASE("screen policy: under a PPS lock the screen is recorded once a second, on one phase") {
    ScreenRig rig;
    rig.recorder.arm();
    rig.run_seconds(3);
    diagnostics::Record record{};
    while (rig.recorder.peek(record)) rig.recorder.commit();

    int recorded = 0;
    for (const uint32_t end = rig.now_ms + 30 * kSecondMs; rig.now_ms < end;
         rig.now_ms += kPassMs) {
        locked_tick(rig, rig.now_ms);
        while (rig.recorder.peek(record)) {
            rig.recorder.commit();
            if (record.type != diagnostics::Type::Screen) continue;
            recorded++;
            CAPTURE(rig.now_ms);
            CHECK(record.phase_valid());
            CHECK(record.into_ms >= go::ScreenService::kLockedRedrawWindowStartMs);
            CHECK(record.into_ms < go::ScreenService::kLockedRedrawWindowStartMs + kPassMs);
        }
    }
    CHECK(recorded >= 29);
    CHECK(recorded <= 31);
}

TEST_CASE(
    "screen policy: under a PPS lock a pass that reaches the phase too late leaves it alone") {
    ScreenRig rig;
    rig.run_seconds(3);
    locked_presents(rig, 3 * kSecondMs);

    rig.now_ms = (rig.now_ms / kSecondMs + 1) * kSecondMs;
    locked_tick(rig, rig.now_ms + go::ScreenService::kLockedRedrawWindowStartMs - 10);
    const int before = rig.chip.present_count;
    rig.state.flight.seconds += 60;
    locked_tick(rig, rig.now_ms + go::ScreenService::kLockedRedrawWindowEndMs);
    CHECK(rig.chip.present_count == before);

    rig.now_ms += kSecondMs;
    CHECK(locked_presents(rig, kSecondMs) == 1);
}

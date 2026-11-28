#include "core/timing/channel.h"
#include "core/timing/transmit.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::timing;

TEST_CASE("channel: the floor starts at the seed and walks to what the receiver hears") {
    NoiseFloor floor;
    CHECK(floor.level_dbm() == NoiseFloor::kSeedDbm);
    CHECK(floor.samples() == 0);

    for (int i = 0; i < 500; i++) floor.sample(-118);
    CHECK(floor.level_dbm() == -118);
    CHECK(floor.samples() == 500);

    for (int i = 0; i < 500; i++) floor.sample(-96);
    CHECK(floor.level_dbm() == -96);
}

TEST_CASE("channel: one loud sample barely moves the average, a site full of them moves it all") {
    NoiseFloor floor;
    floor.sample(-40);
    CHECK(floor.level_dbm() <= NoiseFloor::kSeedDbm + 4);

    NoiseFloor site;
    for (int i = 0; i < 200; i++) site.sample(-85);
    CHECK(site.level_dbm() == -85);
}

TEST_CASE("channel: one level is a window of readings, not the instant one landed on") {
    CHECK(ChannelLevel::kWindowUs == PoliteAccess::kCcaWindowUs);
    CHECK(ChannelLevel::kWindowUs >= en300220::kCcaIntervalFloorUs);
    CHECK(ChannelLevel::kSamples >= 2);
    CHECK(ChannelLevel::kSampleSpacingUs * (ChannelLevel::kSamples - 1) >= ChannelLevel::kWindowUs);
    CHECK(ChannelLevel::kSamples <= ChannelLevel::kMaxSamples);
}

TEST_CASE("channel: a window is averaged as power, not as decibels") {
    const int8_t flat[ChannelLevel::kSamples] = {-100, -100, -100, -100, -100,
                                                 -100, -100, -100, -100};
    CHECK(ChannelLevel::mean_dbm(flat, ChannelLevel::kSamples) == -100);

    const int8_t burst[ChannelLevel::kSamples] = {-100, -100, -100, -100, -60,
                                                  -100, -100, -100, -100};
    CHECK(ChannelLevel::mean_dbm(burst, ChannelLevel::kSamples) == -69);

    const int8_t pair[2] = {-70, -70};
    CHECK(ChannelLevel::mean_dbm(pair, 2) == -70);
    const int8_t half[2] = {-70, -127};
    CHECK(ChannelLevel::mean_dbm(half, 2) == -73);

    CHECK(ChannelLevel::mean_dbm(flat, 0) == 0);
    CHECK(ChannelLevel::mean_dbm(nullptr, ChannelLevel::kSamples) == 0);
}

TEST_CASE("channel: the floor hears the window, not the instant one read landed on") {
    const int8_t window[ChannelLevel::kSamples] = {-110, -110, -110, -110, -55,
                                                   -110, -110, -110, -110};
    NoiseFloor windowed, instant;
    for (int i = 0; i < 400; i++) {
        windowed.sample(ChannelLevel::mean_dbm(window, ChannelLevel::kSamples));
        instant.sample(window[0]);
    }
    CHECK(instant.level_dbm() == window[0]);
    CHECK(windowed.level_dbm() > instant.level_dbm() + 40);
}

TEST_CASE("channel: the declared route is the duty cycle, and nothing else refuses a burst") {
    CHECK(AirTime::kLimitPermille == 10);
    CHECK(AirTime::kBudgetMs == AirTime::kWindowMs / 100);

    AirTime air;
    air.spend(0, AirTime::kBudgetMs);
    CHECK_FALSE(air.may_spend(0, Transmitter::kAirTimeMs));
    CHECK_FALSE(air.may_spend(1000, Transmitter::kAirTimeMs));
}

TEST_CASE("channel: air time is counted per rolling hour and leaves it again" *
          doctest::test_suite("main")) {
    AirTime air;
    for (uint32_t second = 0; second < 3600; second++)
        air.spend(second * 1000, Transmitter::kAirTimeMs);

    CHECK(air.bursts() == 3600);
    CHECK(air.total_ms() == 3600 * Transmitter::kAirTimeMs);
    CHECK(air.window_ms(3599000) == 18000);
    CHECK(air.permille(3599000) == 5);
    CHECK(air.permille(3599000) * 2 == AirTime::kLimitPermille);
    CHECK(air.window_ms(3599000 + AirTime::kWindowMs) == 0);
    CHECK(air.total_ms() == 18000);
}

TEST_CASE("channel: the hour's allowance is 1% of it, and the counter stops at the figure" *
          doctest::test_suite("main")) {
    CHECK(AirTime::kBudgetMs == AirTime::kWindowMs / 100);
    CHECK(AirTime::kBudgetMs == 36000);

    AirTime air;
    uint32_t refused = 0;
    for (uint32_t now_ms = 0; now_ms < AirTime::kWindowMs; now_ms += 100) {
        if (air.may_spend(now_ms, Transmitter::kAirTimeMs))
            air.spend(now_ms, Transmitter::kAirTimeMs);
        else
            refused++;
    }
    CHECK(air.window_ms(AirTime::kWindowMs - 100) == AirTime::kBudgetMs);
    CHECK(refused > 0);
    CHECK_FALSE(air.may_spend(AirTime::kWindowMs - 100, Transmitter::kAirTimeMs));
}

TEST_CASE("channel: the rolling duty-cycle hour spans the 49.7-day wrap") {
    AirTime air;
    const uint32_t start = 0xFFFFFFFFu - 1800u * 1000u + 1u;
    for (uint32_t i = 0; i < 3600; i++) air.spend(start + i * 1000u, Transmitter::kAirTimeMs);

    const uint32_t last = start + 3599u * 1000u;
    CHECK(air.bursts() == 3600);
    CHECK(air.total_ms() == 3600 * Transmitter::kAirTimeMs);
    CHECK(air.window_ms(last) == 18000);
    CHECK(air.permille(last) == 5);
    AirTime hot;
    uint32_t spent = 0;
    for (uint32_t i = 0; i < 36000; i++) {
        const uint32_t at = start + i * 100u;
        if (!hot.may_spend(at, Transmitter::kAirTimeMs)) continue;
        hot.spend(at, Transmitter::kAirTimeMs);
        spent += Transmitter::kAirTimeMs;
    }
    CHECK(spent <= AirTime::kBudgetMs);
    CHECK(hot.window_ms(start + 35999u * 100u) == AirTime::kBudgetMs);
}

TEST_CASE("channel: air time spent before the wrap leaves the hour after it") {
    AirTime air;
    air.spend(0xFFFFF000u, 1000);
    CHECK(air.window_ms(0xFFFFF000u) == 1000);
    CHECK(air.window_ms(0xFFFFF000u + AirTime::kWindowMs - 5000u) == 1000);
    CHECK(air.window_ms(0xFFFFF000u + AirTime::kWindowMs) == 0);
    CHECK(air.total_ms() == 1000);
}

TEST_CASE("channel: a silence longer than the window empties it and keeps the total") {
    AirTime air;
    air.spend(1000, 5);
    air.spend(1000 + 24u * 3600u * 1000u, 5);
    CHECK(air.window_ms(1000 + 24u * 3600u * 1000u) == 5);
    CHECK(air.total_ms() == 10);
    CHECK(air.bursts() == 2);
}

#include "core/events/sensor.h"
#include "core/power/battery.h"
#include "core/power/cutoff.h"
#include "doctest/doctest.h"
#include "products/skyblip_go/settings.h"
#include "test/support/product_rig.h"
#include "test/support/settings_link.h"

using namespace skyblip;
using namespace skyblip::power;

namespace {

constexpr CurvePoint kCurve[] = {
    {3200, 0},  {3300, 2},  {3500, 5},  {3600, 12}, {3700, 25}, {3750, 40},  {3800, 55},
    {3850, 65}, {3900, 75}, {3950, 83}, {4000, 89}, {4100, 95}, {4200, 100},
};
constexpr Ladder kLadder{3600, 3500};
constexpr uint16_t kCriticalMv = kLadder.critical_mv;

}

TEST_CASE("battery: tens of millivolts are tens of percent in the flat middle") {
    CHECK(int(percent_from_mv(kCurve, 3800)) == 55);
    CHECK(int(percent_from_mv(kCurve, 3760)) == 43);
    CHECK(int(percent_from_mv(kCurve, 3840)) == 63);
}

TEST_CASE("battery: the trim is a signed millivolt offset, and zero is the identity") {
    for (uint16_t raw = 3000; raw <= 4300; raw = static_cast<uint16_t>(raw + 100))
        CHECK(calibrated_mv(raw, 0) == raw);

    CHECK(calibrated_mv(3800, -40) == 3760);
    CHECK(calibrated_mv(3800, 40) == 3840);
    CHECK(calibrated_mv(3800, kCalibrationCeilingMv) == 3800u + kCalibrationCeilingMv);
    CHECK(calibrated_mv(3800, -kCalibrationCeilingMv) == 3800u - kCalibrationCeilingMv);
}

TEST_CASE("battery: a trim can never push a reading out of the range a reading has") {
    CHECK(calibrated_mv(0, -32768) == 0);
    CHECK(calibrated_mv(10, -300) == 0);
    CHECK(calibrated_mv(65535, 32767) == 65535);
    CHECK(calibrated_mv(65500, 300) == 65535);
}

TEST_CASE("battery: the trimmed sample is the same sample, charger state and all") {
    events::BatterySample on_the_cable{};
    on_the_cable.divider_mv = 4000;
    on_the_cable.external_power = true;
    CHECK(calibrated(on_the_cable, -60).external_power);
    CHECK(calibrated(on_the_cable, -60).divider_mv == 3940);

    events::BatterySample raw{};
    raw.divider_mv = 3540;
    const events::BatterySample trimmed = calibrated(raw, -60);
    CHECK(raw.divider_mv > kCriticalMv);
    CHECK(trimmed.divider_mv < kCriticalMv);

    Gauge gauge{kCurve};
    CutoffMonitor monitor{kLadder};
    Gauge untrimmed_gauge{kCurve};
    CutoffMonitor untrimmed_monitor{kLadder};
    for (int i = 0; i < kLevelSamples + 1; i++) {
        gauge.apply(trimmed);
        monitor.apply(trimmed);
        untrimmed_gauge.apply(raw);
        untrimmed_monitor.apply(raw);
    }
    CHECK(gauge.state().cell_mv == 3480);
    CHECK(monitor.level() == PowerLevel::Critical);
    CHECK(untrimmed_gauge.state().cell_mv == 3540);
    CHECK(untrimmed_monitor.level() != PowerLevel::Critical);
}

TEST_CASE("battery: a unit that reads high is corrected by one number from the line") {
    constexpr uint16_t kBenchMv = 3800;
    constexpr uint16_t kThisUnitReadsMv = 3850;

    go::Settings settings = go::defaults();
    REQUIRE(apply_patch(settings, "{\"battery_offset_mv\":-50}") == Status::Ok);

    events::BatterySample sample{};
    sample.divider_mv = kThisUnitReadsMv;

    Gauge uncalibrated{kCurve};
    Gauge trimmed{kCurve};
    for (int i = 0; i < 3; i++) {
        uncalibrated.apply(sample);
        trimmed.apply(calibrated(sample, settings.battery_offset_mv));
    }
    CHECK(uncalibrated.state().cell_mv == kThisUnitReadsMv);
    CHECK(trimmed.state().cell_mv == kBenchMv);
    CHECK(trimmed.state().percent == percent_from_mv(kCurve, kBenchMv));
    CHECK(int(uncalibrated.state().percent) == 65);
    CHECK(int(trimmed.state().percent) == 55);
}

TEST_CASE("product: a charge however long leaves the trim where the line set it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.settings().battery_offset_mv = -15;

    rig.platform.battery().external_power = true;
    rig.platform.battery().divider_mv = 3960;
    rig.run_for(10000);
    rig.platform.battery().divider_mv = 4160;
    rig.run(rig.now_ms, rig.now_ms + 300000);
    CHECK(int(rig.settings().battery_offset_mv) == -15);
}

TEST_CASE("product: an implausible battery sample between two flat sags breaks the cutoff run") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(5000);

    rig.platform.battery().divider_mv = 3100;
    rig.run_for(2 * kBatteryPeriodMs);
    REQUIRE_FALSE(rig.product.power().cutoff());

    rig.platform.battery().divider_mv = 0;
    rig.run_for(kBatteryPeriodMs);

    rig.platform.battery().divider_mv = 3100;
    rig.run_for(kBatteryPeriodMs);
    CHECK_FALSE(rig.product.power().cutoff());
    CHECK_FALSE(rig.product.shutdown().going_down());
}

TEST_CASE("product: external power clears critical even when the divider reads zero") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run_for(5000);

    rig.platform.battery().divider_mv = 3400;
    rig.run_for(4 * kBatteryPeriodMs);
    REQUIRE(rig.state().power.level == PowerLevel::Critical);
    REQUIRE_FALSE(rig.product.power().cutoff_monitor().may_write(DurableWrite::Settings));

    rig.platform.battery().external_power = true;
    rig.platform.battery().divider_mv = 0;
    rig.run_for(2 * kBatteryPeriodMs);
    CHECK(rig.state().power.level == PowerLevel::Normal);
    CHECK(rig.product.power().cutoff_monitor().may_write(DurableWrite::Settings));
}

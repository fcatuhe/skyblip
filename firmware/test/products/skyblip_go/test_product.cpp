#include <cstdlib>
#include <string>

#include "core/annunciation/annunciator.h"
#include "core/events/link.h"
#include "core/model/aircraft.h"
#include "core/model/ownship.h"
#include "core/protocol/adsl.h"
#include "doctest/doctest.h"
#include "test/support/product_rig.h"

using namespace skyblip;

TEST_CASE("product: setup brings the radio to Rx and reports its capabilities") {
    Rig rig;
    CHECK(rig.setup() == Status::Ok);
    CHECK(rig.state().started);
    CHECK(ports::has(rig.product.capabilities(), ports::Capability::Rf | ports::Capability::Gnss));
    CHECK(ports::has(rig.product.capabilities(), platform::host::Platform::kFullyFitted));
}

TEST_CASE("product: a missing optional capability flies, a required one refuses") {
    constexpr ports::Capabilities kNoHaptic = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Haptic));
    Rig degraded(kNoHaptic);
    CHECK(degraded.setup() == Status::Ok);
    CHECK(degraded.product.flyable());
    CHECK_FALSE(ports::has(degraded.product.capabilities(), ports::Capability::Haptic));

    constexpr ports::Capabilities kNoGnss = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Gnss));
    Rig refused(kNoGnss);
    CHECK(refused.setup() == Status::Down);
    CHECK_FALSE(refused.state().started);
}

TEST_CASE("product: the radio executor is armed against slot deadlines, not polled") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    const uint32_t before = rig.product.radio().arm_count();
    rig.run(0, 3000);
    CHECK(rig.product.radio().arm_count() >= before + 4);
}

TEST_CASE("product: step() runs the service cycle deterministically under a modelled clock") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 3000);
    uint8_t packet[6] = {1, 2, 3, 4, 5, 6};
    rig.platform.chips().radio.queue_rx(packet, sizeof(packet));
    rig.run(3000, 4200);
    CHECK(rig.state().air.rx_unframed >= 1);
    CHECK(rig.state().air.rx_bad == 0);
    CHECK(rig.state().traffic.count() == 0);
}

TEST_CASE("product: the e-paper refreshes on change, not on cadence") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.run(0, 5000);
    CHECK(rig.platform.chips().epd.present_count == 2);
    CHECK_FALSE(rig.platform.chips().epd.last_full);

    rig.push_fix(1000, 1);
    rig.run(5000, 8000);
    CHECK(rig.platform.chips().epd.present_count == 3);
    CHECK_FALSE(rig.platform.chips().epd.last_full);
}

TEST_CASE("product: persisted settings are loaded on setup") {
    Rig rig;
    go::Settings settings = go::defaults();
    settings.alarm = go::Alarm::Soft;
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    go::to_blob(settings, blob, sizeof(blob));
    REQUIRE(rig.platform.key_value().write("settings", blob, go::blob_size()) == Status::Ok);

    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.settings().alarm == go::Alarm::Soft);
}

TEST_CASE("product: the identity a tablet is told is the unlock code's, not a stored setting's") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.raise_link(1);
    rig.run(0, 100);
    rig.send("{\"command\":\"get\"}");
    rig.run(100, 200);

    const std::string reply = rig.last_on(events::Endpoint::Config);
    CHECK(reply.find("\"address\":23294") != std::string::npos);
    CHECK(reply.find("\"address_mapping_table\":58") != std::string::npos);
}

TEST_CASE("product: a Go warns low at 3725 mV on its small pack, a Go+ only at 3600 on its large" *
          doctest::test_suite("main")) {
    Rig go(ports::without(platform::host::Platform::kFullyFitted, go::kPlusParts));
    Rig plus;
    for (Rig* rig : {&go, &plus}) {
        rig->platform.battery().divider_mv = 3650;
        REQUIRE(rig->setup() == Status::Ok);
        rig->run(0, 12000);
    }
    CHECK(go.state().power.level == power::PowerLevel::Low);
    CHECK(go.state().power.battery.percent ==
          power::percent_from_mv(boards::t_echo_plus::kTEchoPack.curve, 3650));
    CHECK(plus.state().power.level == power::PowerLevel::Normal);
    CHECK(plus.state().power.battery.percent ==
          power::percent_from_mv(boards::t_echo_plus::kTEchoPlusPack.curve, 3650));
}

TEST_CASE("product: the board reads the cell and the gauge publishes it") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(rig.state().power.battery.valid);

    rig.platform.battery().divider_mv = 3800;
    rig.run(0, 12000);
    CHECK(rig.state().power.battery.valid);
    CHECK(rig.state().power.battery.cell_mv == 3800);
    CHECK(rig.state().power.battery.percent ==
          power::percent_from_mv(boards::t_echo_plus::kTEchoPlusPack.curve, 3800));
    CHECK_FALSE(rig.state().power.battery.charging);
    CHECK_FALSE(rig.state().power.battery.external_power);
}

TEST_CASE("product: on USB power the gauge shows the cable and no state of charge") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.platform.battery().divider_mv = 3750;
    rig.run(0, 12000);
    REQUIRE(rig.state().power.battery.valid);

    rig.platform.battery().external_power = true;
    rig.platform.battery().divider_mv = 4690;
    rig.run(12000, 24000);
    CHECK(rig.state().power.battery.charging);
    CHECK(rig.state().power.battery.external_power);
    CHECK_FALSE(rig.state().power.battery.valid);
    CHECK(rig.state().power.battery.percent == 0);
}

TEST_CASE("product: a board with no battery sense says so instead of reporting empty") {
    constexpr ports::Capabilities kNoBattery = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) &
        ~static_cast<uint32_t>(ports::Capability::Battery));
    Rig rig{kNoBattery};
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(ports::has(rig.product.capabilities(), ports::Capability::Battery));

    rig.run(0, 12000);
    CHECK_FALSE(rig.state().power.battery.valid);
    CHECK(rig.state().power.battery.percent == 0);
}

TEST_CASE("product: settings changed over the link are persisted" * doctest::test_suite("main")) {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.settings().alarm = go::Alarm::Soft;
    rig.push_fix(0, 1);
    rig.run(0, 100);

    rig.send("{\"command\":\"set\",\"alarm\":\"loud\"}");
    rig.run(100, 300);
    rig.product.config_link().config().confirm();
    rig.run(300, 2400);

    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    size_t count = 0;
    REQUIRE(rig.platform.key_value().read("settings", blob, sizeof(blob), count) == Status::Ok);
    go::Settings stored{};
    REQUIRE(go::from_blob(blob, count, stored) == Status::Ok);
    CHECK(stored.alarm == go::Alarm::Loud);
}

TEST_CASE("product: the reset reason is read once at boot and kept") {
    Rig rig;
    rig.platform.system_power().causes = power::ResetCause::Watchdog | power::ResetCause::Software;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.reset_reason() == power::ResetReason::Watchdog);

    Rig fresh;
    fresh.platform.system_power().causes = power::ResetCause::PowerOn;
    REQUIRE(fresh.setup() == Status::Ok);
    CHECK(fresh.product.reset_reason() == power::ResetReason::PowerOn);
    CHECK(fresh.self_test_page().count_black() != rig.self_test_page().count_black());
}

TEST_CASE("product: the link is told at boot why the device came up") {
    Rig rig;
    rig.platform.system_power().causes = power::ResetCause::Watchdog;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.config_link().config().reset_reason() == power::ResetReason::Watchdog);

    Rig pressed;
    pressed.platform.system_power().causes = power::ResetCause::Pin;
    REQUIRE(pressed.setup() == Status::Ok);
    CHECK(pressed.product.config_link().config().reset_reason() == power::ResetReason::Pin);
}

TEST_CASE("product: a charger plugged into a sleeping device is not a boot" *
          doctest::test_suite("main")) {
    Rig rig;
    rig.platform.system_power().causes = power::ResetCause::UsbVbus | power::ResetCause::PowerOn;
    CHECK(rig.setup() == Status::Ok);
    CHECK(rig.product.boot_path() == power::BootPath::SleepAgain);

    CHECK_FALSE(rig.state().started);
    CHECK(rig.product.self_test().part_count == 0);
    CHECK(rig.platform.chips().epd.present_count == 0);
    CHECK(rig.product.reset_reason() == power::ResetReason::ChargerWake);

    rig.platform.system_power().system_off(power::Switch::Button);
    CHECK(rig.platform.system_power().system_offs == 1);
    CHECK(rig.platform.system_power().order_of(power::PowerDownStep::WakePinArmed) ==
          power::kPowerDownStepCount - 1);
}

TEST_CASE(
    "product: a refusal that leaves the glass parks the radio and the lamp and sleeps the panel") {
    Rig rig;
    rig.platform.battery().divider_mv = power::kBootLockoutMv - 1;
    rig.platform.system_power().retained_cell_on_glass = power::CellOnGlass::Flat;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.refused_frame() == power::RefusedFrame::Leave);
    REQUIRE(rig.platform.chips().epd.powered);

    rig.sleep_again();
    CHECK(rig.platform.chips().radio.sleeping);
    CHECK(rig.platform.indicator().parked());
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK(rig.platform.chips().epd.present_count == 0);
}

TEST_CASE("product: a framed refusal whose panel never settles still sleeps the panel") {
    Rig rig;
    rig.platform.battery().divider_mv = power::kBootLockoutMv - 1;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.refused_frame() == power::RefusedFrame::FlatCell);
    rig.platform.chips().epd.busy_stuck = true;

    rig.sleep_again();
    CHECK(rig.platform.chips().epd.present_count == 1);
    CHECK_FALSE(rig.platform.chips().epd.powered);
    CHECK(rig.platform.chips().radio.sleeping);
    CHECK(rig.platform.indicator().parked());
}

TEST_CASE("product: a refusal waits for the radio to park, and goes dark at the ceiling") {
    Rig rig;
    rig.platform.battery().divider_mv = power::kBootLockoutMv - 1;
    rig.platform.system_power().retained_cell_on_glass = power::CellOnGlass::Flat;
    REQUIRE(rig.setup() == Status::Ok);
    REQUIRE(rig.product.refused_frame() == power::RefusedFrame::Leave);
    rig.product.board().rf().defer_park = true;

    const uint32_t released_ms = power::kReleaseSettleMs;
    CHECK_FALSE(rig.product.park_refusal(0));
    CHECK_FALSE(rig.product.park_refusal(released_ms));
    CHECK_FALSE(rig.product.park_refusal(released_ms + go::kRadioParkCeilingMs - 1));
    CHECK(rig.product.board().rf().abandons() == 0);
    CHECK(rig.product.park_refusal(released_ms + go::kRadioParkCeilingMs));
    CHECK(rig.product.board().rf().abandons() == 1);
}

TEST_CASE("product: the same charger with the button held is a boot") {
    Rig rig;
    rig.platform.system_power().causes = power::ResetCause::UsbVbus | power::ResetCause::PowerOn;
    rig.platform.board_gpio().button_down = true;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK(rig.product.boot_path() == power::BootPath::Run);
    CHECK(rig.state().started);
    CHECK(rig.self_test_page().count_black() > 0);
}

TEST_CASE("product: a button wake and a first power-on are both a device") {
    Rig pressed;
    pressed.platform.system_power().causes = power::ResetCause::LowPowerWake;
    REQUIRE(pressed.setup() == Status::Ok);
    CHECK(pressed.product.boot_path() == power::BootPath::Run);
    CHECK(pressed.state().started);

    Rig fresh;
    fresh.platform.system_power().causes = power::ResetCause::PowerOn;
    REQUIRE(fresh.setup() == Status::Ok);
    CHECK(fresh.product.boot_path() == power::BootPath::Run);
    CHECK(fresh.state().started);
}

TEST_CASE("product: the battery trim reaches the gauge and the cutoff rule together") {
    Rig trimmed;
    go::Settings settings = go::defaults();
    settings.battery_offset_mv = -60;
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    go::to_blob(settings, blob, sizeof(blob));
    REQUIRE(trimmed.platform.key_value().write("settings", blob, go::blob_size()) == Status::Ok);
    REQUIRE(trimmed.setup() == Status::Ok);
    REQUIRE(trimmed.settings().battery_offset_mv == -60);

    trimmed.platform.battery().divider_mv = 3540;
    trimmed.run(0, 12000);
    CHECK(trimmed.state().power.battery.cell_mv == 3480);
    CHECK(trimmed.state().power.battery.percent ==
          power::percent_from_mv(boards::t_echo_plus::kTEchoPlusPack.curve, 3480));
    CHECK(trimmed.state().power.level == power::PowerLevel::Critical);

    Rig raw;
    REQUIRE(raw.setup() == Status::Ok);
    raw.platform.battery().divider_mv = 3540;
    raw.run(0, 12000);
    CHECK(raw.state().power.battery.cell_mv == 3540);
    CHECK(raw.state().power.level == power::PowerLevel::Low);
}

TEST_CASE("product: the boot lockout reads the trimmed cell, not the raw divider") {
    go::Settings settings = go::defaults();
    settings.battery_offset_mv = -60;
    uint8_t blob[common::ConfigLinkService::kBlobBytes];
    go::to_blob(settings, blob, sizeof(blob));

    Rig trimmed;
    REQUIRE(trimmed.platform.key_value().write("settings", blob, go::blob_size()) == Status::Ok);
    trimmed.platform.battery().divider_mv = 3440;
    REQUIRE(trimmed.setup() == Status::Ok);
    CHECK(trimmed.product.boot_cell().cell_mv == 3380);
    CHECK(trimmed.product.boot_path() == power::BootPath::SleepAgain);

    Rig untrimmed;
    untrimmed.platform.battery().divider_mv = 3440;
    REQUIRE(untrimmed.setup() == Status::Ok);
    CHECK(untrimmed.product.boot_path() == power::BootPath::Run);
}

namespace {

std::string status_of(Rig& rig) {
    rig.platform.link().clear();
    rig.send("{\"command\":\"status\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    rig.now_ms += 250;
    return rig.last_on(events::Endpoint::Config);
}

}

TEST_CASE("product: the die sensor is read on a slow cadence and reaches the tablet") {
    constexpr ports::Capabilities kWithDie = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) |
        static_cast<uint32_t>(ports::Capability::DieTemperature));
    Rig rig{kWithDie};
    REQUIRE(rig.setup() == Status::Ok);
    platform::host::DieTemperature& die = rig.platform.die_temperature();
    die.hold(412);

    rig.run(rig.now_ms, rig.now_ms + 100);
    rig.now_ms += 150;
    CHECK(die.reads() == 1);
    CHECK(rig.product.state().power.die_valid);
    CHECK(rig.product.state().power.die_dc == 412);

    rig.run(rig.now_ms, rig.now_ms + 5000);
    rig.now_ms += 5050;
    CHECK(die.reads() == 1);

    rig.run(rig.now_ms, rig.now_ms + 6000);
    rig.now_ms += 6050;
    CHECK(die.reads() == 2);
    rig.run(rig.now_ms, rig.now_ms + 30000);
    rig.now_ms += 30050;
    CHECK(die.reads() <= 6);

    const int before = die.reads();
    die.refuse();
    rig.run(rig.now_ms, rig.now_ms + 10000);
    rig.now_ms += 10050;
    CHECK(die.reads() > before);
    CHECK(rig.product.state().power.die_valid);
    CHECK(rig.product.state().power.die_dc == 412);

    rig.run(rig.now_ms, rig.now_ms + common::PowerService::kDieStaleMs);
    rig.now_ms += common::PowerService::kDieStaleMs + 50;
    CHECK_FALSE(rig.product.state().power.die_valid);
    CHECK(status_of(rig).find("die_temperature_c") == std::string::npos);
}

TEST_CASE("product: a cable in the heat is named, counted and left counted") {
    constexpr ports::Capabilities kWithDie = static_cast<ports::Capabilities>(
        static_cast<uint32_t>(platform::host::Platform::kFullyFitted) |
        static_cast<uint32_t>(ports::Capability::DieTemperature));
    Rig rig{kWithDie};
    REQUIRE(rig.setup() == Status::Ok);
    platform::host::DieTemperature& die = rig.platform.die_temperature();
    die.hold(250);

    rig.run(rig.now_ms, rig.now_ms + 2000);
    rig.now_ms += 2050;
    CHECK(rig.state().power.charge == power::ChargeCondition::Unknown);
    CHECK(rig.product.power().charge_warnings() == 0);

    rig.platform.battery().external_power = true;
    rig.run(rig.now_ms, rig.now_ms + 2000);
    rig.now_ms += 2050;
    CHECK(rig.state().power.charge == power::ChargeCondition::Ok);
    CHECK(rig.product.power().charge_warnings() == 0);

    die.hold(724);
    rig.run(rig.now_ms, rig.now_ms + 15000);
    rig.now_ms += 15050;
    CHECK(rig.state().power.charge == power::ChargeCondition::TooHot);
    CHECK(rig.product.power().charge_warnings() == 1);

    rig.platform.battery().external_power = false;
    rig.run(rig.now_ms, rig.now_ms + 2000);
    rig.now_ms += 2050;
    CHECK(rig.state().power.charge == power::ChargeCondition::Unknown);
    CHECK(rig.product.power().charge_warnings() == 1);
}

TEST_CASE("product: a board with no die sensor publishes no temperature at all") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    CHECK_FALSE(ports::has(rig.product.capabilities(), ports::Capability::DieTemperature));

    rig.run(rig.now_ms, rig.now_ms + 30000);
    rig.now_ms += 30050;
    CHECK_FALSE(rig.product.state().power.die_valid);
    CHECK(status_of(rig).find("die_temperature_c") == std::string::npos);
}

TEST_CASE("product: the range gate's refusals leave the device over the link") {
    Rig rig;
    REQUIRE(rig.setup() == Status::Ok);
    rig.seconds(3, 0, 0);
    REQUIRE(rig.state().own.fix_valid);

    rig.platform.link().clear();
    rig.send("{\"command\":\"radio\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    rig.now_ms += 250;
    CHECK(rig.last_on(events::Endpoint::Config).find("\"range_refused\":0") != std::string::npos);

    model::AircraftObservation ghost{};
    ghost.address = 0x00ABCDEF;
    ghost.address_mapping_table = 5;
    ghost.position_valid = true;
    ghost.latitude_1e7 = rig.state().own.latitude_1e7 + 50000000;
    ghost.longitude_1e7 = rig.state().own.longitude_1e7;
    ghost.source = model::Source::AdslDirect;
    REQUIRE(rig.state().traffic.update(ghost, 0) < 0);
    REQUIRE(rig.state().traffic.implausible() == 1);

    rig.platform.link().clear();
    rig.send("{\"command\":\"radio\"}");
    rig.run(rig.now_ms, rig.now_ms + 200);
    CHECK(link_text(rig.platform.link().last().bytes).find("\"range_refused\":1") !=
          std::string::npos);
}

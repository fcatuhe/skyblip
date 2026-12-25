#include <initializer_list>

#include "core/power/station_charge.h"
#include "doctest/doctest.h"
#include "hardware/parts/axp2101/axp2101.h"
#include "hardware/parts/axp2101/model.h"

using namespace skyblip;

namespace {

constexpr int kSensors = 1;
constexpr int kSensorBus = 2;
constexpr int kRadio = 3;
constexpr int kGnss = 4;

struct Bench {
    ports::PowerReading read() {
        ports::PowerReading reading{};
        REQUIRE(charger.read(reading));
        return reading;
    }

    models::Axp2101 chip;
    parts::Axp2101 charger{chip};
};

}

TEST_CASE("axp2101: bring-up powers the sensors, the radio and the receiver at 3.3 V" *
          doctest::test_suite("main")) {
    Bench bench;

    REQUIRE(bench.charger.begin() == Status::Ok);

    for (int rail : {kSensors, kSensorBus, kRadio, kGnss}) {
        CAPTURE(rail);
        CHECK(bench.chip.aldo_on(rail));
        CHECK(bench.chip.aldo_mv(rail) == 3300);
    }
    CHECK(int(bench.chip.registers[0x92]) == 0x1C);
}

TEST_CASE("axp2101: a rail is set to its voltage before it is switched on") {
    Bench bench;

    REQUIRE(bench.charger.begin() == Status::Ok);

    for (int rail : {kSensors, kSensorBus, kRadio, kGnss}) {
        CAPTURE(rail);
        CHECK(bench.chip.aldo_switched_on_at_mv(rail) == 3300);
    }
}

TEST_CASE("axp2101: the rails the driver does not name are left as the chip was fused") {
    Bench bench;
    constexpr uint8_t kOtherLdos = 0xF0;
    bench.chip.registers[0x90] = kOtherLdos;

    REQUIRE(bench.charger.begin() == Status::Ok);
    REQUIRE(bench.charger.disable_rail(parts::Axp2101::Rail::Radio));

    CHECK((bench.chip.registers[0x90] & kOtherLdos) == kOtherLdos);
}

TEST_CASE("axp2101: each rail switches off and on without moving the others") {
    using Rail = parts::Axp2101::Rail;
    struct Switched {
        Rail rail;
        int aldo;
    };
    for (const Switched& switched : {Switched{Rail::Sensors, kSensors},
                                     Switched{Rail::Radio, kRadio}, Switched{Rail::Gnss, kGnss}}) {
        CAPTURE(switched.aldo);
        Bench bench;
        REQUIRE(bench.charger.begin() == Status::Ok);

        REQUIRE(bench.charger.disable_rail(switched.rail));
        for (int aldo : {kSensors, kSensorBus, kRadio, kGnss})
            CHECK(bench.chip.aldo_on(aldo) == (aldo != switched.aldo));

        REQUIRE(bench.charger.enable_rail(switched.rail));
        CHECK(bench.chip.aldo_on(switched.aldo));
    }
}

TEST_CASE("axp2101: the cell is charged to 4.0 V at 500 mA and cut off at 3.0 V" *
          doctest::test_suite("main")) {
    Bench bench;

    REQUIRE(bench.charger.begin() == Status::Ok);

    CHECK(bench.chip.charge_target_mv() == power::kStationChargeTargetMv);
    CHECK(bench.chip.charge_current_ma() == power::kStationChargeCurrentMa);
    CHECK(bench.chip.power_off_mv() == power::kHardwarePowerOffMv);
    CHECK(int(bench.chip.registers[0x64]) == 0x01);
    CHECK(int(bench.chip.registers[0x62]) == 0x0B);
}

TEST_CASE("axp2101: every target and current the part has a code for is set as asked") {
    for (uint16_t target_mv : {uint16_t{4000}, uint16_t{4100}, uint16_t{4200}}) {
        for (uint16_t current_ma : {uint16_t{25}, uint16_t{200}, uint16_t{300}, uint16_t{1000}}) {
            CAPTURE(target_mv);
            CAPTURE(current_ma);
            models::Axp2101 chip;
            parts::Axp2101 charger{chip, {target_mv, current_ma, 3300}};

            REQUIRE(charger.begin() == Status::Ok);
            CHECK(chip.charge_target_mv() == target_mv);
            CHECK(chip.charge_current_ma() == current_ma);
            CHECK(chip.power_off_mv() == 3300);
        }
    }
}

TEST_CASE("axp2101: settings the cell or the part cannot take are refused with charging off") {
    using Config = parts::Axp2101::Config;
    for (const Config& config :
         {Config{4350, 500, 3000}, Config{4400, 500, 3000}, Config{4050, 500, 3000},
          Config{4000, 0, 3000}, Config{4000, 1024, 3000}, Config{4000, 1100, 3000},
          Config{4000, 110, 3000}, Config{4000, 250, 3000}, Config{4000, 500, 2500},
          Config{4000, 500, 3400}, Config{4000, 500, 3050}}) {
        CAPTURE(config.charge_target_mv);
        CAPTURE(config.charge_current_ma);
        CAPTURE(config.power_off_mv);
        models::Axp2101 chip;
        parts::Axp2101 charger{chip, config};

        CHECK(charger.begin() == Status::OutOfRange);
        CHECK_FALSE(chip.charge_enabled());
        CHECK_FALSE(charger.set_charge_enabled(true));
    }
}

TEST_CASE("axp2101: the unwired thermistor pin does not hold the charger off") {
    Bench bench;
    REQUIRE(bench.chip.ts_pin_gates_charger());

    REQUIRE(bench.charger.begin() == Status::Ok);

    CHECK_FALSE(bench.chip.ts_pin_gates_charger());
    CHECK_FALSE(bench.chip.ts_pin_driven());
    CHECK_FALSE(bench.chip.ts_pin_measured());
}

TEST_CASE("axp2101: nothing charges until the firmware allows it, and stops when it says so" *
          doctest::test_suite("main")) {
    Bench bench;
    bench.chip.vbus_present = true;
    REQUIRE(bench.chip.charge_enabled());

    REQUIRE(bench.charger.begin() == Status::Ok);
    CHECK_FALSE(bench.charger.charging_enabled());
    CHECK_FALSE(bench.read().charging);

    REQUIRE(bench.charger.set_charge_enabled(true));
    CHECK(bench.charger.charging_enabled());
    CHECK(bench.read().charging);

    REQUIRE(bench.charger.set_charge_enabled(false));
    CHECK_FALSE(bench.charger.charging_enabled());
    CHECK_FALSE(bench.read().charging);
    CHECK(bench.chip.gauge_enabled());
}

TEST_CASE("axp2101: a stop the bus lost is reported, and still reads as charging") {
    Bench bench;
    bench.chip.vbus_present = true;
    REQUIRE(bench.charger.begin() == Status::Ok);
    REQUIRE(bench.charger.set_charge_enabled(true));

    bench.chip.refused_write = models::Axp2101::kRegisterModuleEnable;
    CHECK_FALSE(bench.charger.set_charge_enabled(false));
    CHECK(bench.charger.charging_enabled());

    bench.chip.refused_write = models::Axp2101::kNoRegister;
    REQUIRE(bench.charger.set_charge_enabled(false));
    CHECK_FALSE(bench.chip.charge_enabled());
}

TEST_CASE("axp2101: a charge bit the part set by itself is seen by the next read") {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);
    bench.chip.registers[models::Axp2101::kRegisterModuleEnable] |= 1 << 1;

    bench.read();

    CHECK(bench.charger.charging_enabled());
}

TEST_CASE("axp2101: the cable, the cell's voltage and its charge are read" *
          doctest::test_suite("main")) {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);

    for (uint16_t mv : {uint16_t{2999}, uint16_t{3839}, uint16_t{3840}, uint16_t{4200}}) {
        bench.chip.battery_mv = mv;
        CHECK(bench.read().battery_mv == mv);
    }

    bench.chip.battery_percent = 73;
    const ports::PowerReading on_battery = bench.read();
    CHECK(on_battery.valid);
    CHECK_FALSE(on_battery.external_power);
    CHECK_FALSE(on_battery.charging);
    CHECK(on_battery.soc_valid);
    CHECK(on_battery.soc_percent == 73);

    bench.chip.vbus_present = true;
    CHECK(bench.read().external_power);
}

TEST_CASE("axp2101: the debug bits above the voltage are not read as millivolts") {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);
    bench.chip.battery_mv = 0x3FFF;

    CHECK(bench.read().battery_mv == 0x3FFF);
}

TEST_CASE("axp2101: an empty holder has no voltage and no state of charge") {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);
    bench.chip.vbus_present = true;
    bench.chip.battery_present = false;

    const ports::PowerReading reading = bench.read();

    CHECK(reading.valid);
    CHECK(reading.external_power);
    CHECK_FALSE(reading.soc_valid);
    CHECK(reading.battery_mv == 0);
}

TEST_CASE("axp2101: a state of charge above 100 percent is not one") {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);

    bench.chip.battery_percent = 100;
    CHECK(bench.read().soc_valid);

    bench.chip.battery_percent = 101;
    CHECK_FALSE(bench.read().soc_valid);
    CHECK(bench.read().soc_percent == 0);
}

TEST_CASE("axp2101: a power-off takes every rail down" * doctest::test_suite("main")) {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);

    REQUIRE(bench.charger.power_off());

    CHECK(bench.chip.powered_off());
    for (int rail : {kSensors, kSensorBus, kRadio, kGnss}) CHECK_FALSE(bench.chip.aldo_on(rail));
}

TEST_CASE("axp2101: a chip that names itself otherwise is refused and never written to") {
    Bench bench;
    bench.chip.registers[models::Axp2101::kRegisterChipId] = 0x47;

    CHECK(bench.charger.begin() == Status::Mismatch);
    CHECK(bench.chip.writes == 0);
    CHECK_FALSE(bench.charger.power_off());
}

TEST_CASE("axp2101: another revision of the same chip is still the chip") {
    Bench bench;
    bench.chip.registers[models::Axp2101::kRegisterChipId] = 0x7A;

    CHECK(bench.charger.begin() == Status::Ok);
}

TEST_CASE("axp2101: a part that does not answer is down, and reads as nothing") {
    Bench bench;
    bench.chip.answers = false;

    CHECK(bench.charger.begin() == Status::Down);
    ports::PowerReading reading{true, true, true, true, 3800, 60};
    CHECK_FALSE(bench.charger.read(reading));
    CHECK_FALSE(reading.valid);
    CHECK_FALSE(reading.external_power);
    CHECK_FALSE(reading.soc_valid);
    CHECK_FALSE(bench.charger.set_charge_enabled(true));
    CHECK_FALSE(bench.charger.enable_rail(parts::Axp2101::Rail::Radio));
    CHECK_FALSE(bench.charger.power_off());

    bench.chip.answers = true;
    CHECK(bench.charger.begin() == Status::Ok);
}

TEST_CASE("axp2101: a write lost anywhere in bring-up leaves the part down and not charging") {
    for (int lost : {0x50, 0x30, 0x64, 0x62, 0x24, 0x93, 0x92, 0x94, 0x95, 0x90}) {
        CAPTURE(lost);
        Bench bench;
        bench.chip.refused_write = lost;

        CHECK(bench.charger.begin() == Status::Down);
        CHECK_FALSE(bench.chip.charge_enabled());
        CHECK_FALSE(bench.charger.set_charge_enabled(true));
    }
}

TEST_CASE("axp2101: a register that cannot be read back is not written blind") {
    Bench bench;
    REQUIRE(bench.charger.begin() == Status::Ok);
    const int writes = bench.chip.writes;

    bench.chip.refused_read = models::Axp2101::kRegisterModuleEnable;
    CHECK_FALSE(bench.charger.set_charge_enabled(true));
    bench.chip.refused_read = models::Axp2101::kRegisterCommonConfig;
    CHECK_FALSE(bench.charger.power_off());

    CHECK(bench.chip.writes == writes);
}

TEST_CASE("axp2101: one register lost makes the whole reading invalid") {
    for (int lost : {0x00, 0x18, 0x34, 0xA4}) {
        CAPTURE(lost);
        Bench bench;
        REQUIRE(bench.charger.begin() == Status::Ok);
        bench.chip.refused_read = lost;

        ports::PowerReading reading{};
        CHECK_FALSE(bench.charger.read(reading));
        CHECK_FALSE(reading.valid);
        CHECK(reading.battery_mv == 0);
    }
}

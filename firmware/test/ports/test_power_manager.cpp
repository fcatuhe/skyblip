#include "core/power/station_charge.h"
#include "doctest/doctest.h"
#include "hardware/parts/axp2101/axp2101.h"
#include "hardware/parts/axp2101/model.h"
#include "hardware/platform/host/power_manager.h"

using namespace skyblip;

namespace {

void charges_only_when_allowed(ports::PowerManager& manager) {
    ports::PowerReading reading{};
    CHECK_FALSE(manager.read(reading));
    CHECK_FALSE(reading.valid);
    CHECK_FALSE(manager.set_charge_enabled(true));

    REQUIRE(manager.begin() == Status::Ok);
    CHECK_FALSE(manager.charging_enabled());
    REQUIRE(manager.read(reading));
    CHECK(reading.external_power);
    CHECK_FALSE(reading.charging);

    power::StationChargeGate gate;
    gate.apply({101325000, 0, 200, true});
    REQUIRE(manager.set_charge_enabled(gate.decide(reading.external_power, 0).allow_charge));
    REQUIRE(manager.read(reading));
    CHECK(reading.charging);
    CHECK(reading.battery_mv == 3800);
    CHECK(reading.soc_valid);
    CHECK(reading.soc_percent == 60);

    gate.apply({101325000, 0, 460, true});
    REQUIRE(manager.set_charge_enabled(gate.decide(reading.external_power, 0).allow_charge));
    REQUIRE(manager.read(reading));
    CHECK_FALSE(reading.charging);

    REQUIRE(manager.power_off());
    CHECK_FALSE(manager.read(reading));
}

}

TEST_CASE("power manager: the host's stands in for the part's, step for step") {
    platform::host::PowerManager host;
    host.external_power = true;
    charges_only_when_allowed(host);
    CHECK(host.powered_off());

    models::Axp2101 chip;
    chip.vbus_present = true;
    parts::Axp2101 charger{chip};
    charges_only_when_allowed(charger);
    CHECK(chip.powered_off());
}

TEST_CASE("power manager: a host part that stops answering refuses every call") {
    platform::host::PowerManager host;
    REQUIRE(host.begin() == Status::Ok);
    host.answers = false;

    ports::PowerReading reading{};
    CHECK_FALSE(host.read(reading));
    CHECK_FALSE(host.set_charge_enabled(true));
    CHECK_FALSE(host.power_off());
    CHECK(host.begin() == Status::Down);
}

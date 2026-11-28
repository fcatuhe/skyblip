#include "core/power/charging.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

TEST_CASE("charge: a cable in the cold and a cable in the sun are both named" *
          doctest::test_suite("main")) {
    CHECK(charge_condition(true, true, 200) == ChargeCondition::Ok);
    CHECK(charge_condition(true, true, -100) == ChargeCondition::TooCold);
    CHECK(charge_condition(true, true, 724) == ChargeCondition::TooHot);

    CHECK(charge_condition(true, true, kChargeColdFloorDeciCelsius) == ChargeCondition::Ok);
    CHECK(charge_condition(true, true, kChargeColdFloorDeciCelsius - 1) ==
          ChargeCondition::TooCold);
    CHECK(charge_condition(true, true, kChargeHotCeilingDeciCelsius) == ChargeCondition::Ok);
    CHECK(charge_condition(true, true, kChargeHotCeilingDeciCelsius + 1) ==
          ChargeCondition::TooHot);
}

TEST_CASE("charge: the cold limit is a die reading, not an ambient one") {
    CHECK(kChargeColdFloorDeciCelsius >= 50);
    CHECK(charge_condition(true, true, 40) == ChargeCondition::TooCold);
}

TEST_CASE("charge: nothing is claimed about a cell nobody is charging or measuring") {
    CHECK(charge_condition(false, true, 900) == ChargeCondition::Unknown);
    CHECK(charge_condition(false, true, -400) == ChargeCondition::Unknown);
    CHECK(charge_condition(true, false, 900) == ChargeCondition::Unknown);
    CHECK(charge_condition(false, false, 0) == ChargeCondition::Unknown);
}

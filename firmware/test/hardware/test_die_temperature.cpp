#include <cstdint>

#include "doctest/doctest.h"
#include "ports/die_temperature.h"

using namespace skyblip;

TEST_CASE("die temperature: an absent sensor answers nothing and spoils nothing") {
    ports::DieTemperature absent;

    int16_t die_dc = 1234;
    CHECK_FALSE(absent.read(die_dc));
    CHECK(die_dc == 1234);

    int16_t fresh = 0;
    CHECK_FALSE(absent.read(fresh));
    CHECK(fresh == 0);
}

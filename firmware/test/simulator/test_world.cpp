#include "doctest/doctest.h"
#include "simulator/world/world.h"

using namespace skyblip;

TEST_CASE("world: the ISA temperature falls 6.5 C every kilometre from 15 C at the sea") {
    CHECK(simulator::isa_temperature_dc(0) == flight::kIsaSeaLevelDeciCelsius);
    CHECK(simulator::isa_temperature_dc(1000000) == 85);
    CHECK(simulator::isa_temperature_dc(3000000) == -45);
    CHECK(simulator::isa_temperature_dc(-500000) == 183);
}

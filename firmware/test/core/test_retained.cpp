// The byte GPREGRET2 keeps through SYSTEM OFF and a reset, and what a stranger's byte reads as.
#include "core/power/retained.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::power;

TEST_CASE("retained: every value a unit keeps reads back as it was written") {
    for (const CellOnGlass glass : {CellOnGlass::None, CellOnGlass::Low, CellOnGlass::Flat})
        for (const bool flat : {false, true})
            for (const Underway underway :
                 {Underway::Running, Underway::SwitchingOff, Underway::Charging}) {
                const Retained written{glass, flat, underway};
                const Retained read = decode(encode(written));
                CHECK(read.cell_on_glass == glass);
                CHECK(read.went_dark_flat == flat);
                CHECK(read.underway == underway);
            }
}

// A power-on clears the register, so a unit with nothing to keep must read the same as a new one.
TEST_CASE("retained: nothing kept is a cleared register") {
    CHECK(encode(Retained{}) == 0);
    const Retained cleared = decode(0);
    CHECK(cleared.cell_on_glass == CellOnGlass::None);
    CHECK_FALSE(cleared.went_dark_flat);
    CHECK(cleared.underway == Underway::Running);
}

// The images before the Underway bits kept their glass bits under the magic 0xa8.
TEST_CASE("retained: a byte under another magic reads as nothing kept") {
    for (const uint8_t byte : {uint8_t{0xa9}, uint8_t{0xab}, uint8_t{0xaf}, uint8_t{0xff}}) {
        CAPTURE(int(byte));
        const Retained read = decode(byte);
        CHECK(read.cell_on_glass == CellOnGlass::None);
        CHECK_FALSE(read.went_dark_flat);
        CHECK(read.underway == Underway::Running);
    }
}

#include "boards/lilygo/t_echo_plus/pack.h"
#include "boards/seeed/meshtracker_x1/pack.h"
#include "doctest/doctest.h"

using namespace skyblip;

TEST_CASE("pack: every pack warns low near a fifth of its charge and critical near a tenth" *
          doctest::test_suite("main")) {
    const struct {
        const char* name;
        const power::Pack& pack;
    } packs[] = {{"T-Echo", boards::t_echo_plus::kTEchoPack},
                 {"T-Echo Plus", boards::t_echo_plus::kTEchoPlusPack},
                 {"MeshTracker X1", boards::meshtracker_x1::kPack}};
    for (const auto& fitted : packs) {
        CAPTURE(fitted.name);
        const int low = power::percent_from_mv(fitted.pack.curve, fitted.pack.ladder.low_mv);
        const int critical =
            power::percent_from_mv(fitted.pack.curve, fitted.pack.ladder.critical_mv);
        CHECK(low >= 18);
        CHECK(low <= 25);
        CHECK(critical >= 7);
        CHECK(critical <= 12);
        CHECK(power::percent_from_mv(fitted.pack.curve, power::kBootLockoutMv) > 0);
    }
}

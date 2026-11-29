#include <string>

#include "core/gnss/acquisition.h"
#include "core/gnss/validity.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::gnss;

namespace {

GnssSolution blind() { return GnssSolution{}; }

GnssSolution timed() {
    GnssSolution solution;
    solution.utc_valid = true;
    solution.utc_s = 1767225600;
    return solution;
}

GnssSolution fixed() {
    GnssSolution solution = timed();
    solution.fix_valid = true;
    return solution;
}

}

TEST_CASE("acquisition: a receiver that has said nothing is silent, not blind") {
    Acquisition acquisition;
    CHECK(acquisition.stage() == Stage::Silent);

    acquisition.tick(3000);
    CHECK(acquisition.stage() == Stage::Silent);
    CHECK(acquisition.stage_ms(3000) == 3000u);
}

TEST_CASE("acquisition: sentences with no date are a receiver that is blind") {
    Acquisition acquisition;
    acquisition.observe(blind(), 1000);
    CHECK(acquisition.stage() == Stage::Blind);
    CHECK(acquisition.stage_ms(4000) == 3000u);

    acquisition.observe(blind(), 2000);
    acquisition.tick(2000);
    CHECK(acquisition.stage() == Stage::Blind);
    CHECK(acquisition.stage_ms(4000) == 3000u);
}

TEST_CASE("acquisition: a decoded date is a satellite read, and outranks the blind rung" *
          doctest::test_suite("main")) {
    Acquisition acquisition;
    acquisition.observe(blind(), 1000);
    acquisition.observe(timed(), 2000);
    CHECK(acquisition.stage() == Stage::Solving);
    CHECK(acquisition.stage_ms(5000) == 3000u);

    acquisition.observe(fixed(), 6000);
    CHECK(acquisition.stage() == Stage::Fixed);
    CHECK(acquisition.stage_ms(6000) == 0u);
}

TEST_CASE("acquisition: a receiver that stops talking goes silent, whatever it last said") {
    Acquisition acquisition;
    acquisition.observe(fixed(), 1000);
    REQUIRE(acquisition.stage() == Stage::Fixed);

    acquisition.tick(1000 + kSentenceMaxAgeMs - 1);
    CHECK(acquisition.stage() == Stage::Fixed);

    acquisition.tick(1000 + kSentenceMaxAgeMs);
    CHECK(acquisition.stage() == Stage::Silent);
    CHECK(acquisition.stage_ms(1000 + kSentenceMaxAgeMs) == 0u);

    acquisition.observe(timed(), 9000);
    CHECK(acquisition.stage() == Stage::Solving);
}

TEST_CASE("acquisition: every rung has a word the row fits, and the fix has none") {
    CHECK(std::string(stage_name(Stage::Silent)) == "GPS OFF");
    CHECK(std::string(stage_name(Stage::Blind)) == "MOVE OUT");
    CHECK(std::string(stage_name(Stage::Solving)) == "FINDS FIX");
    CHECK(std::string(stage_name(Stage::Fixed)).empty());
    for (uint8_t i = 0; i <= static_cast<uint8_t>(Stage::Fixed); i++)
        CHECK(std::string(stage_name(static_cast<Stage>(i))).size() <= 9);
}

#include <cstring>
#include <string>

#include "doctest/doctest.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/settings_changes.h"
#include "simulator/world/prompt_glass.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"

using namespace skyblip;

namespace {

bool same(const go::Glass& a, const go::Glass& b) {
    return std::memcmp(a.data(), b.data(), go::Glass::kBytes) == 0;
}

go::Glass confirm(common::Pending pending, const char* detail, uint32_t seconds) {
    go::ConfirmSnapshot snapshot;
    snapshot.title = common::pending_title(pending);
    snapshot.detail = detail;
    snapshot.seconds_left = seconds;
    go::Glass glass;
    go::draw_confirm(glass, snapshot);
    return glass;
}

}

TEST_CASE("prompt glass: a set reads its changes against the unit's settings, as the Go does" *
          doctest::test_suite("main")) {
    go::Glass glass;
    REQUIRE(simulator::draw_prompt(
        glass, "set", "{\"command\":\"set\",\"callsign\":\"F-JXYZ\",\"units\":\"metric\"}",
        "{\"command\":\"set\",\"callsign\":\"F-JABC\",\"units\":\"nautical\"}", 27));
    CHECK(same(glass, confirm(common::Pending::Set, "CALLSIGN F-JXYZ\nUNITS METRIC", 27)));

    REQUIRE(simulator::draw_prompt(
        glass, "set", "{\"command\":\"set\",\"callsign\":\"F-JABC\",\"units\":\"metric\"}",
        "{\"command\":\"set\",\"callsign\":\"F-JABC\",\"units\":\"nautical\"}", 27));
    CHECK(same(glass, confirm(common::Pending::Set, "UNITS METRIC", 27)));
}

TEST_CASE("prompt glass: a paired plain Go's soft and loud read BRAVO SOFT and BRAVO LOUD") {
    go::Glass glass;
    const char* set = "{\"command\":\"set\",\"alarm\":\"soft\"}";
    const char* settings = "{\"command\":\"set\",\"alarm\":\"visual\"}";
    REQUIRE(simulator::draw_prompt(glass, "set", set, settings, 27, nullptr, 0,
                                   simulator::PromptUnit{false, true}));
    CHECK(same(glass, confirm(common::Pending::Set, "ALARM BRAVO SOFT", 27)));
    REQUIRE(simulator::draw_prompt(glass, "set", set, settings, 27));
    CHECK(same(glass, confirm(common::Pending::Set, "ALARM SOFT", 27)));
}

TEST_CASE("prompt glass: a dfu names the version the phone sends, as the Go does") {
    go::Glass glass;
    REQUIRE(simulator::draw_prompt(glass, "dfu", "0.2.0+15", "", 30));
    char detail[common::kPromptDetailBytes];
    ports::ImageVersion version;
    version.minor = 2;
    version.build = 15;
    common::format_dfu_detail(detail, sizeof(detail), version);
    CHECK(same(glass, confirm(common::Pending::Dfu, detail, 30)));
    CHECK(reads_heading(glass, "FIRMWARE", go::Heading::Interrupt));
}

TEST_CASE(
    "prompt glass: a capture names the profile asked and the flights it erases, as the Go does") {
    go::Glass glass;
    REQUIRE(simulator::draw_prompt(glass, "capture", "power_run:3", "", 30));
    CHECK(
        same(glass, confirm(common::Pending::Capture, "START A POWER RUN, ERASES 3 FLIGHTS", 30)));
    REQUIRE(simulator::draw_prompt(glass, "capture", "stop:0", "", 30));
    CHECK(same(glass, confirm(common::Pending::Capture, "STOP THE CAPTURE", 30)));
    REQUIRE(simulator::draw_prompt(glass, "capture", "screen:2", "", 30));
    CHECK(same(glass, confirm(common::Pending::Capture,
                              "SCREEN FLICKERS FOR 2-3 MINUTES, KEEP IT STILL", 30)));
    CHECK_FALSE(simulator::draw_prompt(glass, "capture", "launch:3", "", 30));
    CHECK_FALSE(simulator::draw_prompt(glass, "capture", "full:many", "", 30));
}

TEST_CASE("prompt glass: a pair names the Bravo by the tag the page sends, as the Go does") {
    go::Glass glass;
    REQUIRE(simulator::draw_prompt(glass, "pair", "3F2A", "", 30));
    CHECK(same(glass, confirm(common::Pending::Pair, "PAIR WITH BRAVO 3F2A", 30)));
    CHECK(reads_heading(glass, "PAIR BRAVO", go::Heading::Interrupt));
    CHECK_FALSE(simulator::draw_prompt(glass, "pair", "3f2a", "", 30));
    CHECK_FALSE(simulator::draw_prompt(glass, "pair", "3F2", "", 30));
    CHECK_FALSE(simulator::draw_prompt(glass, "pair", "", "", 30));
}

TEST_CASE("prompt glass: every other prompt is the Go's title and detail for it") {
    const struct {
        const char* name;
        common::Pending pending;
    } prompts[] = {{"recovery", common::Pending::Recovery},
                   {"power_off", common::Pending::PowerOff},
                   {"erase_log", common::Pending::EraseLog},
                   {"gnss_cold_start", common::Pending::GnssColdStart},
                   {"register", common::Pending::Register},
                   {"capture", common::Pending::Capture}};
    for (const auto& prompt : prompts) {
        CAPTURE(prompt.name);
        go::Glass glass;
        REQUIRE(simulator::draw_prompt(glass, prompt.name, "", "", 12));
        CHECK(same(glass, confirm(prompt.pending, common::pending_detail(prompt.pending), 12)));
    }
}

TEST_CASE("prompt glass: a prompt the Go never raises, or a frame it cannot read, draws nothing") {
    go::Glass glass;
    CHECK_FALSE(simulator::draw_prompt(glass, "launch", "", "", 30));
    CHECK_FALSE(simulator::draw_prompt(glass, "dfu", "not a version", "", 30));
    CHECK_FALSE(simulator::draw_prompt(glass, "set", "{\"command\":\"set\"", "{}", 30));
}

TEST_CASE("prompt glass: the words a screen reader hears are the page's, keys last") {
    go::Glass glass;
    char words[simulator::kPromptWordsBytes];
    REQUIRE(simulator::draw_prompt(
        glass, "set", "{\"command\":\"set\",\"callsign\":\"F-JXYZ\",\"units\":\"metric\"}",
        "{\"command\":\"set\",\"callsign\":\"F-JABC\"}", 27, words, sizeof(words)));
    CHECK(std::string(words) ==
          "SETTINGS. CALLSIGN F-JXYZ, UNITS METRIC. CANCELS IN 27 S. PUSH TO ACCEPT. TOUCH THE "
          "PAD TO CANCEL.");

    REQUIRE(simulator::draw_prompt(glass, "power_off", "", "", 0, words, sizeof(words)));
    CHECK(std::string(words) ==
          "POWER OFF. STOP THE DEVICE. PUSH TO ACCEPT. TOUCH THE PAD TO CANCEL.");
}

TEST_CASE("prompt glass: an aircraft set reads the list Briefing passes, as the Go does" *
          doctest::test_suite("main")) {
    const char* settings =
        "{\"command\":\"config\",\"alarm\":\"loud\",\"aircraft_revision\":7,\"aircraft_in_use\":0,"
        "\"aircraft\":[{\"aircraft_type\":1,\"callsign\":\"D-EFLY\",\"aircraft_address\":3958150,"
        "\"flarm_id\":0},{\"aircraft_type\":4,\"callsign\":\"F-CABC\",\"aircraft_address\":0,"
        "\"flarm_id\":0}]}";
    go::Glass glass;
    char words[simulator::kPromptWordsBytes];
    REQUIRE(simulator::draw_prompt(
        glass, "set", "{\"command\":\"set\",\"use_aircraft\":1,\"aircraft_revision\":7}", settings,
        27, words, sizeof(words)));
    go::AircraftChange change;
    change.operation = go::AircraftOperation::Use;
    change.aircraft.aircraft_type = 4;
    std::strcpy(change.aircraft.callsign, "F-CABC");
    go::Glass expected;
    go::draw_aircraft_confirm(expected, change, false, 27);
    CHECK(same(glass, expected));
    CHECK(std::string(words).find("USE AIRCRAFT. F-CABC.") == 0);
}

TEST_CASE(
    "prompt glass: deleting the aircraft in use names the one used before it, as the Go does" *
    doctest::test_suite("main")) {
    const char* settings =
        "{\"command\":\"config\",\"aircraft_in_use\":1,\"aircraft_used_before\":2,"
        "\"aircraft\":[{\"aircraft_type\":1,\"callsign\":\"D-EFLY\",\"aircraft_address\":0,"
        "\"flarm_id\":0},{\"aircraft_type\":1,\"callsign\":\"F-CABC\",\"aircraft_address\":0,"
        "\"flarm_id\":0},{\"aircraft_type\":1,\"callsign\":\"D-1234\",\"aircraft_address\":0,"
        "\"flarm_id\":0}]}";
    go::Glass glass;
    char words[simulator::kPromptWordsBytes];
    REQUIRE(simulator::draw_prompt(
        glass, "set", "{\"command\":\"set\",\"delete_aircraft\":1,\"aircraft_revision\":7}",
        settings, 27, words, sizeof(words)));
    CHECK(std::string(words).find("DELETE AIRCRAFT. F-CABC, THEN D-1234.") == 0);
    CHECK(reads_in(glass, "D-1234", 0, 0, go::kGlassWidth, go::kKeyTop, go::kFrameScale));
}

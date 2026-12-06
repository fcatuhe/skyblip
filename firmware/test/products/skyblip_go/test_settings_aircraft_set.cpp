#include <cstring>
#include <optional>
#include <string>

#include "doctest/doctest.h"
#include "hardware/platform/host/link.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/aircraft_set.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/settings_changes.h"
#include "products/skyblip_go/settings.h"
#include "products/skyblip_go/settings_store.h"
#include "test/support/config_frame.h"
#include "test/support/frame_glass.h"
#include "test/support/glass_text.h"
#include "test/support/settings_link.h"

using namespace skyblip;
using namespace skyblip::go;

namespace {

Aircraft named(const char* callsign, uint32_t address) {
    Aircraft aircraft{};
    std::strncpy(aircraft.callsign, callsign, kCallsignBytes - 1);
    aircraft.aircraft_address = address;
    return aircraft;
}

Settings two_aircraft() {
    Settings settings = defaults();
    settings.flown() = named("D-EFLY", 0x3C0001);
    REQUIRE(add_aircraft(settings, named("F-JXYZ", 0x3C0002), false) == Status::Ok);
    return settings;
}

std::string quoted(const Settings& settings) {
    return "\"aircraft_revision\":" + std::to_string(aircraft_revision(settings));
}

Status patch(Settings& settings, const std::string& body,
             std::optional<uint32_t> own_transponder = std::nullopt) {
    return apply_patch(settings, ("{" + body + "}").c_str(), own_transponder);
}

struct Linked {
    platform::host::Link link;
    Settings settings = two_aircraft();
    SettingsStore store{settings, kTestActivation, kNoOwnTransponder, kNothingAboard};
    common::ConfigService config{link, store};

    Linked() {
        link.raise_link(1);
        config.set_flight_state(flight::FlightState::Ground);
    }

    uint32_t now_ms{0};

    void outwait() {
        now_ms += common::kPromptCeilingMs;
        config.tick(now_ms);
    }

    std::string say(const std::string& json) {
        config.on_rx(config_frame(json.c_str()));
        return link_text(link.last().bytes);
    }
};

}

TEST_CASE("aircraft set: today's set without a revision edits the aircraft in use" *
          doctest::test_suite("main")) {
    Settings settings = two_aircraft();
    use_aircraft(settings, 1);
    CHECK(patch(settings, "\"callsign\":\"F-JABC\",\"alarm\":\"soft\"") == Status::Ok);
    CHECK(std::string(settings.aircraft[1].callsign) == "F-JABC");
    CHECK(std::string(settings.aircraft[0].callsign) == "D-EFLY");
    CHECK(settings.alarm == Alarm::Soft);
}

TEST_CASE("aircraft set: edit names an aircraft by index, the one in use or not") {
    Settings settings = two_aircraft();
    CHECK(patch(settings, quoted(settings) + ",\"edit_aircraft\":1,\"flarm_id\":14488116") ==
          Status::Ok);
    CHECK(settings.aircraft[1].flarm_id == 0xDD1234u);
    CHECK(settings.in_use() == 0);
}

TEST_CASE("aircraft set: a revision the list no longer has is refused, and changes nothing" *
          doctest::test_suite("main")) {
    Settings settings = two_aircraft();
    const std::string read = quoted(settings);
    use_aircraft(settings, 1);
    const Settings before = settings;
    CHECK(patch(settings, read + ",\"edit_aircraft\":0,\"callsign\":\"OOPS\"") == Status::Stale);
    CHECK(patch(settings, read + ",\"callsign\":\"OOPS\"") == Status::Stale);
    CHECK(settings == before);
}

TEST_CASE("aircraft set: every operation must quote the revision it was read at") {
    Settings settings = two_aircraft();
    CHECK(patch(settings, "\"use_aircraft\":1") == Status::Invalid);
    CHECK(patch(settings, "\"delete_aircraft\":1") == Status::Invalid);
    CHECK(patch(settings, "\"add_aircraft\":true") == Status::Invalid);
    CHECK(patch(settings, "\"edit_aircraft\":1,\"callsign\":\"X\"") == Status::Invalid);
    CHECK(settings.in_use() == 0);
}

TEST_CASE("aircraft set: one operation per set, alone, with no settings beside it") {
    Settings settings = two_aircraft();
    const std::string read = quoted(settings);
    CHECK(patch(settings, read + ",\"use_aircraft\":1,\"alarm\":\"off\"") == Status::Invalid);
    CHECK(patch(settings, read + ",\"use_aircraft\":1,\"delete_aircraft\":0") == Status::Invalid);
    CHECK(patch(settings, read + ",\"use_aircraft\":1,\"callsign\":\"X\"") == Status::Invalid);
    CHECK(patch(settings, read + ",\"delete_aircraft\":1,\"callsign\":\"X\"") == Status::Invalid);
    CHECK(patch(settings, read + ",\"add_aircraft\":true,\"use_aircraft\":0") == Status::Invalid);
    CHECK(settings == two_aircraft());
}

TEST_CASE("aircraft set: use and delete land on the aircraft the set names" *
          doctest::test_suite("main")) {
    Settings settings = two_aircraft();
    CHECK(patch(settings, quoted(settings) + ",\"use_aircraft\":1") == Status::Ok);
    CHECK(std::string(settings.flown().callsign) == "F-JXYZ");
    CHECK(patch(settings, quoted(settings) + ",\"use_aircraft\":2") == Status::OutOfRange);

    CHECK(patch(settings, quoted(settings) + ",\"delete_aircraft\":1") == Status::Ok);
    CHECK(settings.aircraft_count == 1);
    CHECK(std::string(settings.flown().callsign) == "D-EFLY");
    CHECK(patch(settings, quoted(settings) + ",\"delete_aircraft\":0") == Status::OutOfRange);
}

TEST_CASE("aircraft set: add keeps the aircraft in use, and add and use switches to the new one") {
    Settings settings = two_aircraft();
    CHECK(patch(settings, quoted(settings) + ",\"add_aircraft\":true,\"callsign\":\"N12345\"") ==
          Status::Ok);
    CHECK(settings.aircraft_count == 3);
    CHECK(settings.in_use() == 0);
    CHECK(settings.aircraft[2].aircraft_type == kAircraftTypeLight);

    CHECK(patch(settings, quoted(settings) +
                              ",\"add_aircraft\":true,\"use_aircraft\":3,\"aircraft_address\":"
                              "3958150") == Status::Ok);
    CHECK(settings.in_use() == 3);
    CHECK(settings.flown().aircraft_address == 0x3C6586u);
}

TEST_CASE("aircraft set: an ADS-B address another aircraft has is refused, a FLARM ID is not") {
    Settings settings = two_aircraft();
    CHECK(patch(settings, quoted(settings) + ",\"edit_aircraft\":1,\"aircraft_address\":3932161") ==
          Status::Duplicate);
    CHECK(
        patch(settings, quoted(settings) + ",\"add_aircraft\":true,\"aircraft_address\":3932161") ==
        Status::Duplicate);
    CHECK(patch(settings, "\"flarm_id\":14488116") == Status::Ok);
    CHECK(patch(settings, quoted(settings) + ",\"edit_aircraft\":1,\"flarm_id\":14488116") ==
          Status::Ok);
}

TEST_CASE("aircraft set: what is heard bars only the aircraft that will be in use" *
          doctest::test_suite("main")) {
    constexpr uint32_t kHeard = 0x3C0001;
    Settings settings = two_aircraft();
    CHECK(patch(settings, "\"aircraft_address\":3958150", kHeard) == Status::Conflict);
    CHECK(patch(settings, quoted(settings) + ",\"edit_aircraft\":1,\"aircraft_address\":3958150",
                kHeard) == Status::Ok);
    CHECK(patch(settings, quoted(settings) + ",\"add_aircraft\":true,\"aircraft_address\":3958151",
                kHeard) == Status::Ok);
    CHECK(patch(settings,
                quoted(settings) +
                    ",\"add_aircraft\":true,\"use_aircraft\":3,\"aircraft_address\":3958152",
                kHeard) == Status::Conflict);
}

TEST_CASE("aircraft set: a ninth aircraft is refused as full over the link" *
          doctest::test_suite("main")) {
    Linked linked;
    for (uint32_t i = 2; i < kAircraftCeiling; i++)
        REQUIRE(add_aircraft(linked.settings, named("", 0x3C0010 + i), false) == Status::Ok);
    const std::string reply =
        linked.say("{\"command\":\"set\"," + quoted(linked.settings) + ",\"add_aircraft\":true}");
    CHECK(reply.find("\"reason\":\"aircraft_full\"") != std::string::npos);
}

TEST_CASE("aircraft set: the link names a stale revision and a taken address for Briefing") {
    Linked linked;
    const std::string read = quoted(linked.settings);
    use_aircraft(linked.settings, 1);
    CHECK(linked.say("{\"command\":\"set\"," + read + ",\"use_aircraft\":0}")
              .find("\"reason\":\"aircraft_changed\"") != std::string::npos);
    CHECK(linked
              .say("{\"command\":\"set\"," + quoted(linked.settings) +
                   ",\"edit_aircraft\":0,\"aircraft_address\":3932162}")
              .find("\"reason\":\"aircraft_taken\"") != std::string::npos);
    CHECK(linked.config.pending() == common::Pending::None);
}

TEST_CASE("aircraft set: the revision is checked again when the pilot accepts" *
          doctest::test_suite("main")) {
    Linked linked;
    linked.say("{\"command\":\"set\"," + quoted(linked.settings) + ",\"use_aircraft\":1}");
    REQUIRE(linked.config.pending() == common::Pending::Set);
    use_aircraft(linked.settings, 1);
    use_aircraft(linked.settings, 0);
    linked.settings.aircraft[1].flarm_id = 0xDD0001;
    linked.config.confirm();
    CHECK(link_text(linked.link.last().bytes).find("\"reason\":\"aircraft_changed\"") !=
          std::string::npos);
    CHECK(linked.settings.in_use() == 0);
}

TEST_CASE(
    "aircraft set: the config reply carries the list's count, the one in use and the revision" *
    doctest::test_suite("main")) {
    Linked linked;
    use_aircraft(linked.settings, 1);
    const std::string reply = linked.say("{\"command\":\"get\"}");
    CHECK(reply.find("\"callsign\":\"F-JXYZ\"") != std::string::npos);
    CHECK(reply.find("\"aircraft_count\":2,\"aircraft_in_use\":1,\"aircraft_revision\":" +
                     std::to_string(aircraft_revision(linked.settings)) +
                     ",\"aircraft_used_before\":0}") != std::string::npos);
}

TEST_CASE("aircraft set: the list reads one aircraft per index, and past the end only its size" *
          doctest::test_suite("main")) {
    Linked linked;
    const std::string revision = std::to_string(aircraft_revision(linked.settings));
    CHECK(linked.say("{\"command\":\"aircraft_list\",\"index\":1}") ==
          "{\"command\":\"aircraft\",\"index\":1,\"aircraft_count\":2,\"aircraft_revision\":" +
              revision +
              ",\"aircraft_type\":1,\"callsign\":\"F-JXYZ\",\"aircraft_address\":3932162,"
              "\"flarm_id\":0}");
    CHECK(linked.say("{\"command\":\"aircraft_list\",\"index\":2}") ==
          "{\"command\":\"aircraft\",\"index\":2,\"aircraft_count\":2,\"aircraft_revision\":" +
              revision + "}");
}

TEST_CASE("aircraft set: the prompt names the operation and the aircraft it lands on" *
          doctest::test_suite("main")) {
    Linked linked;
    linked.say("{\"command\":\"set\"," + quoted(linked.settings) + ",\"use_aircraft\":1}");
    CHECK(std::string(linked.config.prompt_detail()) == "USE AIRCRAFT\nF-JXYZ");
    linked.outwait();
    linked.say("{\"command\":\"set\"," + quoted(linked.settings) + ",\"delete_aircraft\":1}");
    CHECK(std::string(linked.config.prompt_detail()) == "DELETE AIRCRAFT\nF-JXYZ");
    linked.outwait();
    linked.say("{\"command\":\"set\"," + quoted(linked.settings) +
               ",\"add_aircraft\":true,\"use_aircraft\":2,\"callsign\":\"N12345\"}");
    CHECK(std::string(linked.config.prompt_detail()) == "NEW AIRCRAFT\nN12345\nIN USE");
}

TEST_CASE("aircraft set: deleting the aircraft in use names the one that goes into use" *
          doctest::test_suite("main")) {
    Linked linked;
    use_aircraft(linked.settings, 1);
    linked.say("{\"command\":\"set\"," + quoted(linked.settings) + ",\"delete_aircraft\":1}");
    CHECK(std::string(linked.config.prompt_detail()) == "DELETE AIRCRAFT\nF-JXYZ\nTHEN D-EFLY");

    const std::optional<AircraftChange> change =
        aircraft_change(linked.settings, linked.config.pending_set());
    REQUIRE(change.has_value());
    Glass glass;
    draw_aircraft_confirm(glass, *change, false, 30);
    CHECK(reads_in(glass, kThenInUseText, 0, 0, kGlassWidth, kKeyTop, kFrameScale));
    CHECK(reads_in(glass, "D-EFLY", 0, 0, kGlassWidth, kKeyTop, kFrameScale));
}

TEST_CASE("aircraft set: a list changed on the Go is pushed in a status, other statuses omit it" *
          doctest::test_suite("main")) {
    Linked linked;
    linked.config.tick(5);
    const size_t unread = linked.link.sent.size();
    use_aircraft(linked.settings, 1);
    linked.config.tick(10);
    CHECK(linked.link.sent.size() == unread);

    linked.say("{\"command\":\"get\"}");
    const size_t read = linked.link.sent.size();
    use_aircraft(linked.settings, 0);
    linked.config.tick(20);
    REQUIRE(linked.link.sent.size() == read + 1);
    CHECK(link_text(linked.link.last().bytes)
              .find(",\"aircraft_revision\":" + std::to_string(aircraft_revision(linked.settings)) +
                    "}") != std::string::npos);

    linked.config.tick(30);
    CHECK(linked.link.sent.size() == read + 1);
    linked.config.set_bravo_state(comms::BravoState::Waiting);
    REQUIRE(linked.link.sent.size() == read + 2);
    CHECK(link_text(linked.link.last().bytes).find("aircraft_revision") == std::string::npos);
}

TEST_CASE(
    "aircraft set: the config reply names the aircraft a delete of the one in use would use") {
    Linked linked;
    REQUIRE(add_aircraft(linked.settings, named("D-1234", 0x3C0003), false) == Status::Ok);
    use_aircraft(linked.settings, 2);
    use_aircraft(linked.settings, 1);
    CHECK(linked.say("{\"command\":\"get\"}").find("\"aircraft_used_before\":2}") !=
          std::string::npos);

    Linked alone;
    REQUIRE(delete_aircraft(alone.settings, 1) == Status::Ok);
    CHECK(alone.say("{\"command\":\"get\"}").find("aircraft_used_before") == std::string::npos);
}

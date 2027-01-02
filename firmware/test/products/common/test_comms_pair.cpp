#include <string>

#include "core/comms/link_registry.h"
#include "doctest/doctest.h"
#include "test/support/identity_desk.h"
#include "test/support/trust_browser.h"

using namespace skyblip;

namespace {

const crypto::Ed25519::Seed kBrowserSeed{0x42, 31};
const identity::Nonce kNonce{8, 6, 7, 5};
constexpr uint16_t kBravoTag = 0x3F2A;

struct Desk : IdentityDesk {
    explicit Desk(common::PairingSide side) {
        config.serve_pairing(side);
        config.set_flight_state(flight::FlightState::Ground);
    }

    std::string pair(uint32_t tag) {
        return say("{\"command\":\"pair\",\"tag\":" + std::to_string(tag) + "}");
    }

    void trust() {
        const crypto::Ed25519::PublicKey key = crypto::Ed25519::public_key_of(kBrowserSeed);
        config.trusted_browsers().store(key, "Chrome on Android");
        random.queue(kNonce);
        say("{\"command\":\"browser_challenge\"}");
        REQUIRE(say(trust_browser(kBrowserSeed, kNonce)) ==
                config_acknowledgement(true, "trusted"));
    }
};

}

TEST_CASE("pair: a trusted browser starts the Go's pairing at once, and hands it the tag once") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    CHECK(desk.pair(kBravoTag) == config_acknowledgement(true, "pair"));
    CHECK(desk.config.pending() == common::Pending::None);
    CHECK(desk.config.take_pair_request() == kBravoTag);
    CHECK_FALSE(desk.config.take_pair_request());
}

TEST_CASE("pair: an untrusted browser's pair asks on the Go's glass, and the press trusts it" *
          doctest::test_suite("main")) {
    Desk desk(common::PairingSide::Go);
    desk.random.queue(kNonce);
    desk.say("{\"command\":\"browser_challenge\"}");
    REQUIRE(desk.say(trust_browser(kBrowserSeed, kNonce)) ==
            config_acknowledgement(false, "untrusted"));

    CHECK(desk.pair(kBravoTag) ==
          "{\"command\":\"acknowledgement\",\"acknowledge\":false,\"pending\":true,"
          "\"reason\":\"confirm_pair\"}");
    CHECK(desk.config.pending() == common::Pending::Pair);
    CHECK(std::string(common::pending_title(common::Pending::Pair)) == "PAIR BRAVO");
    CHECK(std::string(desk.config.prompt_detail()) == "PAIR WITH BRAVO 3F2A");
    CHECK(desk.config.prompt_trusts_browser());
    CHECK_FALSE(desk.config.take_pair_request());

    desk.config.confirm();
    CHECK(link_text(desk.link.last().bytes) == config_acknowledgement(true, "pair"));
    CHECK(desk.config.take_pair_request() == kBravoTag);
    CHECK(desk.config.trusted_browsers().count() == 1);
    CHECK(desk.config.browsers_dirty());
}

TEST_CASE("pair: a press refused, a take-off or thirty seconds start no pairing") {
    Desk desk(common::PairingSide::Go);
    desk.pair(kBravoTag);
    desk.config.cancel();
    CHECK_FALSE(desk.config.take_pair_request());
    CHECK(desk.pair(kBravoTag) == config_acknowledgement(false, "refused_on_device"));

    Desk flying(common::PairingSide::Go);
    flying.pair(kBravoTag);
    flying.config.set_flight_state(flight::FlightState::Airborne);
    CHECK(link_text(flying.link.last_to(1)) == config_acknowledgement(false, "in_flight"));
    CHECK(flying.config.pending() == common::Pending::None);

    Desk waiting(common::PairingSide::Go);
    waiting.pair(kBravoTag);
    waiting.config.tick(common::kPromptCeilingMs);
    CHECK(link_text(waiting.link.last().bytes) == config_acknowledgement(false, "expired"));
    CHECK_FALSE(waiting.config.take_pair_request());
}

TEST_CASE("pair: refused in flight, invalid without a tag, out_of_range past 16 bits") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    CHECK(desk.say("{\"command\":\"pair\"}") == config_acknowledgement(false, "invalid"));
    CHECK(desk.pair(65536) == config_acknowledgement(false, "out_of_range"));
    desk.config.set_flight_state(flight::FlightState::Airborne);
    CHECK(desk.pair(kBravoTag) == config_acknowledgement(false, "in_flight"));
    CHECK_FALSE(desk.config.take_pair_request());
}

TEST_CASE("pair: a unit already paired with that tag answers paired, and its config names it") {
    Desk desk(common::PairingSide::Go);
    desk.config.set_paired_tag(kBravoTag);
    CHECK(desk.pair(kBravoTag) == config_acknowledgement(true, "paired"));
    CHECK(desk.config.pending() == common::Pending::None);
    CHECK(desk.say("{\"command\":\"get\"}").find("\"paired_tag\":16170,") != std::string::npos);

    desk.config.set_paired_tag(std::nullopt);
    CHECK(desk.say("{\"command\":\"get\"}").find("paired_tag") == std::string::npos);
    const size_t unpaired_bytes = desk.link.last().bytes.size();
    desk.config.set_paired_tag(0xFFFF);
    desk.say("{\"command\":\"get\"}");
    CHECK(desk.link.last().bytes.size() == unpaired_bytes + 4);
    CHECK(desk.say("{\"command\":\"defaults\"}").find("paired_tag") == std::string::npos);
}

TEST_CASE("pair: Bravo pairs only for a trusted browser, and never asks on a glass it lacks") {
    Desk desk(common::PairingSide::Bravo);
    CHECK(desk.pair(0x1C5B) == config_acknowledgement(false, "untrusted"));
    CHECK(desk.config.pending() == common::Pending::None);
    desk.trust();
    CHECK(desk.pair(0x1C5B) == config_acknowledgement(true, "pair"));
    CHECK(desk.config.take_pair_request() == 0x1C5B);
    desk.config.set_flight_state(flight::FlightState::Airborne);
    CHECK(desk.pair(0x1C5B) == config_acknowledgement(false, "in_flight"));
}

TEST_CASE("pair: Bravo still arms acceptance when it already holds that Go's pin") {
    Desk desk(common::PairingSide::Bravo);
    desk.trust();
    desk.config.set_paired_tag(0x1C5B);
    CHECK(desk.pair(0x1C5B) == config_acknowledgement(true, "pair"));
    CHECK(desk.config.take_pair_request() == 0x1C5B);
}

TEST_CASE("pair: the Go pairs again when its stored pin with that Bravo is not confirmed") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    desk.config.set_paired_tag(kBravoTag, false);
    CHECK(desk.pair(kBravoTag) == config_acknowledgement(true, "pair"));
    CHECK(desk.config.take_pair_request() == kBravoTag);
}

TEST_CASE("pair: a unit that pairs with nothing answers unknown_command") {
    Desk desk(common::PairingSide::None);
    CHECK(desk.pair(kBravoTag) == config_acknowledgement(false, "unknown_command"));
}

TEST_CASE("pair: the Go's verdict reaches the session that asked, and nobody once it dropped") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    desk.pair(kBravoTag);
    REQUIRE(desk.config.take_pair_request() == kBravoTag);
    const size_t before = desk.link.sent.size();
    desk.config.pairing_ended(link::Reason::Paired);
    REQUIRE(desk.link.sent.size() == before + 1);
    CHECK(desk.link.last().session == 1);
    CHECK(link_text(desk.link.last().bytes) == config_acknowledgement(true, "paired"));
    desk.config.pairing_ended(link::Reason::NotFound);
    CHECK(desk.link.sent.size() == before + 1);

    desk.pair(kBravoTag);
    REQUIRE(desk.config.take_pair_request() == kBravoTag);
    desk.config.on_link_down(events::LinkDown{1, kFirstConnection});
    desk.link.drop_link(1);
    const size_t dropped = desk.link.sent.size();
    desk.config.pairing_ended(link::Reason::NoAnswer);
    CHECK(desk.link.sent.size() == dropped);
    CHECK(desk.config.link_drops() == 0);
}

TEST_CASE("pair: a newer pair on the Go tells the browser of the one it replaced cancelled") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    desk.pair(kBravoTag);
    const size_t before = desk.link.sent.size();
    CHECK(desk.pair(0x01B7) == config_acknowledgement(true, "pair"));
    REQUIRE(desk.link.sent.size() == before + 2);
    CHECK(link_text(desk.link.sent[before].bytes) == config_acknowledgement(false, "cancelled"));
    CHECK(desk.config.take_pair_request() == 0x01B7);
}

TEST_CASE("pair: a stale pairing_ended never cancels a newer untaken request") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    desk.pair(kBravoTag);
    REQUIRE(desk.config.take_pair_request() == kBravoTag);

    CHECK(desk.pair(0x01B7) == config_acknowledgement(true, "pair"));
    const size_t after_new = desk.link.sent.size();
    desk.config.pairing_ended(link::Reason::Cancelled);
    CHECK(desk.link.sent.size() == after_new);

    REQUIRE(desk.config.take_pair_request() == 0x01B7);
    desk.config.pairing_ended(link::Reason::Paired);
    REQUIRE(desk.link.sent.size() == after_new + 1);
    CHECK(link_text(desk.link.last().bytes) == config_acknowledgement(true, "paired"));
}

TEST_CASE("pair: a pairing verdict waits for a held reply to drain instead of dropping") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    REQUIRE(desk.pair(kBravoTag) == config_acknowledgement(true, "pair"));
    REQUIRE(desk.config.take_pair_request() == kBravoTag);

    desk.link.hold_session(1, true);
    const size_t before = desk.link.sent.size();
    desk.say("{\"command\":\"get\"}");
    REQUIRE(desk.config.replying());
    desk.config.pairing_ended(link::Reason::Paired);
    CHECK(desk.config.link_drops() == 0);

    desk.link.hold_session(1, false);
    desk.config.resume_replies(100);
    desk.config.tick(100);
    REQUIRE(desk.link.sent.size() == before + 2);
    CHECK(link_text(desk.link.sent[before].bytes).find("\"command\":\"config\"") !=
          std::string::npos);
    CHECK(link_text(desk.link.sent[before + 1].bytes) == config_acknowledgement(true, "paired"));
    CHECK(desk.config.link_drops() == 0);
}

TEST_CASE("pair: a replacement pair under backpressure delivers cancelled then pair in order") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    REQUIRE(desk.pair(kBravoTag) == config_acknowledgement(true, "pair"));
    REQUIRE(desk.config.take_pair_request() == kBravoTag);

    desk.link.hold_session(1, true);
    const size_t before = desk.link.sent.size();
    desk.say("{\"command\":\"pair\",\"tag\":439}");
    CHECK(desk.config.link_drops() == 0);
    REQUIRE(desk.config.take_pair_request() == 0x01B7);

    desk.link.hold_session(1, false);
    desk.config.resume_replies(100);
    desk.config.tick(100);
    REQUIRE(desk.link.sent.size() == before + 2);
    CHECK(link_text(desk.link.sent[before].bytes) == config_acknowledgement(false, "cancelled"));
    CHECK(link_text(desk.link.sent[before + 1].bytes) == config_acknowledgement(true, "pair"));
    CHECK(desk.config.link_drops() == 0);
}

TEST_CASE(
    "pair: a queued verdict for a dropped peer never reaches a new peer on the same session") {
    Desk desk(common::PairingSide::Go);
    desk.trust();
    REQUIRE(desk.pair(kBravoTag) == config_acknowledgement(true, "pair"));
    REQUIRE(desk.config.take_pair_request() == kBravoTag);

    desk.link.hold_session(1, true);
    desk.say("{\"command\":\"get\"}");
    REQUIRE(desk.config.replying());
    desk.config.pairing_ended(link::Reason::Paired);

    desk.config.on_link_down(events::LinkDown{1, kFirstConnection});
    desk.link.drop_link(1);
    desk.link.hold_session(1, false);
    desk.link.raise_link(1);
    const size_t after_reconnect = desk.link.sent.size();
    desk.config.resume_replies(200);
    desk.config.tick(200);
    CHECK(desk.link.sent.size() == after_reconnect);
    CHECK(desk.config.link_drops() == 0);
}

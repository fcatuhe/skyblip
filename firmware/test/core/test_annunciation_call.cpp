#include <optional>

#include "core/annunciation/call.h"
#include "doctest/doctest.h"

using namespace skyblip;
using namespace skyblip::annunciation;
using skyblip::traffic::Level;

namespace {

constexpr uint32_t kLeader = 7;

FollowedCall advisory(uint32_t announcement, uint32_t leader = kLeader) {
    return FollowedCall{Call{Level::Advisory, Level::Advisory, announcement}, leader};
}

constexpr FollowedCall kQuiet{Call{Level::None, Level::None, 0}, kLeader};

}

TEST_CASE("annunciation call: a follower plays the leader's level, and calls only a new number" *
          doctest::test_suite("main")) {
    Follower follower;
    const Follower::Heard first = follower.follow(advisory(4));
    CHECK(first.level == Level::Advisory);
    CHECK(first.undismissed == Level::Advisory);
    CHECK_FALSE(first.announced);

    CHECK_FALSE(follower.follow(advisory(4)).announced);
    const Follower::Heard second = follower.follow(advisory(5));
    CHECK(second.announced);
    CHECK(second.level == Level::Advisory);
    CHECK_FALSE(follower.follow(advisory(5)).announced);
}

TEST_CASE("annunciation call: a follower that lost its leader calls nothing on the first call") {
    Follower follower;
    (void)follower.follow(advisory(7));
    follower.lose();
    const Follower::Heard again = follower.follow(advisory(1));
    CHECK_FALSE(again.announced);
    CHECK(again.level == Level::Advisory);
}

TEST_CASE("annunciation call: a press holds the call it heard, and a new call ends the hold") {
    Follower follower;
    (void)follower.follow(advisory(3));
    follower.dismiss();
    REQUIRE(follower.dismissed(kLeader) == std::optional<uint32_t>(3));

    const Follower::Heard held = follower.follow(advisory(3));
    CHECK(held.level == Level::None);
    CHECK(held.undismissed == Level::None);
    CHECK_FALSE(held.announced);

    const Follower::Heard next = follower.follow(advisory(4));
    CHECK(next.announced);
    CHECK(next.level == Level::Advisory);
    CHECK(next.undismissed == Level::Advisory);
    CHECK(follower.dismissed(kLeader) == std::optional<uint32_t>(3));
}

TEST_CASE("annunciation call: a press with no leader holds nothing, and a lost leader forgets it") {
    Follower follower;
    follower.dismiss();
    CHECK_FALSE(follower.dismissed(kLeader).has_value());

    (void)follower.follow(advisory(2));
    follower.dismiss();
    REQUIRE(follower.dismissed(kLeader).has_value());
    follower.lose();
    CHECK_FALSE(follower.dismissed(kLeader).has_value());
    CHECK(follower.follow(advisory(2)).level == Level::Advisory);
}

TEST_CASE("annunciation call: a press on one leader's number never holds another leader's") {
    Follower follower;
    (void)follower.follow(advisory(3));
    follower.dismiss();
    REQUIRE(follower.dismissed(kLeader) == std::optional<uint32_t>(3));

    const Follower::Heard other = follower.follow(advisory(3, kLeader + 1));
    CHECK(other.level == Level::Advisory);
    CHECK(other.undismissed == Level::Advisory);
    CHECK_FALSE(follower.dismissed(kLeader).has_value());
    CHECK_FALSE(follower.dismissed(kLeader + 1).has_value());
    CHECK(follower.follow(advisory(4, kLeader + 1)).announced);
}

TEST_CASE("annunciation call: a quiet leader is followed as quiet") {
    Follower follower;
    const Follower::Heard heard = follower.follow(kQuiet);
    CHECK(heard.level == Level::None);
    CHECK(heard.undismissed == Level::None);
    CHECK_FALSE(heard.announced);
}

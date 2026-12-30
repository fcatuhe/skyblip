#include "core/comms/link_sessions.h"
#include "core/events/link.h"
#include "doctest/doctest.h"

using namespace skyblip;
using comms::LinkSessions;
using events::LinkEvent;
using events::LinkEventType;

TEST_CASE("link sessions: a connect and a disconnect arrive as one ordered pair") {
    LinkSessions sessions;
    CHECK_FALSE(sessions.up());

    LinkEvent event{};
    CHECK_FALSE(sessions.pop(event));

    sessions.connected(0x4231, 244);
    CHECK(sessions.up());
    CHECK(sessions.up(0x4231));
    CHECK(sessions.count() == 1);

    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Up);
    CHECK(event.session_id == 0x4231);
    CHECK(event.payload_bytes == 244);
    CHECK_FALSE(sessions.pop(event));

    sessions.disconnected(0x4231);
    CHECK_FALSE(sessions.up());
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Down);
    CHECK(event.session_id == 0x4231);
    CHECK_FALSE(sessions.pop(event));
}

TEST_CASE("link sessions: a late MTU exchange refreshes the session it belongs to") {
    LinkSessions sessions;
    sessions.connected(7, ports::kMinimumLinkPayloadBytes);
    LinkEvent event{};
    REQUIRE(sessions.pop(event));
    CHECK(event.payload_bytes == ports::kMinimumLinkPayloadBytes);

    sessions.payload_changed(7, 182);
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Up);
    CHECK(event.session_id == 7);
    CHECK(event.payload_bytes == 182);
    CHECK(sessions.payload_bytes() == 182);

    sessions.payload_changed(7, 182);
    CHECK_FALSE(sessions.pop(event));

    sessions.disconnected(7);
    REQUIRE(sessions.pop(event));
    sessions.payload_changed(7, 247);
    CHECK_FALSE(sessions.pop(event));
}

TEST_CASE("link sessions: a payload below what BLE guarantees is floored, never carried") {
    LinkSessions sessions;
    sessions.connected(1, 0);
    LinkEvent event{};
    REQUIRE(sessions.pop(event));
    CHECK(event.payload_bytes == ports::kMinimumLinkPayloadBytes);
    CHECK(sessions.payload_bytes() == ports::kMinimumLinkPayloadBytes);

    sessions.payload_changed(1, 4);
    CHECK_FALSE(sessions.pop(event));
}

TEST_CASE("link sessions: a disconnect for a session that was never up is ignored") {
    LinkSessions sessions;
    sessions.connected(3, 244);
    LinkEvent event{};
    REQUIRE(sessions.pop(event));

    sessions.disconnected(9);
    CHECK(sessions.up());
    CHECK_FALSE(sessions.pop(event));

    sessions.disconnected(3);
    REQUIRE(sessions.pop(event));
    sessions.disconnected(3);
    CHECK_FALSE(sessions.pop(event));
}

TEST_CASE("link sessions: a second central joins, and the first one stays up" *
          doctest::test_suite("main")) {
    LinkSessions sessions;
    sessions.connected(1, 244);
    sessions.connected(2, 182);
    CHECK(sessions.count() == 2);
    CHECK(sessions.up(1));
    CHECK(sessions.up(2));

    LinkEvent event{};
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Up);
    CHECK(event.session_id == 1);
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Up);
    CHECK(event.session_id == 2);
    CHECK_FALSE(sessions.pop(event));

    sessions.disconnected(1);
    CHECK(sessions.up());
    CHECK(sessions.count() == 1);
}

TEST_CASE("link sessions: the payload figure is the smallest central connected") {
    LinkSessions sessions;
    CHECK(sessions.payload_bytes() == ports::kMinimumLinkPayloadBytes);

    sessions.connected(1, 244);
    CHECK(sessions.payload_bytes() == 244);

    sessions.connected(2, 182);
    CHECK(sessions.payload_bytes() == 182);
    CHECK(sessions.payload_bytes(1) == 244);
    CHECK(sessions.payload_bytes(2) == 182);

    sessions.disconnected(2);
    CHECK(sessions.payload_bytes() == 244);
}

TEST_CASE("link sessions: a central beyond the table is refused and counted") {
    LinkSessions sessions;
    for (uint16_t i = 1; i <= LinkSessions::kMaxSessions; i++) sessions.connected(i, 244);
    CHECK(sessions.count() == static_cast<int>(LinkSessions::kMaxSessions));

    sessions.connected(99, 244);
    CHECK(sessions.refused() == 1);
    CHECK_FALSE(sessions.up(99));
    CHECK(sessions.count() == static_cast<int>(LinkSessions::kMaxSessions));
}

TEST_CASE("link sessions: a lifecycle event that does not fit is counted, not lost quietly") {
    LinkSessions sessions;
    for (uint16_t round = 0; round < LinkSessions::kMaxEvents; round++) {
        sessions.connected(1, 244);
        sessions.disconnected(1);
    }
    CHECK(sessions.dropped() > 0);
    CHECK_FALSE(sessions.up());
}

namespace {

LinkEvent down_of(LinkSessions& sessions, uint16_t session_id) {
    LinkEvent event{};
    while (sessions.pop(event)) {
    }
    sessions.disconnected(session_id);
    REQUIRE(sessions.pop(event));
    REQUIRE(event.type == LinkEventType::Down);
    return event;
}

}

TEST_CASE("link sessions: a link nobody exchanged ends at twenty bytes, neither side named") {
    LinkSessions sessions;
    sessions.connected(1, ports::kMinimumLinkPayloadBytes);
    sessions.mtu_requested(1, events::MtuRequest::Refused, 0x06);
    const LinkEvent down = down_of(sessions, 1);
    CHECK(down.payload_bytes == ports::kMinimumLinkPayloadBytes);
    CHECK(down.mtu_exchange_started_by == events::MtuExchangeStarter::None);
}

TEST_CASE("link sessions: an exchange the unit did not answer for is the central's") {
    LinkSessions sessions;
    sessions.connected(1, ports::kMinimumLinkPayloadBytes);
    sessions.mtu_requested(1, events::MtuRequest::Pending);
    sessions.payload_changed(1, 182);
    sessions.mtu_requested(1, events::MtuRequest::AlreadyExchanged);
    const LinkEvent down = down_of(sessions, 1);
    CHECK(down.payload_bytes == 182);
    CHECK(down.mtu_exchange_started_by == events::MtuExchangeStarter::Central);

    sessions.connected(2, 244);
    CHECK(down_of(sessions, 2).mtu_exchange_started_by == events::MtuExchangeStarter::Central);
}

TEST_CASE("link sessions: the unit's own exchange is the unit's, and a crossed one is both") {
    LinkSessions alone;
    alone.connected(1, ports::kMinimumLinkPayloadBytes);
    alone.mtu_requested(1, events::MtuRequest::Pending);
    alone.payload_changed(1, 244);
    alone.mtu_requested(1, events::MtuRequest::Exchanged);
    const LinkEvent by_unit = down_of(alone, 1);
    CHECK(by_unit.payload_bytes == 244);
    CHECK(by_unit.mtu_exchange_started_by == events::MtuExchangeStarter::Unit);

    LinkSessions crossed;
    crossed.connected(1, ports::kMinimumLinkPayloadBytes);
    crossed.mtu_requested(1, events::MtuRequest::Pending);
    crossed.payload_changed(1, 182);
    crossed.payload_changed(1, 182);
    crossed.mtu_requested(1, events::MtuRequest::Exchanged);
    const LinkEvent both = down_of(crossed, 1);
    CHECK(both.mtu_exchange_started_by == events::MtuExchangeStarter::Both);
    CHECK(both.payload_bytes == 182);
}

TEST_CASE("link sessions: a session id used again names a new connection, its own repeats do not") {
    LinkSessions sessions;
    CHECK(sessions.connection(1) == 0);

    sessions.connected(1, 244);
    const uint32_t first = sessions.connection(1);
    CHECK(first == 1);
    sessions.payload_changed(1, 182);
    CHECK(sessions.connection(1) == first);
    sessions.connected(1, 244);
    CHECK(sessions.connection(1) == first);

    sessions.connected(2, 244);
    CHECK(sessions.connection(2) != first);

    sessions.disconnected(1);
    CHECK(sessions.connection(1) == 0);
    sessions.connected(1, 244);
    CHECK(sessions.connection(1) != 0);
    CHECK(sessions.connection(1) != first);
    CHECK(sessions.connection(1) != sessions.connection(2));
}

TEST_CASE("link sessions: a reserved peer connection leaves phones one fewer, Bravo away or not" *
          doctest::test_suite("main")) {
    LinkSessions sessions;
    REQUIRE(sessions.reserve_peer(true) == Status::Ok);
    CHECK(sessions.phone_ceiling() == static_cast<int>(LinkSessions::kMaxSessions) - 1);

    CHECK(sessions.connected(1, 244));
    CHECK(sessions.admits());
    CHECK(sessions.connected(2, 244));
    CHECK_FALSE(sessions.admits());
    CHECK_FALSE(sessions.connected(3, 244));
    CHECK(sessions.count() == 2);
    CHECK(sessions.refused() == 1);

    LinkEvent event{};
    int ups = 0;
    while (sessions.pop(event)) ups++;
    CHECK(ups == 2);

    REQUIRE(sessions.reserve_peer(false) == Status::Ok);
    CHECK(sessions.admits());
    CHECK(sessions.connected(3, 244));
}

TEST_CASE("link sessions: no reservation while phones hold every connection") {
    LinkSessions sessions;
    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++)
        REQUIRE(sessions.connected(id, 244));
    CHECK(sessions.reserve_peer(true) == Status::Full);
    CHECK_FALSE(sessions.peer_reserved());

    sessions.disconnected(3);
    CHECK(sessions.reserve_peer(true) == Status::Ok);
    CHECK(sessions.peer_reserved());
    CHECK_FALSE(sessions.admits());
}

TEST_CASE("link sessions: a session already up comes up again past a reservation") {
    LinkSessions sessions;
    REQUIRE(sessions.connected(1, 23));
    REQUIRE(sessions.connected(2, 23));
    REQUIRE(sessions.reserve_peer(true) == Status::Ok);
    CHECK(sessions.connected(2, 185));
    CHECK(sessions.payload_bytes(2) == 185);
    CHECK(sessions.refused() == 0);
}

TEST_CASE("link sessions: a slot kept for a named central admits it past the phone ceiling") {
    constexpr events::BluetoothAddress kGo{1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0xD7}};
    LinkSessions sessions;
    REQUIRE(sessions.reserve_peer_for(kGo) == Status::Ok);
    REQUIRE(sessions.connected(1, 244));
    REQUIRE(sessions.connected(2, 244));
    CHECK(sessions.admits());
    CHECK_FALSE(sessions.connected(3, 244));
    CHECK(sessions.refused() == 1);

    CHECK(sessions.connected(3, 244, kGo));
    CHECK(sessions.count() == 3);
    CHECK_FALSE(sessions.admits());
    events::BluetoothAddress central{};
    CHECK(sessions.central({3, sessions.connection(3)}, central));
    CHECK(central == kGo);

    sessions.disconnected(3);
    CHECK_FALSE(sessions.central({3, 3}, central));
    CHECK(sessions.admits());
    REQUIRE(sessions.reserve_peer(false) == Status::Ok);
    CHECK(sessions.connected(3, 244));
}

TEST_CASE("link sessions: a slot is kept for a named central already among the connected") {
    constexpr events::BluetoothAddress kGo{1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0xD7}};
    LinkSessions sessions;
    REQUIRE(sessions.connected(1, 244));
    REQUIRE(sessions.connected(2, 244));
    REQUIRE(sessions.connected(3, 244, kGo));
    CHECK(sessions.reserve_peer_for(kGo) == Status::Ok);
    CHECK_FALSE(sessions.admits());

    LinkSessions full;
    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++) REQUIRE(full.connected(id, 244));
    CHECK(full.reserve_peer_for(kGo) == Status::Full);
}

TEST_CASE("link sessions: a full table refuses even the named peer and unnamed re-reservation") {
    constexpr events::BluetoothAddress kGo{1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0xD7}};
    LinkSessions sessions;
    REQUIRE(sessions.reserve_peer_for(kGo) == Status::Ok);
    REQUIRE(sessions.connected(1, 244));
    REQUIRE(sessions.connected(2, 244));
    REQUIRE(sessions.connected(3, 244, kGo));

    CHECK_FALSE(sessions.admits());
    CHECK_FALSE(sessions.admits(kGo));
    CHECK(sessions.reserve_peer(true) == Status::Full);
    CHECK(sessions.phones() == 2);
    CHECK(sessions.phone_ceiling() == 2);

    CHECK(sessions.connected(3, 185));
    events::BluetoothAddress central{};
    CHECK(sessions.central({3, sessions.connection(3)}, central));
    CHECK(central == kGo);
    CHECK(sessions.phones() == 2);
    CHECK_FALSE(sessions.admits());
}

TEST_CASE(
    "link sessions: a wired link connects on its dedicated session id and comes down cleanly") {
    LinkSessions sessions;
    sessions.connected_wired(495);
    CHECK(sessions.up());
    CHECK(sessions.up(LinkSessions::kUsbSessionId));
    CHECK(sessions.count() == 1);
    CHECK(sessions.phones() == 1);
    CHECK(sessions.payload_bytes() == 495);
    CHECK(sessions.payload_bytes(LinkSessions::kUsbSessionId) == 495);

    const uint32_t first = sessions.connection(LinkSessions::kUsbSessionId);
    CHECK(first != 0);

    LinkEvent event{};
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Up);
    CHECK(event.session_id == LinkSessions::kUsbSessionId);
    CHECK(event.payload_bytes == 495);
    CHECK(event.connection == first);
    CHECK_FALSE(sessions.pop(event));

    sessions.connected_wired(244);
    CHECK(sessions.connection(LinkSessions::kUsbSessionId) == first);
    CHECK(sessions.payload_bytes(LinkSessions::kUsbSessionId) == 244);
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Up);
    CHECK(event.payload_bytes == 244);

    sessions.disconnected(LinkSessions::kUsbSessionId);
    CHECK_FALSE(sessions.up());
    CHECK_FALSE(sessions.up(LinkSessions::kUsbSessionId));
    CHECK(sessions.count() == 0);
    CHECK(sessions.phones() == 0);
    CHECK(sessions.connection(LinkSessions::kUsbSessionId) == 0);
    REQUIRE(sessions.pop(event));
    CHECK(event.type == LinkEventType::Down);
    CHECK(event.session_id == LinkSessions::kUsbSessionId);
    CHECK(event.connection == first);

    sessions.connected_wired(495);
    CHECK(sessions.connection(LinkSessions::kUsbSessionId) != first);
}

TEST_CASE("link sessions: a BLE connection never takes the wired session id, cable in or out") {
    LinkSessions sessions;
    CHECK_FALSE(sessions.connected(LinkSessions::kUsbSessionId, 244));
    CHECK(sessions.refused() == 1);
    CHECK_FALSE(sessions.up());

    sessions.connected_wired(495);
    CHECK(sessions.up(LinkSessions::kUsbSessionId));
    CHECK_FALSE(sessions.connected(LinkSessions::kUsbSessionId, 244));
    CHECK(sessions.refused() == 2);
    CHECK(sessions.payload_bytes(LinkSessions::kUsbSessionId) == 495);
}

TEST_CASE("link sessions: only the live cable connection is wired") {
    LinkSessions sessions;
    CHECK_FALSE(sessions.is_wired({0, 0}));
    CHECK_FALSE(sessions.is_wired({LinkSessions::kUsbSessionId, 0}));

    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++)
        REQUIRE(sessions.connected(id, 244));
    sessions.connected_wired(495);
    const uint32_t cable = sessions.connection(LinkSessions::kUsbSessionId);
    CHECK(sessions.is_wired({LinkSessions::kUsbSessionId, cable}));
    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++) {
        CAPTURE(id);
        CHECK_FALSE(sessions.is_wired({id, sessions.connection(id)}));
        CHECK_FALSE(sessions.is_wired({id, cable}));
        CHECK_FALSE(sessions.is_wired({LinkSessions::kUsbSessionId, sessions.connection(id)}));
    }

    sessions.disconnected(LinkSessions::kUsbSessionId);
    CHECK_FALSE(sessions.is_wired({LinkSessions::kUsbSessionId, cable}));
    CHECK_FALSE(sessions.is_wired({LinkSessions::kUsbSessionId, 0}));

    sessions.connected_wired(495);
    CHECK_FALSE(sessions.is_wired({LinkSessions::kUsbSessionId, cable}));
    CHECK(sessions.is_wired(
        {LinkSessions::kUsbSessionId, sessions.connection(LinkSessions::kUsbSessionId)}));
}

TEST_CASE("link sessions: a wired link coexists with three full BLE connections") {
    LinkSessions sessions;
    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++)
        REQUIRE(sessions.connected(id, 244));
    CHECK_FALSE(sessions.admits());
    CHECK_FALSE(sessions.connected(99, 244));
    CHECK(sessions.refused() == 1);

    sessions.connected_wired(495);
    CHECK(sessions.count() == static_cast<int>(LinkSessions::kMaxSessions) + 1);
    CHECK(sessions.phones() == static_cast<int>(LinkSessions::kMaxSessions) + 1);
    CHECK(sessions.up(LinkSessions::kUsbSessionId));
    CHECK(sessions.payload_bytes() == 244);
    CHECK(sessions.payload_bytes(LinkSessions::kUsbSessionId) == 495);

    LinkSessions usb_first;
    usb_first.connected_wired(495);
    CHECK(usb_first.admits());
    CHECK_FALSE(usb_first.connected(LinkSessions::kUsbSessionId, 244));
    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++)
        REQUIRE(usb_first.connected(id, 182));
    CHECK_FALSE(usb_first.admits());
    CHECK(usb_first.count() == static_cast<int>(LinkSessions::kMaxSessions) + 1);
    CHECK(usb_first.payload_bytes() == 182);

    for (uint16_t id = 1; id <= LinkSessions::kMaxSessions; id++) usb_first.disconnected(id);
    CHECK(usb_first.up());
    CHECK(usb_first.count() == 1);
    CHECK(usb_first.payload_bytes() == 495);
}

TEST_CASE(
    "link sessions: a wired link never blocks Bravo peer reservation or wears a central address") {
    constexpr events::BluetoothAddress kGo{1, {0x5B, 0x1C, 0x44, 0x55, 0x66, 0xD7}};
    LinkSessions sessions;
    sessions.connected_wired(495);
    REQUIRE(sessions.connected(1, 244));
    REQUIRE(sessions.connected(2, 244));

    CHECK(sessions.reserve_peer(true) == Status::Ok);
    CHECK(sessions.phone_ceiling() == static_cast<int>(LinkSessions::kMaxSessions) - 1);
    CHECK_FALSE(sessions.admits());
    CHECK(sessions.count() == 3);
    CHECK(sessions.phones() == 3);

    CHECK(sessions.reserve_peer_for(kGo) == Status::Ok);
    CHECK(sessions.admits());
    CHECK_FALSE(sessions.connected(3, 244));
    CHECK(sessions.connected(3, 244, kGo));
    CHECK_FALSE(sessions.admits());
    CHECK(sessions.count() == 4);
    CHECK(sessions.phones() == 3);

    events::BluetoothAddress central{};
    CHECK_FALSE(sessions.central(
        {LinkSessions::kUsbSessionId, sessions.connection(LinkSessions::kUsbSessionId)}, central));
    CHECK(sessions.central({3, sessions.connection(3)}, central));
    CHECK(central == kGo);
}

TEST_CASE(
    "link sessions: a wired payload below the floor is clamped and lifts when BLE disconnects") {
    LinkSessions sessions;
    sessions.connected_wired(0);
    CHECK(sessions.payload_bytes() == ports::kMinimumLinkPayloadBytes);
    CHECK(sessions.payload_bytes(LinkSessions::kUsbSessionId) == ports::kMinimumLinkPayloadBytes);

    sessions.payload_changed(LinkSessions::kUsbSessionId, 495);
    CHECK(sessions.payload_bytes() == 495);
    CHECK(sessions.payload_bytes(LinkSessions::kUsbSessionId) == 495);

    REQUIRE(sessions.connected(1, 182));
    CHECK(sessions.payload_bytes() == 182);
    sessions.disconnected(1);
    CHECK(sessions.payload_bytes() == 495);
}

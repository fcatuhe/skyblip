#ifndef SKYBLIP_CORE_EVENTS_LINK_H
#define SKYBLIP_CORE_EVENTS_LINK_H

#include <array>
#include <cstdint>

namespace skyblip::events {
enum class Endpoint : uint8_t { Config = 0, Nmea = 1, Log = 2, Peer = 3 };

struct LinkUp {
    uint16_t session_id;
    uint16_t payload_bytes;
    uint32_t connection;
};

struct Peer {
    uint16_t session_id;
    uint32_t connection;
};

inline bool operator==(const Peer& a, const Peer& b) {
    return a.session_id == b.session_id && a.connection == b.connection;
}
inline bool operator!=(const Peer& a, const Peer& b) { return !(a == b); }

enum class MtuRequest : uint8_t { NotAsked, Pending, Exchanged, AlreadyExchanged, Refused, Unsent };

enum class MtuExchangeStarter : uint8_t { None = 0, Central = 1, Unit = 2, Both = 3 };

struct LinkDown {
    uint16_t session_id;
    uint32_t connection;
    uint8_t reason{0};
};

enum class LinkEventType : uint8_t { Up, Down };

struct LinkEvent {
    LinkEventType type;
    MtuExchangeStarter mtu_exchange_started_by;
    uint16_t session_id;
    uint16_t payload_bytes;
    uint32_t connection;
    uint8_t reason{0};
};

struct RxFrame {
    uint16_t session_id;
    uint32_t connection;
    Endpoint endpoint;
    uint16_t bytes;
    std::array<uint8_t, 256> data;
};

inline Peer peer_of(const RxFrame& frame) { return Peer{frame.session_id, frame.connection}; }

struct DfuRequest {
    uint16_t session_id;
};

}

#endif

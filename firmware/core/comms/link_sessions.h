#ifndef SKYBLIP_CORE_COMMS_LINK_SESSIONS_H
#define SKYBLIP_CORE_COMMS_LINK_SESSIONS_H

#include "core/events/central.h"
#include "core/events/link.h"
#include "core/util/fifo.h"
#include "ports/link.h"

namespace skyblip::comms {

class LinkSessions {
   public:
    static constexpr size_t kMaxSessions = 3;
    static constexpr uint16_t kUsbSessionId = static_cast<uint16_t>(kMaxSessions + 1);
    static constexpr size_t kMaxEvents = 8;
    static constexpr int kPeerConnections = 1;

    bool connected(uint16_t session_id, uint16_t payload_bytes,
                   const events::BluetoothAddress& central = {}) {
        if (wired_.used && session_id == wired_.session_id) {
            refused_++;
            return false;
        }
        Slot* slot = find_ble(session_id);
        const uint32_t connection = slot == nullptr ? 0 : slot->connection;
        if (slot == nullptr && admits(central)) slot = free_slot();
        if (slot == nullptr) {
            refused_++;
            return false;
        }
        *slot = Slot{};
        slot->used = true;
        slot->session_id = session_id;
        slot->connection = connection != 0 ? connection : next_connection();
        slot->central = central;
        slot->payload_bytes = floor_payload(payload_bytes);
        slot->mtu_updates = slot->payload_bytes > ports::kMinimumLinkPayloadBytes ? 1 : 0;
        raise(events::LinkEventType::Up, *slot);
        return true;
    }

    bool connected_wired(uint16_t session_id, uint16_t payload_bytes) {
        if (session_id != kUsbSessionId || find_ble(session_id) != nullptr) {
            refused_++;
            return false;
        }
        const uint32_t connection = wired_.used ? wired_.connection : 0;
        wired_ = Slot{};
        wired_.used = true;
        wired_.session_id = session_id;
        wired_.connection = connection != 0 ? connection : next_connection();
        wired_.payload_bytes = floor_payload(payload_bytes);
        wired_.mtu_updates = wired_.payload_bytes > ports::kMinimumLinkPayloadBytes ? 1 : 0;
        raise(events::LinkEventType::Up, wired_);
        return true;
    }

    Status reserve_peer(bool reserved) {
        if (reserved && !peer_reserved_ && ble_count() >= static_cast<int>(kMaxSessions))
            return Status::Full;
        peer_reserved_ = reserved;
        peer_named_ = false;
        return Status::Ok;
    }

    Status reserve_peer_for(const events::BluetoothAddress& central) {
        int others = 0;
        for (const Slot& slot : slots_)
            if (slot.used && slot.central != central) others++;
        if (others >= static_cast<int>(kMaxSessions)) return Status::Full;
        peer_reserved_ = true;
        peer_named_ = true;
        peer_ = central;
        return Status::Ok;
    }

    bool peer_reserved() const { return peer_reserved_; }

    int phones() const { return ble_phones() + (wired_.used ? 1 : 0); }

    int phone_ceiling() const {
        return static_cast<int>(kMaxSessions) - (peer_reserved_ ? kPeerConnections : 0);
    }

    bool admits() const {
        return ble_phones() < phone_ceiling() || (peer_named_ && !peer_present());
    }

    bool admits(const events::BluetoothAddress& central) const {
        return named_peer(central) || ble_phones() < phone_ceiling();
    }

    bool central(const events::Peer& peer, events::BluetoothAddress& out) const {
        const Slot* slot = find_ble(peer.session_id);
        if (slot == nullptr || slot->connection != peer.connection) return false;
        out = slot->central;
        return true;
    }

    void payload_changed(uint16_t session_id, uint16_t payload_bytes) {
        Slot* slot = find(session_id);
        if (slot == nullptr) return;
        if (slot->mtu_updates < UINT8_MAX) slot->mtu_updates++;
        const uint16_t figure = floor_payload(payload_bytes);
        if (figure == slot->payload_bytes) return;
        slot->payload_bytes = figure;
        raise(events::LinkEventType::Up, *slot);
    }

    void mtu_requested(uint16_t session_id, events::MtuRequest outcome, uint8_t = 0) {
        Slot* slot = find(session_id);
        if (slot != nullptr) slot->exchanged_by_unit = outcome == events::MtuRequest::Exchanged;
    }

    void disconnected(uint16_t session_id, uint8_t reason = 0) {
        Slot* slot = find(session_id);
        if (slot == nullptr) return;
        slot->used = false;
        raise(events::LinkEventType::Down, *slot, reason);
    }

    bool pop(events::LinkEvent& out) {
        Result<events::LinkEvent> event = events_.pop();
        if (!event.ok()) return false;
        out = event.value();
        return true;
    }

    bool up() const { return count() > 0; }
    bool up(uint16_t session_id) const { return find(session_id) != nullptr; }

    uint32_t connection(uint16_t session_id) const {
        const Slot* slot = find(session_id);
        return slot == nullptr ? 0 : slot->connection;
    }

    int count() const { return ble_count() + (wired_.used ? 1 : 0); }

    uint16_t payload_bytes() const {
        uint16_t smallest = 0;
        for (const Slot& slot : slots_)
            if (slot.used && (smallest == 0 || slot.payload_bytes < smallest))
                smallest = slot.payload_bytes;
        if (wired_.used && (smallest == 0 || wired_.payload_bytes < smallest))
            smallest = wired_.payload_bytes;
        return smallest == 0 ? ports::kMinimumLinkPayloadBytes : smallest;
    }

    uint16_t payload_bytes(uint16_t session_id) const {
        const Slot* slot = find(session_id);
        return slot == nullptr ? ports::kMinimumLinkPayloadBytes : slot->payload_bytes;
    }

    uint32_t dropped() const { return dropped_; }
    uint32_t refused() const { return refused_; }

   private:
    struct Slot {
        events::BluetoothAddress central{};
        uint32_t connection{0};
        uint16_t session_id{0};
        uint16_t payload_bytes{ports::kMinimumLinkPayloadBytes};
        uint8_t mtu_updates{0};
        bool exchanged_by_unit{false};
        bool used{false};
    };

    bool named_peer(const events::BluetoothAddress& central) const {
        return peer_named_ && central == peer_;
    }

    int ble_count() const {
        int sessions = 0;
        for (const Slot& slot : slots_)
            if (slot.used) sessions++;
        return sessions;
    }

    int ble_phones() const {
        int phones = 0;
        for (const Slot& slot : slots_)
            if (slot.used && !named_peer(slot.central)) phones++;
        return phones;
    }

    bool peer_present() const { return ble_count() > ble_phones(); }

    static events::MtuExchangeStarter starter_of(const Slot& slot) {
        const bool by_central = slot.mtu_updates > (slot.exchanged_by_unit ? 1 : 0);
        if (by_central && slot.exchanged_by_unit) return events::MtuExchangeStarter::Both;
        if (by_central) return events::MtuExchangeStarter::Central;
        if (slot.exchanged_by_unit) return events::MtuExchangeStarter::Unit;
        return events::MtuExchangeStarter::None;
    }

    uint32_t next_connection() {
        if (++last_connection_ == 0) ++last_connection_;
        return last_connection_;
    }

    static uint16_t floor_payload(uint16_t bytes) {
        return bytes < ports::kMinimumLinkPayloadBytes ? ports::kMinimumLinkPayloadBytes : bytes;
    }

    Slot* find_ble(uint16_t session_id) {
        for (Slot& slot : slots_)
            if (slot.used && slot.session_id == session_id) return &slot;
        return nullptr;
    }

    const Slot* find_ble(uint16_t session_id) const {
        for (const Slot& slot : slots_)
            if (slot.used && slot.session_id == session_id) return &slot;
        return nullptr;
    }

    Slot* find(uint16_t session_id) {
        if (wired_.used && wired_.session_id == session_id) return &wired_;
        return find_ble(session_id);
    }

    const Slot* find(uint16_t session_id) const {
        if (wired_.used && wired_.session_id == session_id) return &wired_;
        return find_ble(session_id);
    }

    Slot* free_slot() {
        for (Slot& slot : slots_)
            if (!slot.used) return &slot;
        return nullptr;
    }

    void raise(events::LinkEventType type, const Slot& slot, uint8_t reason = 0) {
        events::LinkEvent event{};
        event.type = type;
        event.session_id = slot.session_id;
        event.payload_bytes = slot.payload_bytes;
        event.connection = slot.connection;
        event.reason = reason;
        if (type == events::LinkEventType::Down) event.mtu_exchange_started_by = starter_of(slot);
        if (!is_ok(events_.push(event))) dropped_++;
    }

    Fifo<events::LinkEvent, kMaxEvents> events_{};
    Slot slots_[kMaxSessions]{};
    Slot wired_{};
    uint32_t last_connection_{0};
    uint32_t dropped_{0};
    uint32_t refused_{0};
    events::BluetoothAddress peer_{};
    bool peer_reserved_{false};
    bool peer_named_{false};
};

}

#endif

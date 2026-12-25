#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_LINK_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_LINK_H
#if defined(__ZEPHYR__)

#include <zephyr/bluetooth/conn.h>

#include "core/bus/bus.h"
#include "core/events/link.h"
#include "ports/link.h"

namespace skyblip::platform::zephyr {

class Link : public ports::Link {
   public:
    Status begin();

    uint16_t payload_bytes() const override;
    uint16_t payload_bytes_to(uint16_t session_id) const override;
    uint32_t connection(uint16_t session_id) const override;
    Status send(events::Endpoint endpoint, ConstByteSpan bytes) override;
    Status send_to(const events::Peer& peer, events::Endpoint endpoint,
                   ConstByteSpan bytes) override;
    Status advertise_as(const char* name) override;
    Status reserve_peer_connection(bool reserved) override;
    Status reserve_peer_connection_for(const events::BluetoothAddress& central) override;
    bool central_of(const events::Peer& peer, events::BluetoothAddress& out) const override;
    bool is_wired(const events::Peer& peer) const override;
    int phones() const override;
    int centrals() const override;

    void deliver_to(bus::Bus& bus);

   private:
    static Status advertise_within_ceiling(Status status, bool admits);
    static Status notify_one(struct bt_conn* connection, events::Endpoint endpoint,
                             ConstByteSpan bytes);
};

Link& link();

}
#endif
#endif

#ifndef SKYBLIP_PORTS_LINK_H
#define SKYBLIP_PORTS_LINK_H

#include "core/events/central.h"
#include "core/events/link.h"
#include "core/util/result.h"
#include "core/util/span.h"

namespace skyblip::ports {

constexpr uint16_t kMinimumLinkPayloadBytes = 20;

constexpr uint32_t kReplyWaitCeilingMs = 2000;

class Link {
   public:
    virtual ~Link() = default;

    virtual uint16_t payload_bytes() const { return kMinimumLinkPayloadBytes; }
    virtual uint16_t payload_bytes_to(uint16_t) const { return payload_bytes(); }

    virtual uint32_t connection(uint16_t) const { return 0; }

    virtual Status send(events::Endpoint endpoint, ConstByteSpan bytes) = 0;

    virtual Status send_to(const events::Peer& peer, events::Endpoint endpoint,
                           ConstByteSpan bytes) = 0;

    virtual Status advertise_as(const char* name) = 0;

    virtual Status reserve_peer_connection(bool reserved) = 0;

    virtual Status reserve_peer_connection_for(const events::BluetoothAddress& central) = 0;

    virtual bool central_of(const events::Peer& peer, events::BluetoothAddress& out) const = 0;

    virtual bool is_wired(const events::Peer& peer) const = 0;

    virtual int phones() const = 0;

    virtual int centrals() const = 0;
};

}

#endif

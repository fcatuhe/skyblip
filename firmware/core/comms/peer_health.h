#ifndef SKYBLIP_CORE_COMMS_PEER_HEALTH_H
#define SKYBLIP_CORE_COMMS_PEER_HEALTH_H

#include "core/comms/peer.h"
#include "core/util/cbor.h"

namespace skyblip::comms {

void write_bravo_position(cbor::Writer& writer, const BravoPosition& position);

bool read_utc_source(const cbor::Reader& reader, PeerHealth& health);

bool read_bravo_position(const cbor::Reader& reader, PeerHealth& health);

}

#endif

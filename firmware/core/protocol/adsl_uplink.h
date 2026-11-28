#ifndef SKYBLIP_CORE_PROTOCOL_ADSL_UPLINK_H
#define SKYBLIP_CORE_PROTOCOL_ADSL_UPLINK_H

#include <cstddef>
#include <cstdint>

#include "core/model/aircraft.h"
#include "core/util/result.h"
#include "protocols/adsl/uplink.h"

namespace skyblip::protocol {

class AdslUplink {
   public:
    static constexpr int kMaxTargets = adsl::kUplinkMaxTargets;
    static constexpr int kPacketBytes = 1 + adsl::kUplinkMaxLength;

    struct DecodeStatistics {
        int targets{0};
        int corrected{0};
        int rejected{0};
        int stale{0};
    };

    Status encode(const model::AircraftObservation* targets, int count, uint32_t utc_s,
                  int32_t into_ms, uint32_t sender_address, uint8_t sender_table,
                  uint8_t out_packet[kPacketBytes]) const;

    Status decode(const uint8_t* packet, size_t bytes, uint32_t utc_s, int32_t into_ms,
                  model::AircraftObservation* targets, int capacity,
                  DecodeStatistics& statistics) const;

   private:
    adsl::Uplink codec_;
};

}

#endif

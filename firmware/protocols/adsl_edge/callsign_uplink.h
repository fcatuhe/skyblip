#ifndef SKYBLIP_PROTOCOLS_ADSL_EDGE_CALLSIGN_UPLINK_H
#define SKYBLIP_PROTOCOLS_ADSL_EDGE_CALLSIGN_UPLINK_H

#include <cstddef>
#include <cstdint>

#include "protocols/adsl/packet.h"
#include "protocols/adsl/reed_solomon.h"
#include "protocols/adsl/uplink.h"
#include "protocols/adsl_edge/registration.h"
#include "protocols/common/status.h"

namespace skyblip::adsl_edge {

constexpr uint8_t kInformationTypeCallsignUplink = 6;
constexpr int kCallsignUplinkSubheaderBytes = 3;
constexpr int kCallsignUplinkTextBytes = 8;
constexpr int kCallsignUplinkRecordBytes = 4 + kCallsignUplinkTextBytes;
constexpr int kCallsignUplinkMaxTargets = 15;

constexpr int callsign_uplink_payload_bytes(int count) {
    return kCallsignUplinkSubheaderBytes + kCallsignUplinkRecordBytes * count;
}

constexpr int callsign_uplink_length(int count, adsl::ErrorControl mode) {
    return 1 + adsl::kUplinkHeaderBytes + callsign_uplink_payload_bytes(count) +
           adsl::uplink_parity_bytes(mode);
}

constexpr adsl::UplinkLayout callsign_uplink_layout(int length) {
    for (const adsl::ErrorControl mode : {adsl::ErrorControl::Crc, adsl::ErrorControl::Fec})
        for (int count = 1; count <= kCallsignUplinkMaxTargets; count++)
            if (callsign_uplink_length(count, mode) == length) return {count, mode};
    return {};
}

static_assert((adsl::kUplinkHeaderBytes + callsign_uplink_payload_bytes(1)) % 4 == 0,
              "XXTEA scrambles 4-byte words");
static_assert(kCallsignUplinkRecordBytes % 4 == 0, "every record keeps 4-byte alignment");
static_assert(1 + adsl::kUplinkHeaderBytes +
                      callsign_uplink_payload_bytes(kCallsignUplinkMaxTargets) <=
                  adsl::ReedSolomon255::kDataBytes,
              "RS(255, 223) covers at most 223 bytes");
static_assert(callsign_uplink_length(kCallsignUplinkMaxTargets, adsl::ErrorControl::Fec) <=
                  adsl::kUplinkMaxLength,
              "fits inside the standard O-band uplink frame budget");

struct CallsignRecord {
    uint32_t address{0};
    uint8_t address_mapping_table{0};
    char callsign[kCallsignUplinkTextBytes + 1]{};
};

struct CallsignUplinkStatistics {
    int targets{0};
    int corrected{0};
    int rejected{0};
};

class CallsignUplink {
   public:
    wire::Status encode(uint32_t sender_address, uint8_t sender_table,
                        const CallsignRecord* records, int count, uint8_t* packet) const;
    wire::Status decode(const uint8_t* packet, size_t bytes, CallsignRecord* records, int capacity,
                        CallsignUplinkStatistics& statistics) const;

   private:
    int correct(const uint8_t* sent, int covered_bytes, adsl::ErrorControl mode,
                uint8_t* covered) const;

    adsl::ReedSolomon255 reed_solomon_;
};

}

#endif

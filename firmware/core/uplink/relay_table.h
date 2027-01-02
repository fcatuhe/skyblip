#ifndef SKYBLIP_CORE_UPLINK_RELAY_TABLE_H
#define SKYBLIP_CORE_UPLINK_RELAY_TABLE_H

#include <array>
#include <cstdint>

#include "core/model/aircraft.h"
#include "core/protocol/adsl_uplink.h"
#include "core/traffic/limits.h"
#include "core/uplink/not_tracked.h"
#include "core/util/result.h"
#include "ports/station_network.h"
#include "protocols/adsl_edge/callsign_uplink.h"

namespace skyblip::uplink {

enum class RelayMode : uint8_t { Normal = 0, Wide = 1 };

struct RelayReach {
    int32_t radius_m;
    int32_t ceiling_m;
};

constexpr RelayReach reach_of(RelayMode mode) {
    return mode == RelayMode::Wide
               ? RelayReach{traffic::kRelayWideRadiusM, traffic::kRelayWideCeilingM}
               : RelayReach{traffic::kRelayNormalRadiusM, traffic::kRelayNormalCeilingM};
}

struct StationPosition {
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    int32_t altitude_m{0};
};

class RelayTable {
   public:
    static constexpr int kCapacity = 64;
    static constexpr int kBatchTargets = protocol::AdslUplink::kMaxTargets;
    static constexpr int kCallsignBatchTargets = adsl_edge::kCallsignUplinkMaxTargets;
    static constexpr int kPacketBytes = protocol::AdslUplink::kPacketBytes;
    static constexpr int32_t kResendPeriodMs = 2000;
    static constexpr int32_t kCallsignResendPeriodMs = 60000;

    bool ingest(const model::AircraftObservation& observation, uint32_t now_utc_s, int32_t now_ms,
                const StationPosition& station, const NotTrackedList& not_tracked, RelayMode mode,
                const char* callsign = nullptr);

    int select_batch(uint32_t tx_utc_s, int32_t tx_ms, const StationPosition& station,
                     model::AircraftObservation* out, int max_count);

    Status encode_batch(const model::AircraftObservation* targets, int count, uint32_t tx_utc_s,
                        int32_t tx_ms, uint32_t station_address,
                        uint8_t out_packet[kPacketBytes]) const;

    size_t pending_callsign_queries(uint32_t* out_packed_ids, size_t max_count) const;
    void mark_callsigns_queried(const uint32_t* packed_ids, size_t count);
    void apply_callsigns(const ports::CallsignEntry* entries, size_t count);

    int select_callsign_batch(uint32_t tx_utc_s, int32_t tx_ms, const StationPosition& station,
                              adsl_edge::CallsignRecord* out, int max_count);

    Status encode_callsign_batch(const adsl_edge::CallsignRecord* records, int count,
                                 uint32_t station_address, uint8_t out_packet[kPacketBytes]) const;

    void drop_aged(uint32_t now_utc_s, int32_t now_ms);
    void drop_listed(const NotTrackedList& not_tracked);

    int size() const;

   private:
    struct Entry {
        model::AircraftObservation observation{};
        int64_t fix_ms{0};
        int64_t sent_ms{0};
        bool sent{false};
        bool used{false};
        char callsign[adsl_edge::kCallsignUplinkTextBytes + 1]{};
        int64_t callsign_sent_ms{0};
        bool callsign_sent{false};
        bool callsign_queried{false};
    };

    std::array<Entry, kCapacity> entries_{};
    protocol::AdslUplink uplink_{};
    adsl_edge::CallsignUplink callsign_uplink_{};

    template <typename Eligible, typename Emit>
    int select_due(uint32_t tx_utc_s, int32_t tx_ms, const StationPosition& station, int max_count,
                   int batch_limit, int32_t resend_period_ms, bool Entry::* sent,
                   int64_t Entry::* sent_ms, Eligible eligible, Emit emit);
    Entry* find(const model::AircraftObservation& observation);
    Entry* room_for(const model::AircraftObservation& observation, const StationPosition& station);
    void prune(int64_t now_ms);
};

}

#endif

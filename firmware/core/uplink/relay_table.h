#ifndef SKYBLIP_CORE_UPLINK_RELAY_TABLE_H
#define SKYBLIP_CORE_UPLINK_RELAY_TABLE_H

#include <array>
#include <cstdint>

#include "core/model/aircraft.h"
#include "core/protocol/adsl_uplink.h"
#include "core/uplink/not_tracked.h"
#include "core/util/result.h"

namespace skyblip::uplink {

enum class RelayMode : uint8_t { Normal = 0, Wide = 1 };

struct RelayReach {
    int32_t radius_m;
    int32_t ceiling_m;
};

constexpr int32_t kNormalRadiusM = 30000;
constexpr int32_t kNormalCeilingM = 3000;
constexpr int32_t kWideRadiusM = 100000;
constexpr int32_t kWideCeilingM = 10000;

constexpr RelayReach reach_of(RelayMode mode) {
    return mode == RelayMode::Wide ? RelayReach{kWideRadiusM, kWideCeilingM}
                                   : RelayReach{kNormalRadiusM, kNormalCeilingM};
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
    static constexpr int kPacketBytes = protocol::AdslUplink::kPacketBytes;
    static constexpr int32_t kResendPeriodMs = 2000;

    bool ingest(const model::AircraftObservation& observation, uint32_t now_utc_s, int32_t now_ms,
                const StationPosition& station, const NotTrackedList& not_tracked, RelayMode mode);

    int select_batch(uint32_t tx_utc_s, int32_t tx_ms, const StationPosition& station,
                     model::AircraftObservation* out, int max_count);

    Status encode_batch(const model::AircraftObservation* targets, int count, uint32_t tx_utc_s,
                        int32_t tx_ms, uint32_t station_address,
                        uint8_t out_packet[kPacketBytes]) const;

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
    };

    std::array<Entry, kCapacity> entries_{};
    protocol::AdslUplink uplink_{};

    Entry* find(const model::AircraftObservation& observation);
    Entry* room_for(const model::AircraftObservation& observation, const StationPosition& station);
    void prune(int64_t now_ms);
};

}

#endif

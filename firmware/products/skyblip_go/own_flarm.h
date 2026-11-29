#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_OWN_FLARM_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_OWN_FLARM_H

#include <cstdint>
#include <optional>

#include "core/model/aircraft.h"
#include "core/settings/address.h"
#include "core/traffic/aboard.h"

namespace skyblip::go {

class OwnFlarm {
   public:
    // TODO: fc 27nov26 unverified until a cockpit capture measures our FLARM and a neighbour's
    static constexpr int8_t kLoudFloorDbm = -50;
    static constexpr int kLeadDb = 10;
    static constexpr uint32_t kLeadHoldMs = 10000;
    static constexpr int kLeadHoldSamples = 10;
    static constexpr uint32_t kEmitterMaxAgeMs = 25000;
    static constexpr int kTrackedEmitters = 8;

    void hear(const model::AircraftObservation& observation, uint32_t now_ms) {
        const uint32_t key = (static_cast<uint32_t>(observation.address_mapping_table) << 24) |
                             (observation.address & settings::kAddressMask);
        (void)aboard_.hear(key, observation.rssi_valid, observation.rssi_dbm, now_ms);
    }

    void tick(uint32_t now_ms) { aboard_.tick(now_ms); }
    void forget() { aboard_.forget(); }

    std::optional<traffic::AboardHeard> heard() const {
        const auto* emitter = aboard_.held();
        if (emitter == nullptr) return std::nullopt;
        return traffic::AboardHeard{emitter->key & settings::kAddressMask,
                                    static_cast<uint8_t>(emitter->key >> 24)};
    }

   private:
    struct Nothing {};

    traffic::Aboard<Nothing, kTrackedEmitters> aboard_{
        {kLoudFloorDbm, kLeadDb, kLeadHoldMs, kLeadHoldSamples, kEmitterMaxAgeMs}};
};

}

#endif

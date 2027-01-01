#ifndef SKYBLIP_CORE_COMMS_PEER_OWNSHIP_H
#define SKYBLIP_CORE_COMMS_PEER_OWNSHIP_H

#include <cstdint>
#include <optional>

#include "core/comms/peer.h"
#include "core/model/ownship.h"
#include "core/timing/slot.h"

namespace skyblip::comms {

enum class OwnshipSource : uint8_t { None = 0, Own = 1, Peer = 2 };

struct ResolvedOwnship {
    OwnshipSource source{OwnshipSource::None};
    model::Ownship own{};
};

class PeerOwnship {
   public:
    static constexpr uint32_t kPositionMaxAgeMs = 4000;
    static constexpr uint32_t kHealthMaxAgeMs = 3000;
    static constexpr uint32_t kUtcMaxAgeMs = timing::kUtcReferenceMaxAgeMs;

    void observe(const PeerHealth& health, uint32_t now_ms);
    void clear();

    bool fresh(uint32_t now_ms) const;
    std::optional<timing::UtcReference> utc_reference(uint32_t now_ms) const;
    ResolvedOwnship resolve(const model::Ownship& own, uint32_t now_ms) const;

   private:
    model::Ownship peer_{};
    uint32_t heard_ms_{0};
    uint16_t reported_age_ms_{0};
    uint32_t utc_s_{0};
    uint32_t utc_opened_ms_{0};
    bool has_position_{false};
    bool has_utc_{false};
};

}

#endif

#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_GNSS_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_GNSS_H

#include <cstdint>
#include <optional>

#include "core/gnss/nmea.h"
#include "core/timing/slot.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

struct PpsReading {
    bool locked{false};
    uint64_t edge_us{0};
};

class GnssService {
   public:
    static constexpr uint32_t kFixStaleMs = 5000;

    void take_pps(const PpsReading& pps, uint64_t now_us);
    void apply(const gnss::GnssSolution& solution, uint32_t now_ms);
    void tick(uint32_t now_ms);

    const timing::ClockState& clock() const { return clock_; }
    std::optional<UtcInstant> utc_at(uint64_t at_us) const;
    const GnssState& state() const { return state_; }

   private:
    void name_the_edge(const gnss::GnssSolution& solution, uint32_t now_ms);

    timing::ClockState clock_{};
    GnssState state_{};
    uint32_t solved_ms_{0};
    uint32_t disputed_utc_s_{0};
    uint64_t disputed_edge_us_{0};
};

}

#endif

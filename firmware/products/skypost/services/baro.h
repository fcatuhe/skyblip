#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_BARO_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_BARO_H

#include <cstdint>

#include "core/events/sensor.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

class BaroService {
   public:
    static constexpr uint32_t kBarometerStaleCeilingMs = 5000;

    void apply(const events::BarometerSample& sample, uint32_t now_ms);
    void tick(uint32_t now_ms, const GnssState& gnss);

    const BaroState& state() const { return state_; }

   private:
    BaroState state_{};
    uint32_t sampled_ms_{0};
};

}

#endif

#include "products/skypost/services/baro.h"

#include "core/flight/atmosphere.h"
#include "core/units/units.h"
#include "protocols/common/geometry.h"

namespace skyblip::skypost {

namespace {

int32_t metres_of(int32_t millimetres) {
    return static_cast<int32_t>(
        wire::divide_rounded<int64_t>(millimetres, int64_t{kMillimetresPerMetre}));
}

}

void BaroService::apply(const events::BarometerSample& sample, uint32_t now_ms) {
    if (sample.pressure_mpa == 0) return;
    sampled_ms_ = now_ms;
    state_.seen = true;
    state_.fresh = true;
    state_.pressure_mpa = sample.pressure_mpa;
    if (sample.temperature_valid) {
        state_.temperature_dc = sample.temperature_dc;
    } else {
        state_.temperature_dc.reset();
    }
    state_.pressure_altitude_m = metres_of(flight::pressure_to_altitude_mm(sample.pressure_mpa));
}

void BaroService::tick(uint32_t now_ms, const GnssState& gnss) {
    if (state_.fresh && now_ms - sampled_ms_ > kBarometerStaleCeilingMs) {
        state_.fresh = false;
        state_.temperature_dc.reset();
        state_.pressure_altitude_m.reset();
        state_.qnh_mpa.reset();
        return;
    }
    if (state_.fresh && gnss.altitude_msl_mm) {
        state_.qnh_mpa = flight::qnh_mpa(state_.pressure_mpa, *gnss.altitude_msl_mm);
    } else {
        state_.qnh_mpa.reset();
    }
}

}

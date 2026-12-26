#include "products/skypost/services/baro.h"

#include <cstring>

#include "core/flight/atmosphere.h"
#include "core/units/units.h"
#include "protocols/common/geometry.h"

namespace skyblip::skypost {

namespace {

int32_t metres_of(int32_t millimetres) {
    return static_cast<int32_t>(
        wire::divide_rounded<int64_t>(millimetres, int64_t{kMillimetresPerMetre}));
}

bool moved_far(const uplink::StationPosition& from, const uplink::StationPosition& to) {
    const wire::NorthEast offset = wire::north_east_m(from.latitude_1e7, from.longitude_1e7,
                                                      to.latitude_1e7, to.longitude_1e7);
    return wire::hypotenuse(offset.north_m, offset.east_m) > BaroService::kMetarMoveCeilingM;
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

void BaroService::tick(uint32_t now_ms, const GnssState& gnss, bool wifi_connected,
                       const std::optional<UtcInstant>& utc) {
    if (state_.fresh && now_ms - sampled_ms_ > kBarometerStaleCeilingMs) {
        state_.fresh = false;
        state_.temperature_dc.reset();
        state_.pressure_altitude_m.reset();
        state_.qnh_mpa.reset();
    } else if (state_.fresh && gnss.altitude_msl_mm) {
        state_.qnh_mpa = flight::qnh_mpa(state_.pressure_mpa, *gnss.altitude_msl_mm);
    } else {
        state_.qnh_mpa.reset();
    }
    tick_metar(now_ms, gnss, wifi_connected, utc);
}

void BaroService::tick_metar(uint32_t now_ms, const GnssState& gnss, bool wifi_connected,
                             const std::optional<UtcInstant>& utc) {
    if (metar_loaded_) {
        const bool fetch_stale = now_ms - metar_fetched_ms_ > kMetarStaleCeilingMs;
        const bool observation_stale =
            utc && utc->utc_s > state_.metar.observed_utc_s &&
            utc->utc_s - state_.metar.observed_utc_s > kMetarObservationStaleCeilingS;
        state_.metar.fresh = !fetch_stale && !observation_stale;
    }
    if (!wifi_connected || !gnss.position) return;
    if (metar_loaded_ && moved_far(metar_centre_, *gnss.position)) metar_tried_ms_.reset();
    if (metar_tried_ms_ && now_ms - *metar_tried_ms_ < metar_rest_ms_) return;

    ports::MetarReport report{};
    const Status status =
        server_.fetch_metar(gnss.position->latitude_1e7, gnss.position->longitude_1e7, report);
    if (status == Status::WouldBlock) return;
    metar_tried_ms_ = now_ms;
    if (!is_ok(status)) {
        metar_rest_ms_ = kMetarRetryPeriodMs;
        return;
    }
    std::memcpy(state_.metar.icao, report.icao, sizeof(state_.metar.icao));
    state_.metar.distance_km = report.distance_km;
    state_.metar.observed_utc_s = report.observed_utc_s;
    state_.metar.qnh_hpa = report.qnh_hpa;
    metar_loaded_ = true;
    metar_fetched_ms_ = now_ms;
    metar_centre_ = *gnss.position;
    metar_rest_ms_ = kMetarRefreshPeriodMs;
    const bool observation_stale =
        utc && utc->utc_s > report.observed_utc_s &&
        utc->utc_s - report.observed_utc_s > kMetarObservationStaleCeilingS;
    state_.metar.fresh = !observation_stale;
}

}

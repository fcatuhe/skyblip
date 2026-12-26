#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_BARO_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_BARO_H

#include <cstdint>
#include <optional>

#include "core/events/sensor.h"
#include "ports/station_network.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

class BaroService {
   public:
    static constexpr uint32_t kBarometerStaleCeilingMs = 5000;
    static constexpr uint32_t kMetarRefreshPeriodMs = 600000;
    static constexpr uint32_t kMetarRetryPeriodMs = 60000;
    static constexpr uint32_t kMetarStaleCeilingMs = 5400000;
    static constexpr uint32_t kMetarObservationStaleCeilingS = 7200;
    static constexpr uint32_t kMetarMoveCeilingM = 5000;

    explicit BaroService(ports::OtaTransport& server) : server_(server) {}

    void apply(const events::BarometerSample& sample, uint32_t now_ms);
    void tick(uint32_t now_ms, const GnssState& gnss, bool wifi_connected,
              const std::optional<UtcInstant>& utc);

    const BaroState& state() const { return state_; }

   private:
    void tick_metar(uint32_t now_ms, const GnssState& gnss, bool wifi_connected,
                    const std::optional<UtcInstant>& utc);

    ports::OtaTransport& server_;
    BaroState state_{};
    uint32_t sampled_ms_{0};
    bool metar_loaded_{false};
    uint32_t metar_fetched_ms_{0};
    std::optional<uint32_t> metar_tried_ms_{};
    uint32_t metar_rest_ms_{0};
    uplink::StationPosition metar_centre_{};
};

}

#endif

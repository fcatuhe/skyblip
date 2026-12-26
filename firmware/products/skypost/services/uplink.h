#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_UPLINK_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_UPLINK_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/events/rf.h"
#include "core/settings/address.h"
#include "core/timing/channel.h"
#include "core/timing/slot.h"
#include "core/uplink/band_o.h"
#include "core/uplink/relay_table.h"
#include "ports/random.h"
#include "ports/rf.h"
#include "products/skypost/minute_count.h"
#include "products/skypost/services/gnss.h"
#include "products/skypost/settings.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

class UplinkService {
   public:
    static constexpr int kMaxPacketsPerSecond = 4;
    static constexpr uint32_t kRadioRetryPeriodMs = 10000;
    static constexpr uint32_t kCallsignBurstPeriodMs = 10000;

    UplinkService(ports::Rf& rf, ports::Random& random, uplink::RelayTable& table,
                  int8_t radio_ceiling_dbm)
        : rf_(rf), random_(random), table_(table), radio_ceiling_dbm_(radio_ceiling_dbm) {}

    void configure(const Settings& settings);
    void set_activation(settings::AirAddress address);
    void begin(uint32_t now_ms);
    void apply(const events::RfEvent& event, uint32_t now_ms, uint64_t now_us);
    void tick(uint32_t now_ms, uint64_t now_us, const GnssService& gnss, bool list_fresh);
    void halt();

    const RelayState& state() const { return state_; }

   private:
    static constexpr uint32_t kFirstJitterUs = 10000;
    static constexpr uint32_t kArmFloorUs = 8000;
    static constexpr uint32_t kArmCeilingUs = 25000;
    static constexpr uint32_t kDwellLeadUs = 3000;
    static constexpr uint32_t kDwellTailUs = 5000;
    static constexpr uint32_t kKeyLatenessUs = 2000;
    static constexpr uint32_t kReportCeilingUs = 50000;
    static constexpr size_t kAgeSamples = 64;

    struct Burst {
        std::array<uint8_t, adsl::kUplinkMaxBurstBytes> chips{};
        uint8_t bytes{0};
        uint64_t tx_at_us{0};
        uint64_t first_try_us{0};
        uint32_t air_us{0};
        int aircraft{0};
        bool has_ages{false};
        std::array<int32_t, uplink::RelayTable::kBatchTargets> age_ms{};
    };

    struct Second {
        uint64_t edge_us{0};
        uint64_t next_us{0};
        int packets{0};
    };

    bool gate_open(const GnssService& gnss, bool list_fresh, uint32_t now_ms) const;
    void open_second(uint64_t edge_us);
    bool compose(Burst& burst, const GnssService& gnss, uint32_t now_ms);
    bool compose_traffic(Burst& burst, const UtcInstant& sent_at,
                         const uplink::StationPosition& position);
    bool compose_callsigns(Burst& burst, const UtcInstant& sent_at,
                           const uplink::StationPosition& position, uint32_t now_ms);
    Status arm(const Burst& burst);
    void defer(const events::RfEvent& event, uint64_t now_us);
    void settle(uint64_t end_us);
    void count_sent(uint32_t now_ms);
    void spend(uint32_t now_ms);
    void publish(uint32_t now_ms);
    uint64_t last_tx_us(uint32_t air_us) const;
    uint32_t draw(uint32_t units);

    ports::Rf& rf_;
    ports::Random& random_;
    uplink::RelayTable& table_;
    int8_t radio_ceiling_dbm_;

    timing::AirTime air_time_{uplink::kBandODutyCyclePermille};
    RelayState state_{};
    MinuteCount sent_{};
    bool activated_{false};
    uint32_t station_address_{0};

    std::array<Burst, 2> bursts_{};
    size_t flying_{0};
    bool pending_{false};
    Second second_{};

    std::array<int32_t, kAgeSamples> ages_ms_{};
    size_t ages_{0};
    size_t next_age_{0};

    uint32_t begun_ms_{0};
    uint32_t sent_ms_{0};
    std::optional<uint32_t> callsign_burst_ms_{};
};

}

#endif

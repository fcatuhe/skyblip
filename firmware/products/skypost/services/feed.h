#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_FEED_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_FEED_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/crypto/ed25519.h"
#include "core/uplink/callsign_directory.h"
#include "core/uplink/not_tracked.h"
#include "core/uplink/relay_table.h"
#include "ports/station_network.h"
#include "products/skypost/minute_count.h"
#include "products/skypost/settings.h"
#include "products/skypost/state.h"
#include "protocols/adsbfi/frame.h"

namespace skyblip::skypost {

class FeedService {
   public:
    static constexpr uint32_t kKeepalivePeriodMs = 600000;
    static constexpr uint32_t kReconnectPeriodMs = 10000;
    static constexpr uint32_t kSilenceCeilingMs = 60000;
    static constexpr uint32_t kFilterMoveCeilingM = 1000;
    static constexpr uint32_t kAdsbFiPeriodMs = 5000;
    static constexpr uint32_t kAdsbFiAnswerCeilingMs = 10000;
    static constexpr uint32_t kAdsbFiLiveCeilingMs = 15000;
    static constexpr uint32_t kListRefreshPeriodMs = 86400000;
    static constexpr uint32_t kListRetryPeriodMs = 60000;
    static constexpr uint32_t kCallsignQueryFloorMs = 2000;
    static constexpr uint32_t kCallsignQueryRetryPeriodMs = 30000;
    static constexpr int kMaxLinesPerPass = 32;

    struct Links {
        ports::WifiLink& wifi;
        ports::FeedTransport& ogn;
        ports::FeedTransport* adsbfi;
        ports::OtaTransport& server;
    };

    FeedService(const Links& links, const crypto::Ed25519::PublicKey& server_key,
                uplink::RelayTable& table)
        : links_(links), server_key_(server_key), table_(table) {}

    Status configure(const Settings& settings);
    void tick(uint32_t now_ms, const GnssState& gnss, const std::optional<UtcInstant>& utc);

    const FeedState& state() const { return state_; }
    const uplink::NotTrackedList& not_tracked() const { return not_tracked_; }
    ListState list(const std::optional<UtcInstant>& utc) const;

   private:
    static constexpr size_t kLineBytes = 512;
    static constexpr size_t kFilterBytes = 80;
    static constexpr size_t kAnswerBytes = 65536;
    static constexpr int kAnswerAircraft = 64;

    struct Moment {
        uint32_t now_ms;
        const uplink::StationPosition& position;
        int32_t geoid_separation_m;
        const std::optional<UtcInstant>& utc;
    };

    void tick_ogn(const Moment& moment);
    void connect_ogn(const Moment& moment);
    void read_ogn(const Moment& moment);
    void relay_ogn_line(size_t bytes, const Moment& moment);
    void tick_adsbfi(const Moment& moment);
    void request_adsbfi(const Moment& moment);
    void read_adsbfi(const Moment& moment);
    void relay_adsbfi_answer(size_t bytes, const Moment& moment);
    void relay(const model::AircraftObservation& observation, const Moment& moment,
               const UtcInstant& utc, const char* callsign = nullptr);
    void tick_list(uint32_t now_ms);
    void tick_callsigns(uint32_t now_ms);
    void finish_list(uint32_t now_ms);
    void retry_list(uint32_t now_ms);
    void leave_feeds();

    Links links_;
    const crypto::Ed25519::PublicKey& server_key_;
    uplink::RelayTable& table_;
    Settings settings_{};
    FeedState state_{};
    MinuteCount aircraft_{};

    std::array<char, kLineBytes> line_{};
    uplink::StationPosition filter_centre_{};
    std::optional<uint32_t> ogn_tried_ms_{};
    uint32_t ogn_heard_ms_{0};
    uint32_t ogn_kept_ms_{0};
    bool ogn_open_{false};

    std::array<char, kAnswerBytes> answer_{};
    std::array<adsbfi::Record, kAnswerAircraft> records_{};
    std::optional<uint32_t> adsbfi_asked_ms_{};
    std::optional<uint32_t> adsbfi_answered_ms_{};
    bool adsbfi_waiting_{false};

    uplink::NotTrackedList not_tracked_{};
    std::array<uint8_t, uplink::NotTrackedList::kMaxBytes + 1> list_{};
    size_t list_bytes_{0};
    std::optional<uint32_t> list_done_ms_{};
    uint32_t list_rest_ms_{0};

    std::array<uint32_t, uplink::kCallsignQueryMaxIds> query_ids_{};
    size_t query_count_{0};
    std::optional<uint32_t> callsigns_done_ms_{};
    uint32_t callsigns_rest_ms_{0};
};

}

#endif

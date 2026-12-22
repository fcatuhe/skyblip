#ifndef SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_SERVICES_PEER_H
#define SKYBLIP_PRODUCTS_SKYBLIP_BRAVO_SERVICES_PEER_H

#include <array>
#include <cstdint>
#include <optional>

#include "core/comms/link_sessions.h"
#include "core/comms/peer.h"
#include "core/events/central.h"
#include "ports/adsb_receiver.h"
#include "products/common/services/alarm.h"
#include "products/common/services/config_service.h"
#include "products/skyblip_bravo/bearingless_pacer.h"
#include "products/skyblip_bravo/gate_reference.h"
#include "products/skyblip_bravo/observation_pacer.h"
#include "products/skyblip_bravo/own_transponder.h"
#include "products/skyblip_bravo/pairing.h"
#include "products/skyblip_bravo/settings.h"
#include "products/skyblip_bravo/transponders.h"
#include "runtime/service.h"

namespace skyblip::bravo {

class PeerService : public runtime::Service {
   public:
    static constexpr uint32_t kHealthPeriodMs = 1000;
    static constexpr uint32_t kAcceptanceWindowMs = 60000;
    static constexpr uint32_t kCallMaxAgeMs = 3000;

    PeerService(runtime::Context& context, Settings& settings, common::ConfigService& config,
                const ports::AdsbReceiver& receiver, GateReference& gate,
                const OwnTransponder& own_transponder, const Transponders& transponders,
                const common::AlarmService& alarm)
        : runtime::Service(context),
          settings_(settings),
          config_(config),
          receiver_(receiver),
          gate_(gate),
          own_transponder_(own_transponder),
          transponders_(transponders),
          alarm_(alarm) {}

    Status setup() override;
    void tick(uint32_t now_ms) override;
    uint32_t due_in_ms(uint32_t now_ms) const override;

    bool answer(uint32_t now_ms);
    bool take_power_off_request();
    void request_power_off() { power_off_owed_ = true; }
    void drive_power_off(uint32_t now_ms);
    std::optional<uint16_t> accepting() const {
        return acceptance_ ? std::optional<uint16_t>(acceptance_->tag) : std::nullopt;
    }
    bool requested() const { return pairing_.requested(); }
    std::optional<events::BluetoothAddress> requester() const { return pairing_.requester(); }
    bool paired() const { return pairing_.pinned(); }
    uint32_t boot_epoch() const { return boot_epoch_; }
    uint32_t refused() const { return refused_; }
    uint32_t dropped() const { return dropped_; }

   private:
    struct Go {
        events::Peer peer{};
        events::BluetoothAddress address{};
        bool asked{false};
        bool used{false};
        bool claimed_pin{false};
    };

    struct Acceptance {
        uint16_t tag{0};
        uint32_t since_ms{0};
    };

    struct Following {
        events::BluetoothAddress go{};
        annunciation::Call call{};
        uint32_t boot_epoch{0};
        uint32_t heard_ms{0};
    };

    void forget_gone();
    void accept(uint32_t now_ms);
    void ask(Go& go, uint32_t now_ms);
    void hear_claim(const comms::PeerClaim& claim, uint32_t now_ms);
    bool pinned_go_connected() const;
    void follow(const events::BluetoothAddress& go, const comms::PeerClaim& claim, uint32_t now_ms);
    void expire_call(uint32_t now_ms);
    bool follows(const events::BluetoothAddress& go) const;
    std::optional<uint32_t> dismissal() const;
    void take(const events::RxFrame& frame, uint32_t now_ms);
    Go* go_of(const events::RxFrame& frame, bool& new_connection);
    void keep_pin();
    void adopt_aircraft_address(uint32_t aircraft_address);
    void describe_self(comms::PeerHealth& health, uint32_t now_ms) const;
    comms::PeerHealth build_health(const GateChoice& choice, std::optional<comms::UtcSource> source,
                                   uint32_t now_ms) const;
    static std::optional<comms::BravoPosition> position_of(const model::Ownship& own,
                                                           uint32_t now_ms);
    Status send_health_to(const Go& go, const comms::PeerHealth& health);
    void send_health(const GateChoice& choice, std::optional<comms::UtcSource> source,
                     uint32_t now_ms);
    void send_observations(const GateChoice& choice, bool utc_valid, uint32_t now_ms);
    void serve(int slot, const traffic::Target& target,
               std::array<bool, ObservationPacer::kRecipients>& blocked, uint32_t now_ms);
    void send_bearingless(const GateChoice& choice, bool utc_valid, uint32_t now_ms);
    void serve_bearingless(int slot, const Transponders::Transponder& transponder,
                           std::array<bool, ObservationPacer::kRecipients>& blocked,
                           uint32_t now_ms);
    Status deliver(const ConstByteSpan& frame, int seat,
                   std::array<bool, ObservationPacer::kRecipients>& blocked);

    Settings& settings_;
    common::ConfigService& config_;
    const ports::AdsbReceiver& receiver_;
    GateReference& gate_;
    const OwnTransponder& own_transponder_;
    const Transponders& transponders_;
    const common::AlarmService& alarm_;
    Pairing pairing_{settings_.peer};
    ObservationPacer pacer_{};
    BearinglessPacer bearingless_pacer_{};
    std::array<Go, ObservationPacer::kRecipients> gos_{};
    PeerPin kept_{};
    std::optional<Following> following_{};
    std::optional<uint32_t> dismissed_told_{};
    std::optional<Acceptance> acceptance_{};
    uint32_t boot_epoch_{0};
    uint32_t sequence_{0};
    int next_target_{0};
    int next_bearingless_{0};
    uint32_t health_sent_ms_{0};
    uint32_t refused_{0};
    uint32_t dropped_{0};
    bool health_owed_{true};
    bool observed_{false};
    bool peer_power_off_requested_{false};
    bool power_off_owed_{false};
};

}

#endif

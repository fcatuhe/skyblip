#ifndef SKYBLIP_PRODUCTS_SKYPOST_PRODUCT_H
#define SKYBLIP_PRODUCTS_SKYPOST_PRODUCT_H

#include <cstdint>
#include <optional>

#include "core/bus/bus.h"
#include "core/crypto/ed25519.h"
#include "core/identity/variant.h"
#include "core/power/reset_reason.h"
#include "core/uplink/relay_table.h"
#include "ports/clock.h"
#include "ports/dfu.h"
#include "ports/display.h"
#include "ports/flash_region.h"
#include "ports/identity.h"
#include "ports/kvstore.h"
#include "ports/link.h"
#include "ports/power_manager.h"
#include "ports/random.h"
#include "ports/rf.h"
#include "ports/station_network.h"
#include "products/common/prompt_answer.h"
#include "products/skypost/services/activation.h"
#include "products/skypost/services/feed.h"
#include "products/skypost/services/gnss.h"
#include "products/skypost/services/link.h"
#include "products/skypost/services/power.h"
#include "products/skypost/services/screen.h"
#include "products/skypost/services/update.h"
#include "products/skypost/services/uplink.h"
#include "products/skypost/settings.h"
#include "products/skypost/state.h"
#include "ui/canvas.h"

namespace skyblip::skypost {

struct StationBus : bus::Bus {
    bus::RfQueue rf;
};

struct StationPorts {
    ports::Clock& clock;
    ports::Random& random;
    ports::Rf& rf;
    ports::Link& link;
    ports::PowerManager& power_manager;
    ports::WifiLink& wifi;
    ports::FeedTransport& ogn;
    ports::FeedTransport* adsbfi;
    ports::OtaTransport& server;
    ports::Dfu& dfu;
    ports::FlashRegion& staging;
    ports::KeyValueStore& key_value;
    ports::Display* display;
    ports::Identity& identity;
};

struct BoardFigures {
    int8_t radio_ceiling_dbm;
    identity::Variant variant;
    PackFigures pack;
};

template <class BoardProfile>
constexpr BoardFigures figures_of() {
    return {BoardProfile::kRadioCeilingDbm,
            BoardProfile::kVariant,
            {BoardProfile::kPack, BoardProfile::kPackMah, BoardProfile::kTypicalDrawMa}};
}

class Station : private StationControl {
   public:
    static constexpr uint32_t kRebootSettleMs = 500;

    Station(const StationPorts& station_ports, StationBus& station_bus, const BoardFigures& figures,
            ui::Canvas& canvas);

    [[nodiscard]] bool apply(const Settings& settings);
    void begin(uint32_t now_ms, power::ResetReason reset_reason,
               std::optional<ports::ImageVersion> rolled_back = std::nullopt);
    void run_pass(uint32_t now_ms, const PpsReading& pps);

    bool may_feed_watchdog() const { return !update_.rollback_requested(); }

    Status challenge(uint32_t now_ms, ChallengeReply& out) {
        return activation_.challenge(now_ms, out);
    }
    Status register_unit(uint32_t now_ms, const identity::Nonce& server_nonce,
                         const crypto::Ed25519::Signature& server_signature,
                         RegistrationReply& out) {
        return activation_.register_unit(now_ms, server_nonce, server_signature, out);
    }
    Status unlock(uint32_t now_ms, uint16_t serial,
                  const crypto::Ed25519::Signature& server_signature);
    Status attest(const identity::Nonce& server_nonce, AttestationReply& out) const {
        return activation_.attest(server_nonce, out);
    }
    Status identity(IdentityReply& out) const { return activation_.identity(out); }
    int handle_identity_frame(ConstByteSpan request, uint32_t now_ms, ByteSpan reply);
    const ActivationService& activation() const { return activation_; }
    const LinkService& link() const { return link_; }
    const UpdateService& update() const { return update_; }
    const Settings& settings() const { return settings_; }

    const StationSnapshot& snapshot() const { return snapshot_; }
    RelayStatusReason status() const { return relay_status(snapshot_); }
    const ScreenService& screen() const { return screen_; }

   private:
    bool apply_settings(const Settings& settings) override { return apply(settings); }
    void on_activated() override;
    void load_settings();
    void sync_prompt(uint32_t now_ms);
    void take_events(uint32_t now_ms, uint64_t now_us);
    void switch_off(uint32_t now_ms);
    void reboot(uint32_t now_ms);
    void publish(uint32_t now_ms, const std::optional<UtcInstant>& utc);
    void describe_station();

    StationPorts ports_;
    StationBus& bus_;
    uplink::RelayTable table_{};
    Settings settings_{};

    ActivationService activation_;
    GnssService gnss_{};
    PowerService power_;
    FeedService feed_;
    UplinkService uplink_;
    UpdateService update_;
    LinkService link_;
    ScreenService screen_;

    StationSnapshot snapshot_{};
    common::PromptAnswer prompt_answer_{};
    PromptKind prompt_{PromptKind::None};
    uint32_t prompts_staged_{0};
    bool prompt_shown_{false};
    std::optional<uint32_t> reboot_requested_ms_{};
    power::ResetReason reset_reason_{power::ResetReason::Unknown};
    uint32_t begun_ms_{0};
    bool halted_{false};
    bool rebooting_{false};
};

template <class BoardProfile>
class Product {
   public:
    using Glass = ui::Bitmap<BoardProfile::kDisplayWidth, BoardProfile::kDisplayHeight>;

    Product(const StationPorts& station_ports, StationBus& station_bus)
        : station_(station_ports, station_bus, figures_of<BoardProfile>(), canvas_) {}

    [[nodiscard]] bool apply(const Settings& settings) { return station_.apply(settings); }
    void begin(uint32_t now_ms, power::ResetReason reset_reason,
               std::optional<ports::ImageVersion> rolled_back = std::nullopt) {
        station_.begin(now_ms, reset_reason, rolled_back);
    }
    void run_pass(uint32_t now_ms, const PpsReading& pps) { station_.run_pass(now_ms, pps); }

    bool may_feed_watchdog() const { return station_.may_feed_watchdog(); }
    Status challenge(uint32_t now_ms, ChallengeReply& out) {
        return station_.challenge(now_ms, out);
    }
    Status register_unit(uint32_t now_ms, const identity::Nonce& server_nonce,
                         const crypto::Ed25519::Signature& server_signature,
                         RegistrationReply& out) {
        return station_.register_unit(now_ms, server_nonce, server_signature, out);
    }
    Status unlock(uint32_t now_ms, uint16_t serial,
                  const crypto::Ed25519::Signature& server_signature) {
        return station_.unlock(now_ms, serial, server_signature);
    }
    Status attest(const identity::Nonce& server_nonce, AttestationReply& out) const {
        return station_.attest(server_nonce, out);
    }
    Status identity(IdentityReply& out) const { return station_.identity(out); }
    int handle_identity_frame(ConstByteSpan request, uint32_t now_ms, ByteSpan reply) {
        return station_.handle_identity_frame(request, now_ms, reply);
    }
    const ActivationService& activation() const { return station_.activation(); }
    const LinkService& link() const { return station_.link(); }
    const UpdateService& update() const { return station_.update(); }
    const Settings& settings() const { return station_.settings(); }
    const StationSnapshot& snapshot() const { return station_.snapshot(); }
    RelayStatusReason status() const { return station_.status(); }
    const ScreenService& screen() const { return station_.screen(); }
    const Glass& canvas() const { return canvas_; }

   private:
    Glass canvas_{};
    Station station_;
};

}

#endif

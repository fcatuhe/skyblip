#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_LINK_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_LINK_H

#include <cstdint>
#include <optional>

#include "core/comms/identity_link.h"
#include "core/comms/install_trust.h"
#include "core/comms/link_registry.h"
#include "core/dfu/update.h"
#include "core/events/link.h"
#include "core/identity/unit.h"
#include "core/identity/variant.h"
#include "core/settings/address.h"
#include "core/settings/blob.h"
#include "ports/dfu.h"
#include "ports/identity.h"
#include "ports/kvstore.h"
#include "ports/link.h"
#include "ports/random.h"
#include "products/common/services/config_service.h"
#include "products/skypost/services/power.h"
#include "products/skypost/services/update.h"
#include "products/skypost/settings.h"
#include "products/skypost/settings_store.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

int format_station_status(const StationSnapshot& snapshot, uint8_t* out, int capacity);

class LinkService : private common::ConfigHooks {
   public:
    static constexpr uint32_t kPromptCeilingMs = common::kPromptCeilingMs;
    static constexpr uint32_t kUploadWindowMs = 600000;
    static constexpr uint32_t kAdvertiseRetryPeriodMs = 2000;
    static constexpr int kConfigFrameBytes = SettingsStore::kConfigFrameBytes;
    static constexpr int kIdentityFrameBytes = comms::IdentityLink::kIdentityFrameBytes + 6;
    static constexpr uint8_t kBatteryPushStepPercent = 5;
    static constexpr uint8_t kDownloadPushStepPercent = 5;
    static constexpr const char* kSettingsKey = SettingsStore::kSettingsKey;
    static constexpr const char* kPriorSettingsKey = SettingsStore::kPriorSettingsKey;
    static constexpr const char* kLegacySettingsKey = SettingsStore::kLegacySettingsKey;
    static constexpr const char* kBrowsersKey = "browsers";
    static constexpr const char* kProductName = "skyPost Deck";

    LinkService(ports::Link& link, ports::Dfu& dfu, ports::KeyValueStore& key_value,
                ports::Identity& identity, ports::Random& random, identity::Variant variant,
                const PowerService& power, UpdateService& update, Settings& settings,
                const StationSnapshot& snapshot, StationControl& control);

    void load_boot();
    void begin(uint32_t now_ms);
    void resume_replies(uint32_t now_ms);
    void tick(uint32_t now_ms);
    void notify_status(uint32_t now_ms);
    void on_link_up(const events::LinkUp& event);
    void on_link_down(const events::LinkDown& event);
    void on_rx(const events::RxFrame& frame, uint32_t now_ms);
    void confirm();
    void cancel();
    void refresh_advertising(uint32_t now_ms);

    PromptKind prompt() const;
    uint32_t prompts_staged() const { return config_.prompts_staged(); }
    const char* prompt_detail() const;
    bool upload_allowed() const { return config_.upload_allowed(); }
    bool replying() const { return config_.replying(); }
    bool from_live_connection(const events::RxFrame& frame) const {
        return config_.from_live_connection(frame);
    }
    bool link_up() const { return config_.link_up(); }
    uint32_t link_drops() const { return config_.link_drops(); }

    bool activated() const { return identity_.activated(); }
    std::optional<uint16_t> serial() const { return unit_.activation().serial; }
    settings::AirAddress address() const { return unit_.activation().address(); }
    static dfu::Product product() { return dfu::Product::Skypost; }
    identity::Variant variant() const { return variant_; }
    const identity::Unit& unit() const { return unit_; }
    settings::Fallback settings_fallback() const { return store_.fallback(); }

    common::ConfigService& config() { return config_; }
    const common::ConfigService& config() const { return config_; }

   private:
    struct StationStatusKey {
        RelayStatusReason relay{RelayStatusReason::TxOffNoPps};
        power::PowerLevel power_level{power::PowerLevel::Unknown};
        bool power_read{false};
        bool external_power{false};
        bool charging{false};
        bool percent_valid{false};
        uint8_t battery_bucket{0};
        ports::WifiStatus wifi{ports::WifiStatus::Disconnected};
        ports::WifiJoinError wifi_join_error{ports::WifiJoinError::None};
        FeedSource feed_source{FeedSource::Ogn};
        bool ogn_connected{false};
        bool adsbfi_connected{false};
        ports::FeedError feed_error{ports::FeedError::None};
        bool gnss_fix{false};
        bool pps_locked{false};
        bool radio_healthy{false};
        bool airtime_left{true};
        bool list_loaded{false};
        bool list_fresh{false};
        int aircraft{0};
        UpdateStage update_stage{UpdateStage::UpToDate};
        uint8_t update_progress_bucket{0};
        bool update_checked{false};

        bool operator==(const StationStatusKey&) const = default;
    };

    static StationStatusKey status_key_of(const StationSnapshot& snapshot);
    static common::ConfigPolicy station_policy();

    int format_station_status(uint8_t* out, int capacity) override;
    void on_station_status_sent() override;
    bool reserve_staging() override;
    void release_staging() override;
    bool install_staged(const ports::ImageVersion& version) override;
    void on_unlocked() override;

    void advertise(uint32_t now_ms);
    void sync_state();
    void publish_upload_verdict();
    void load_browsers();
    void adopt_install_trust();
    void drain_browsers();
    void drain_install_trust();

    static_assert(comms::ConfigChannel::kHeldFrameBytes >= kConfigFrameBytes,
                  "a config frame must be holdable");
    static_assert(comms::ConfigChannel::kHeldFrameBytes >= comms::kSmallestSupportedPayloadBytes,
                  "a station status frame must be holdable");

    ports::Link& link_;
    ports::Dfu& dfu_;
    ports::KeyValueStore& key_value_;
    identity::Variant variant_;
    const PowerService& power_;
    UpdateService& update_;
    const StationSnapshot& snapshot_;
    StationControl& control_;

    identity::Unit unit_;
    comms::IdentityLink identity_;
    SettingsStore store_;
    common::ConfigService config_;
    comms::InstallTrust install_trust_{};

    mutable char dfu_detail_[dfu::kVersionTextBytes]{};
    std::optional<StationStatusKey> last_status_{};
    bool status_push_due_{false};
    uint32_t now_ms_{0};
    bool advertised_{false};
    bool advertise_asked_{false};
    uint32_t advertise_asked_ms_{0};
};

}

#endif

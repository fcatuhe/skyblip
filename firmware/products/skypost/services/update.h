#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_UPDATE_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_UPDATE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/dfu/install_report.h"
#include "core/dfu/install_store.h"
#include "core/dfu/product_check.h"
#include "core/dfu/update.h"
#include "core/power/reset_reason.h"
#include "core/util/sha256.h"
#include "ports/dfu.h"
#include "ports/flash_region.h"
#include "ports/kvstore.h"
#include "ports/station_network.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

struct StationHealth {
    bool wifi_connected{false};
    bool feed_connected{false};
    bool gnss_heard{false};
    bool pps_locked{false};
    bool radio_healthy{false};
    bool display_presented{true};

    bool hardware_proven() const { return gnss_heard && radio_healthy && display_presented; }
    bool proven() const {
        return hardware_proven() && wifi_connected && feed_connected && pps_locked;
    }
};

struct InstallTerms {
    uint32_t idle_ms{0};
    bool power_allows{false};
};

class UpdateService {
   public:
    static constexpr uint32_t kUpdateCheckPeriodMs = 21600000;
    static constexpr uint32_t kUpdateRetryPeriodMs = 600000;
    static constexpr uint32_t kIdleBeforeInstallMs = 900000;
    static constexpr uint32_t kConfirmCeilingMs = 600000;
    static constexpr int kMaxConfirmAttempts = 3;
    static constexpr const char* kOtaTrialKey = "update.ota";

    UpdateService(ports::OtaTransport& server, ports::Dfu& dfu, ports::FlashRegion& staging,
                  ports::KeyValueStore& key_value)
        : server_(server), dfu_(dfu), staging_(staging), key_value_(key_value) {}

    void begin(uint32_t now_ms, power::ResetReason reset_reason = power::ResetReason::Unknown,
               std::optional<ports::ImageVersion> rolled_back = std::nullopt);
    void tick(uint32_t now_ms, const StationHealth& health, const InstallTerms& terms);
    [[nodiscard]] bool reserve_staging();
    void release_staging() { staging_reserved_ = false; }
    bool install_staged(const ports::ImageVersion& version, bool from_ota = false);

    const UpdateState& state() const { return state_; }
    const ports::ImageVersion& running() const { return running_; }
    std::optional<ports::ImageVersion> refused_version() const { return refused_version_; }
    dfu::ImageState image_state() const { return installs_.image_state(); }
    const std::optional<dfu::UpdateRecord>& update_record() const { return installs_.record(); }
    const std::optional<dfu::InstallReport>& install_report() const { return installs_.report(); }
    bool rollback_requested() const { return state_.stage == UpdateStage::RollingBack; }
    bool reboot_requested() const { return state_.stage == UpdateStage::Rebooting; }
    void reboot() { dfu_.trigger(); }

   private:
    static constexpr size_t kChunkBytes = 1024;
    static constexpr size_t kWriteAlignBytes = 16;
    static_assert(kChunkBytes % kWriteAlignBytes == 0, "a full chunk needs no padding");

    void prove(uint32_t now_ms, const StationHealth& health);
    bool writes_staging() const;
    void check(uint32_t now_ms);
    void judge(const ports::UpdateManifest& offered, uint32_t now_ms);
    void download(uint32_t now_ms);
    bool admit_chunk();
    bool store_chunk();
    void verify(uint32_t now_ms);
    void yield_staging();
    void request_install(uint32_t now_ms);
    void rest(UpdateStage stage, uint32_t now_ms, uint32_t rest_ms);
    void publish(uint32_t now_ms);
    uint32_t staging_bytes() const { return staging_.sector_bytes() * staging_.sector_count(); }

    ports::OtaTransport& server_;
    ports::Dfu& dfu_;
    ports::FlashRegion& staging_;
    ports::KeyValueStore& key_value_;

    UpdateState state_{};
    ports::ImageVersion running_{};
    bool running_known_{false};
    std::optional<dfu::ImageClass> running_class_{};
    dfu::ProductCheck product_check_{};
    dfu::InstallStore installs_{};
    uint32_t booted_ms_{0};
    int confirm_attempts_{0};

    std::optional<uint32_t> checked_ms_{};
    std::optional<uint32_t> rested_ms_{};
    uint32_t rest_ms_{0};
    std::optional<ports::ImageVersion> refused_version_{};

    ports::UpdateManifest manifest_{};
    std::array<uint8_t, kChunkBytes> chunk_{};
    size_t filled_bytes_{0};
    uint32_t stored_bytes_{0};
    uint32_t hashed_bytes_{0};
    Sha256 hash_{};
    bool staging_reserved_{false};
    bool ota_trial_{false};
};

}

#endif

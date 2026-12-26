#ifndef SKYBLIP_PRODUCTS_SKYPOST_SERVICES_LINK_H
#define SKYBLIP_PRODUCTS_SKYPOST_SERVICES_LINK_H

#include <cstdint>
#include <optional>

#include "core/comms/config.h"
#include "core/comms/link_registry.h"
#include "core/comms/link_sessions.h"
#include "core/dfu/install_report.h"
#include "core/events/link.h"
#include "core/util/cbor.h"
#include "ports/dfu.h"
#include "ports/kvstore.h"
#include "ports/link.h"
#include "products/skypost/services/activation.h"
#include "products/skypost/services/power.h"
#include "products/skypost/services/update.h"
#include "products/skypost/settings.h"
#include "products/skypost/state.h"

namespace skyblip::skypost {

class StationControl {
   public:
    virtual ~StationControl() = default;
    virtual bool apply_settings(const Settings& settings) = 0;
    virtual void on_activated() = 0;
};

class LinkService {
   public:
    static constexpr uint32_t kPromptCeilingMs = 30000;
    static constexpr uint32_t kUploadWindowMs = 600000;
    static constexpr uint32_t kAdvertiseRetryPeriodMs = 2000;
    static constexpr int kConfigFrameBytes = 256;
    static constexpr const char* kSettingsKey = "skypost_cfg";
    static constexpr const char* kProductName = "skyPost Deck";

    LinkService(ports::Link& link, ports::Dfu& dfu, ports::KeyValueStore& key_value,
                ActivationService& activation, const PowerService& power, UpdateService& update,
                const Settings& settings, StationControl& control)
        : link_(link),
          channel_(link, link_drops_),
          dfu_(dfu),
          key_value_(key_value),
          activation_(activation),
          power_(power),
          update_(update),
          settings_(settings),
          control_(control) {}

    void begin(uint32_t now_ms);
    void resume_replies(uint32_t now_ms);
    void tick(uint32_t now_ms);
    void on_link_up(const events::LinkUp& event);
    void on_link_down(const events::LinkDown& event);
    void on_rx(const events::RxFrame& frame, uint32_t now_ms);
    void confirm();
    void cancel();
    void refresh_advertising(uint32_t now_ms);

    PromptKind prompt() const { return prompt_; }
    uint32_t prompts_staged() const { return prompts_staged_; }
    const char* prompt_detail() const { return prompt_detail_; }
    bool upload_allowed() const { return upload_window_open_; }
    bool replying() const { return channel_.replying(); }
    bool from_live_connection(const events::RxFrame& frame) const {
        return channel_.from_live_connection(frame);
    }
    bool link_up() const { return channel_.link_up(); }
    uint32_t link_drops() const { return link_drops_; }

   private:
    bool is_usb(const events::Peer& peer) const { return channel_.is_wired(peer); }

    static bool answers(link::Command command);
    void advertise(uint32_t now_ms);
    void close_upload_gate();
    void close_upload_window();
    void open_upload_window(uint32_t now_ms);
    bool awaits_landing() const { return upload_window_open_ && dfu_.upload_finished(); }
    void forget_holder();
    bool prompt_refused();
    std::optional<link::Reason> dfu_refusal(const ports::ImageVersion& version) const;
    void stage(PromptKind kind, link::Reason reason, const char* detail);
    void clear_prompt();
    void handle_identity(const events::Peer& peer);
    void handle_get();
    void handle_defaults();
    void handle_status();
    void handle_update();
    void handle_install_report();
    void handle_set(const cbor::Reader& reader);
    void handle_dfu(const cbor::Reader& reader);
    void handle_challenge();
    void handle_register(const cbor::Reader& reader);
    void handle_unlock(const cbor::Reader& reader);
    void handle_attest(const cbor::Reader& reader);
    void apply_set(const Settings& candidate);
    void complete_register();
    void install_received_image();
    void refuse_landing(link::Reason reason);
    int format_update(uint8_t* out, int capacity) const;

    ports::Link& link_;
    uint32_t link_drops_{0};
    comms::ConfigChannel channel_;
    ports::Dfu& dfu_;
    ports::KeyValueStore& key_value_;
    ActivationService& activation_;
    const PowerService& power_;
    UpdateService& update_;
    const Settings& settings_;
    StationControl& control_;

    PromptKind prompt_{PromptKind::None};
    uint32_t prompts_staged_{0};
    uint32_t prompt_since_ms_{0};
    char prompt_detail_[sizeof(StationSnapshot::prompt_detail)]{};
    Settings pending_set_{};
    ports::ImageVersion requested_version_{};
    ports::ImageVersion approved_version_{};
    events::Peer upload_peer_{0, 0};
    bool upload_window_open_{false};
    bool refused_on_device_{false};
    std::optional<link::Reason> refusal_owed_{};
    uint32_t upload_window_opened_ms_{0};
    std::optional<dfu::Landing> landing_{};

    bool advertised_{false};
    bool advertise_asked_{false};
    uint32_t advertise_asked_ms_{0};
};

}

#endif

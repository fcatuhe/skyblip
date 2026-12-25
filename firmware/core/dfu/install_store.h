#ifndef SKYBLIP_CORE_DFU_INSTALL_STORE_H
#define SKYBLIP_CORE_DFU_INSTALL_STORE_H

#include <optional>

#include "core/dfu/install_report.h"
#include "core/dfu/update.h"
#include "core/power/reset_reason.h"
#include "ports/dfu.h"
#include "ports/kvstore.h"

namespace skyblip::dfu {

struct SwapStorage {
    bool update_written{false};
    bool report_failed{false};
};

class InstallStore {
   public:
    static constexpr const char* kUpdateKey = "update";
    static constexpr const char* kReportKey = "install.report";

    bool load_boot(ports::KeyValueStore* key_value, ports::Dfu* dfu,
                   power::ResetReason reset_reason);
    SwapStorage record_swap(ports::KeyValueStore* key_value, ports::Dfu& dfu,
                            const ports::SwapRequest& request,
                            std::optional<ports::ImageVersion> target = std::nullopt,
                            bool keep_without_storage = false);
    bool note_proof(ports::KeyValueStore* key_value, Proof reached);
    void mark_confirmed(ports::KeyValueStore* key_value);
    void forget(ports::KeyValueStore* key_value);

    bool confirmed() const { return confirmed_; }
    ImageState image_state() const { return image_state_; }
    const std::optional<UpdateRecord>& record() const { return record_; }
    const std::optional<InstallReport>& report() const { return report_; }
    const InstallReport* report_pointer() const { return report_ ? &*report_ : nullptr; }

   private:
    bool write_report(ports::KeyValueStore* key_value);

    bool confirmed_{true};
    ImageState image_state_{ImageState::Confirmed};
    std::optional<UpdateRecord> record_{};
    std::optional<InstallReport> report_{};
};

}

#endif

#include "products/common/services/config_link.h"

namespace skyblip::common {

void ConfigLinkService::load_image_state() {
    if (image_state_loaded_) return;
    image_state_loaded_ = true;
    const bool dfu_fitted = ports::has(context_.roles.capabilities, ports::Capability::Dfu);
    ports::Dfu* dfu = dfu_fitted ? &context_.roles.dfu : nullptr;
    if (!installs_.load_boot(storage_port(), dfu, config_.reset_reason())) failed_++;
    publish_image_state();
}

void ConfigLinkService::install() {
    const ports::SwapRequest request = context_.roles.dfu.request_swap();
    record_update(request);
    context_.roles.dfu.trigger();
}

void ConfigLinkService::record_update(const ports::SwapRequest& request) {
    if (!ports::has(context_.roles.capabilities, ports::Capability::Dfu)) return;
    const dfu::SwapStorage stored =
        installs_.record_swap(storage_port(), context_.roles.dfu, request);
    if (!stored.update_written) return;
    if (stored.report_failed) failed_++;
    config_.set_install_report(installs_.report_pointer());
    keep_settings_for_a_revert();
}

void ConfigLinkService::keep_settings_for_a_revert() {
    for (int record = store_.record_count() - 1; record >= 0; record--) {
        uint8_t blob[kBlobBytes];
        const size_t length = store_.to_blob(record, blob, sizeof(blob));
        if (!blob_fits(record, length)) {
            failed_++;
            continue;
        }
        if (!is_ok(context_.roles.key_value.write(prior_key_of(record), blob, length))) continue;
        if (newer_kept_[record]) remember(record, blob, length);
    }
}

void ConfigLinkService::publish_image_state() {
    config_.set_image_state(installs_.image_state(),
                            installs_.record().value_or(dfu::UpdateRecord{}));
    config_.set_install_report(installs_.report_pointer());
}

dfu::Proof ConfigLinkService::proof() const {
    const bus::State& state = context_.state;
    if (!state.started) return dfu::Proof::Booted;
    if (state.flight.gnss_solutions == 0) return dfu::Proof::Started;
    if (!state.imu.bootable) return dfu::Proof::GnssHeard;
    if (ports::has(context_.roles.capabilities, ports::Capability::Display) &&
        !state.panel_presented)
        return dfu::Proof::HubBootable;
    return dfu::Proof::Proven;
}

void ConfigLinkService::confirm_image_once_healthy() {
    if (installs_.confirmed()) return;
    const dfu::Proof reached = proof();
    note_proof(reached);
    if (reached != dfu::Proof::Proven) return;
    if (confirm_attempts_ >= kConfirmAttempts) return;
    confirm_attempts_++;
    if (!context_.roles.dfu.confirm()) {
        note_proof(dfu::Proof::ConfirmFailed);
        return;
    }
    installs_.mark_confirmed(storage_port());
    publish_image_state();
}

void ConfigLinkService::note_proof(dfu::Proof reached) {
    if (!installs_.note_proof(storage_port(), reached)) failed_++;
    config_.set_install_report(installs_.report_pointer());
}

}

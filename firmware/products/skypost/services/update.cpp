#include "products/skypost/services/update.h"

#include <algorithm>

#include "core/dfu/update.h"

namespace skyblip::skypost {

void UpdateService::begin(uint32_t now_ms, power::ResetReason reset_reason,
                          std::optional<ports::ImageVersion> rolled_back) {
    booted_ms_ = now_ms;
    running_known_ = dfu_.running_version(running_);
    running_class_ = dfu::running_image_class(dfu_);
    state_.confirmed = dfu_.confirmed();
    state_.stage = state_.confirmed ? UpdateStage::UpToDate : UpdateStage::OnTrial;
    image_state_ = state_.confirmed ? dfu::ImageState::Confirmed : dfu::ImageState::Probation;
    refused_version_ = rolled_back;
    load_recorded();

    if (update_record_ && running_known_) {
        dfu::SlotImage running_slot{running_, {}, false};
        running_slot.hashed = dfu_.running_hash(running_slot.hash);
        std::optional<dfu::SlotImage> staged_slot{};
        dfu::SlotImage held{};
        if (dfu_.staged_version(held.version)) {
            held.hashed = dfu_.staged_hash(held.hash);
            staged_slot = held;
        }
        switch (dfu::outcome(*update_record_, running_slot, staged_slot)) {
            case dfu::Outcome::Reverted:
                if (state_.confirmed) {
                    image_state_ = dfu::ImageState::Reverted;
                    if (!refused_version_) refused_version_ = update_record_->to;
                }
                break;
            case dfu::Outcome::Refused:
                if (state_.confirmed) {
                    image_state_ = dfu::ImageState::Refused;
                    if (!refused_version_) refused_version_ = update_record_->to;
                }
                break;
            case dfu::Outcome::Landed:
                if (state_.confirmed) forget_recorded();
                break;
            case dfu::Outcome::Unrelated: forget_recorded(); break;
        }
    }
    if (install_report_) {
        install_report_->booted(!state_.confirmed, reset_reason);
        write_report();
    }
    if (!refused_version_ && state_.confirmed && running_known_) {
        ports::ImageVersion staged{};
        if (dfu_.staged_version(staged) && staged != running_) refused_version_ = staged;
    }
}

void UpdateService::load_recorded() {
    update_record_.reset();
    install_report_.reset();
    if (!key_value_.ready()) return;
    uint8_t record_blob[dfu::kUpdateRecordBytes];
    size_t record_bytes = 0;
    dfu::UpdateRecord record{};
    if (!is_ok(key_value_.read(kUpdateKey, record_blob, sizeof(record_blob), record_bytes)) ||
        !dfu::from_blob(record_blob, record_bytes, record)) {
        (void)key_value_.erase(kReportKey);
        return;
    }
    update_record_ = record;
    uint8_t report_blob[dfu::kInstallReportBytes];
    size_t report_bytes = 0;
    dfu::InstallReport report{};
    if (is_ok(key_value_.read(kReportKey, report_blob, sizeof(report_blob), report_bytes)) &&
        dfu::from_blob(report_blob, report_bytes, report))
        install_report_ = report;
}

void UpdateService::write_report() {
    if (!install_report_ || !key_value_.ready()) return;
    uint8_t blob[dfu::kInstallReportBytes];
    const size_t bytes = dfu::to_blob(*install_report_, blob, sizeof(blob));
    if (bytes > 0) (void)key_value_.write(kReportKey, blob, bytes);
}

void UpdateService::forget_recorded() {
    if (key_value_.ready()) {
        if (update_record_) (void)key_value_.erase(kUpdateKey);
        (void)key_value_.erase(kReportKey);
    }
    update_record_.reset();
    install_report_.reset();
}

void UpdateService::tick(uint32_t now_ms, const StationHealth& health, const InstallTerms& terms) {
    publish(now_ms);
    if (!state_.confirmed) {
        prove(now_ms, health);
        return;
    }
    if (local_upload_active_ || !health.wifi_connected || !running_known_) return;

    const bool may_install =
        terms.idle_ms >= kIdleBeforeInstallMs && terms.power_allows && health.proven();
    switch (state_.stage) {
        case UpdateStage::Waiting:
        case UpdateStage::Downloading:
            if (may_install) download(now_ms);
            return;
        case UpdateStage::Verifying:
            if (may_install) verify(now_ms);
            return;
        case UpdateStage::Rebooting:
        case UpdateStage::RollingBack: return;
        default: check(now_ms, terms.production_key); return;
    }
}

void UpdateService::prove(uint32_t now_ms, const StationHealth& health) {
    if (rollback_requested()) return;
    if (install_report_) {
        bool advanced = install_report_->proved(dfu::Proof::Started);
        if (health.pps_locked)
            advanced = install_report_->proved(dfu::Proof::GnssHeard) || advanced;
        if (advanced) write_report();
    }
    if (health.proven() && confirm_attempts_ < kMaxConfirmAttempts) {
        confirm_attempts_++;
        state_.confirmed = dfu_.confirm();
        if (state_.confirmed) {
            state_.stage = UpdateStage::UpToDate;
            image_state_ = dfu::ImageState::Confirmed;
            if (install_report_) install_report_->proved(dfu::Proof::Proven);
            forget_recorded();
            return;
        }
        if (install_report_ && install_report_->proved(dfu::Proof::ConfirmFailed)) write_report();
    }
    if (now_ms - booted_ms_ >= kConfirmCeilingMs) {
        state_.stage = UpdateStage::RollingBack;
        if (running_known_) refused_version_ = running_;
    }
}

void UpdateService::check(uint32_t now_ms, bool production_key) {
    if (rested_ms_ && now_ms - *rested_ms_ < rest_ms_) return;
    ports::UpdateManifest offered{};
    const Status status = server_.check_update(running_, offered);
    if (status == Status::WouldBlock) return;
    if (status == Status::NotFound) {
        checked_ms_ = now_ms;
        state_.offered.reset();
        rest(UpdateStage::UpToDate, now_ms, kUpdateCheckPeriodMs);
    } else if (!is_ok(status)) {
        rest(UpdateStage::Failed, now_ms, kUpdateRetryPeriodMs);
    } else {
        checked_ms_ = now_ms;
        judge(offered, now_ms, production_key);
    }
}

void UpdateService::judge(const ports::UpdateManifest& offered, uint32_t now_ms,
                          bool production_key) {
    state_.offered = offered.version;
    if (offered.version == running_) {
        rest(UpdateStage::UpToDate, now_ms, kUpdateCheckPeriodMs);
    } else if (dfu::version_refusal(running_, offered.version, !production_key) != nullptr) {
        rest(UpdateStage::RefusedOlder, now_ms, kUpdateCheckPeriodMs);
    } else if ((refused_version_ && offered.version == *refused_version_) ||
               offered.image_bytes == 0 || !staging_.ready() ||
               offered.image_bytes > staging_bytes()) {
        rest(UpdateStage::Failed, now_ms, kUpdateCheckPeriodMs);
    } else {
        manifest_ = offered;
        filled_bytes_ = 0;
        stored_bytes_ = 0;
        hashed_bytes_ = 0;
        hash_.reset();
        state_.stage = UpdateStage::Waiting;
    }
}

void UpdateService::download(uint32_t now_ms) {
    state_.stage = UpdateStage::Downloading;
    const size_t wanted =
        std::min<size_t>(chunk_.size(), manifest_.image_bytes - stored_bytes_) - filled_bytes_;
    const ByteSpan room = ByteSpan(chunk_).subspan(filled_bytes_, wanted);
    size_t bytes = 0;
    const Status status = server_.download_chunk(
        manifest_, stored_bytes_ + static_cast<uint32_t>(filled_bytes_), room, bytes);
    if (status == Status::WouldBlock) return;
    if (!is_ok(status) || bytes == 0 || bytes > wanted) {
        rest(UpdateStage::Failed, now_ms, kUpdateRetryPeriodMs);
        return;
    }
    filled_bytes_ += bytes;
    if (bytes < wanted) return;
    if (!admit_chunk()) {
        rest(UpdateStage::Failed, now_ms, kUpdateCheckPeriodMs);
    } else if (!store_chunk()) {
        rest(UpdateStage::Failed, now_ms, kUpdateRetryPeriodMs);
    } else if (stored_bytes_ == manifest_.image_bytes) {
        state_.stage = UpdateStage::Verifying;
    }
}

bool UpdateService::admit_chunk() {
    if (stored_bytes_ == 0)
        return product_check_.begin(chunk_.data(), filled_bytes_, manifest_.image_bytes,
                                    running_class_);
    return product_check_.admits(stored_bytes_, chunk_.data(), filled_bytes_);
}

bool UpdateService::store_chunk() {
    if (stored_bytes_ % staging_.sector_bytes() == 0 &&
        !is_ok(staging_.erase_sector(stored_bytes_ / staging_.sector_bytes())))
        return false;
    const size_t aligned =
        (filled_bytes_ + kWriteAlignBytes - 1) / kWriteAlignBytes * kWriteAlignBytes;
    std::fill(chunk_.begin() + static_cast<std::ptrdiff_t>(filled_bytes_),
              chunk_.begin() + static_cast<std::ptrdiff_t>(aligned), uint8_t{0xFF});
    if (!is_ok(staging_.write(stored_bytes_, chunk_.data(), static_cast<uint32_t>(aligned))))
        return false;
    stored_bytes_ += static_cast<uint32_t>(filled_bytes_);
    filled_bytes_ = 0;
    return true;
}

void UpdateService::verify(uint32_t now_ms) {
    const uint32_t bytes =
        std::min(static_cast<uint32_t>(chunk_.size()), manifest_.image_bytes - hashed_bytes_);
    if (!is_ok(staging_.read(hashed_bytes_, chunk_.data(), bytes))) {
        rest(UpdateStage::Failed, now_ms, kUpdateRetryPeriodMs);
        return;
    }
    hash_.update(chunk_.data(), bytes);
    hashed_bytes_ += bytes;
    if (hashed_bytes_ < manifest_.image_bytes) return;
    if (hash_.finish() == manifest_.image_sha256) {
        request_install(now_ms);
    } else {
        rest(UpdateStage::Failed, now_ms, kUpdateCheckPeriodMs);
    }
}

void UpdateService::set_local_upload_active(bool active) {
    local_upload_active_ = active;
    if (!active) return;
    if (state_.stage == UpdateStage::Waiting || state_.stage == UpdateStage::Downloading ||
        state_.stage == UpdateStage::Verifying) {
        filled_bytes_ = 0;
        stored_bytes_ = 0;
        hashed_bytes_ = 0;
        hash_.reset();
        state_.stage = UpdateStage::UpToDate;
    }
}

bool UpdateService::install_staged(const ports::ImageVersion& version) {
    const ports::SwapRequest request = dfu_.request_swap();
    record_swap(version, request);
    if (request.error != 0 || request.swap != ports::SwapType::Test) return false;
    state_.stage = UpdateStage::Rebooting;
    return true;
}

void UpdateService::request_install(uint32_t now_ms) {
    if (!install_staged(manifest_.version)) rest(UpdateStage::Failed, now_ms, kUpdateCheckPeriodMs);
}

void UpdateService::record_swap(const ports::ImageVersion& target,
                                const ports::SwapRequest& request) {
    dfu::UpdateRecord record{};
    record.from = running_;
    record.to = target;
    record.hashed = dfu_.running_hash(record.from_hash) && dfu_.staged_hash(record.to_hash);
    update_record_ = record;
    dfu::InstallReport report{};
    report.request = request;
    install_report_ = report;
    if (!key_value_.ready()) return;
    uint8_t blob[dfu::kUpdateRecordBytes];
    const size_t bytes = dfu::to_blob(record, blob, sizeof(blob));
    if (bytes > 0 && is_ok(key_value_.write(kUpdateKey, blob, bytes))) write_report();
}

void UpdateService::rest(UpdateStage stage, uint32_t now_ms, uint32_t rest_ms) {
    state_.stage = stage;
    rested_ms_ = now_ms;
    rest_ms_ = rest_ms;
}

void UpdateService::publish(uint32_t now_ms) {
    state_.checked_s_ago.reset();
    if (checked_ms_) state_.checked_s_ago = (now_ms - *checked_ms_) / 1000;
    const bool holds_image =
        manifest_.image_bytes > 0 &&
        (state_.stage == UpdateStage::Downloading || state_.stage == UpdateStage::Verifying ||
         state_.stage == UpdateStage::Rebooting);
    state_.progress_percent =
        holds_image ? static_cast<uint8_t>(uint64_t{stored_bytes_} * 100 / manifest_.image_bytes)
                    : uint8_t{0};
}

}

#include "products/skypost/services/update.h"

#include <algorithm>

#include "core/dfu/update.h"

namespace skyblip::skypost {

void UpdateService::begin(uint32_t now_ms, power::ResetReason reset_reason,
                          std::optional<ports::ImageVersion> rolled_back) {
    booted_ms_ = now_ms;
    running_known_ = dfu_.running_version(running_);
    running_class_ = dfu::running_image_class(dfu_);
    (void)installs_.load_boot(&key_value_, &dfu_, reset_reason);
    state_.confirmed = installs_.confirmed();
    state_.stage = state_.confirmed ? UpdateStage::UpToDate : UpdateStage::OnTrial;
    ota_trial_ = false;
    if (key_value_.ready()) {
        if (state_.confirmed) {
            (void)key_value_.erase(kOtaTrialKey);
        } else {
            uint8_t marker = 0;
            size_t bytes = 0;
            ota_trial_ = is_ok(key_value_.read(kOtaTrialKey, &marker, sizeof(marker), bytes)) &&
                         bytes == sizeof(marker) && marker == 1;
        }
    }
    refused_version_ = rolled_back;
    if (!refused_version_ && installs_.record() &&
        (installs_.image_state() == dfu::ImageState::Reverted ||
         installs_.image_state() == dfu::ImageState::Refused))
        refused_version_ = installs_.record()->to;
    if (!refused_version_ && state_.confirmed && running_known_) {
        ports::ImageVersion staged{};
        if (dfu_.staged_version(staged) && staged != running_) refused_version_ = staged;
    }
}

void UpdateService::tick(uint32_t now_ms, const StationHealth& health, const InstallTerms& terms) {
    publish(now_ms);
    if (!state_.confirmed) {
        prove(now_ms, health);
        return;
    }
    if (staging_reserved_ || !running_known_) return;
    if (!health.wifi_connected) {
        if (writes_staging()) rest(UpdateStage::Failed, now_ms, kUpdateRetryPeriodMs);
        return;
    }

    const bool may_install =
        terms.idle_ms >= kIdleBeforeInstallMs && terms.power_allows && health.proven();
    switch (state_.stage) {
        case UpdateStage::Waiting:
            if (may_install) download(now_ms);
            return;
        case UpdateStage::Downloading:
            if (may_install)
                download(now_ms);
            else
                yield_staging();
            return;
        case UpdateStage::Verifying:
            if (may_install)
                verify(now_ms);
            else
                yield_staging();
            return;
        case UpdateStage::Rebooting:
        case UpdateStage::RollingBack: return;
        default: check(now_ms); return;
    }
}

void UpdateService::prove(uint32_t now_ms, const StationHealth& health) {
    if (rollback_requested()) return;
    (void)installs_.note_proof(&key_value_, dfu::Proof::Started);
    if (health.gnss_heard) (void)installs_.note_proof(&key_value_, dfu::Proof::GnssHeard);
    const bool ready = ota_trial_ ? health.proven() : health.hardware_proven();
    if (ready && confirm_attempts_ < kMaxConfirmAttempts) {
        confirm_attempts_++;
        state_.confirmed = dfu_.confirm();
        if (state_.confirmed) {
            state_.stage = UpdateStage::UpToDate;
            ota_trial_ = false;
            installs_.mark_confirmed(&key_value_);
            if (key_value_.ready()) (void)key_value_.erase(kOtaTrialKey);
            return;
        }
        (void)installs_.note_proof(&key_value_, dfu::Proof::ConfirmFailed);
    }
    if (now_ms - booted_ms_ >= kConfirmCeilingMs) {
        state_.stage = UpdateStage::RollingBack;
        if (running_known_) refused_version_ = running_;
    }
}

void UpdateService::check(uint32_t now_ms) {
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
        judge(offered, now_ms);
    }
}

void UpdateService::judge(const ports::UpdateManifest& offered, uint32_t now_ms) {
    state_.offered = offered.version;
    if (offered.version == running_) {
        rest(UpdateStage::UpToDate, now_ms, kUpdateCheckPeriodMs);
    } else if (dfu::version_refusal(running_, offered.version, !dfu_.release_build()) != nullptr) {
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

void UpdateService::yield_staging() {
    filled_bytes_ = 0;
    stored_bytes_ = 0;
    hashed_bytes_ = 0;
    hash_.reset();
    product_check_ = {};
    state_.stage = UpdateStage::Waiting;
    state_.progress_percent = 0;
}

bool UpdateService::writes_staging() const {
    return state_.stage == UpdateStage::Downloading || state_.stage == UpdateStage::Verifying;
}

bool UpdateService::reserve_staging() {
    const bool swapping =
        state_.stage == UpdateStage::Rebooting || state_.stage == UpdateStage::RollingBack;
    if (!state_.confirmed || writes_staging() || swapping) return false;
    staging_reserved_ = true;
    return true;
}

bool UpdateService::install_staged(const ports::ImageVersion& version, bool from_ota) {
    if (from_ota) {
        const uint8_t marker = 1;
        if (!key_value_.ready() || !is_ok(key_value_.write(kOtaTrialKey, &marker, sizeof(marker))))
            return false;
    } else if (key_value_.ready()) {
        (void)key_value_.erase(kOtaTrialKey);
    }
    const ports::SwapRequest request = dfu_.request_swap();
    (void)installs_.record_swap(&key_value_, dfu_, request, version, true);
    if (request.error != 0 || request.swap != ports::SwapType::Test) {
        if (from_ota && key_value_.ready()) (void)key_value_.erase(kOtaTrialKey);
        return false;
    }
    state_.stage = UpdateStage::Rebooting;
    return true;
}

void UpdateService::request_install(uint32_t now_ms) {
    if (!install_staged(manifest_.version, true))
        rest(UpdateStage::Failed, now_ms, kUpdateCheckPeriodMs);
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

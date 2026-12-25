#include "core/dfu/install_store.h"

namespace skyblip::dfu {

bool InstallStore::load_boot(ports::KeyValueStore* key_value, ports::Dfu* dfu,
                             power::ResetReason reset_reason) {
    record_.reset();
    report_.reset();
    if (key_value != nullptr && key_value->ready()) {
        uint8_t record_blob[kUpdateRecordBytes];
        size_t record_bytes = 0;
        UpdateRecord parsed{};
        if (is_ok(key_value->read(kUpdateKey, record_blob, sizeof(record_blob), record_bytes)) &&
            from_blob(record_blob, record_bytes, parsed)) {
            record_ = parsed;
            uint8_t report_blob[kInstallReportBytes];
            size_t report_bytes = 0;
            InstallReport parsed_report{};
            if (is_ok(
                    key_value->read(kReportKey, report_blob, sizeof(report_blob), report_bytes)) &&
                from_blob(report_blob, report_bytes, parsed_report))
                report_ = parsed_report;
        } else {
            (void)key_value->erase(kReportKey);
        }
    }

    confirmed_ = dfu == nullptr || dfu->confirmed();
    image_state_ = confirmed_ ? ImageState::Confirmed : ImageState::Probation;

    if (record_) {
        SlotImage running{};
        if (dfu == nullptr || !dfu->running_version(running.version)) {
            forget(key_value);
        } else {
            running.hashed = dfu->running_hash(running.hash);
            std::optional<SlotImage> staged{};
            SlotImage held{};
            if (dfu->staged_version(held.version)) {
                held.hashed = dfu->staged_hash(held.hash);
                staged = held;
            }
            switch (outcome(*record_, running, staged)) {
                case Outcome::Reverted:
                    if (confirmed_) image_state_ = ImageState::Reverted;
                    break;
                case Outcome::Refused:
                    if (confirmed_) image_state_ = ImageState::Refused;
                    break;
                case Outcome::Landed:
                    if (confirmed_) forget(key_value);
                    break;
                case Outcome::Unrelated: forget(key_value); break;
            }
        }
    }

    if (report_) {
        report_->booted(!confirmed_, reset_reason);
        return write_report(key_value);
    }
    return true;
}

SwapStorage InstallStore::record_swap(ports::KeyValueStore* key_value, ports::Dfu& dfu,
                                      const ports::SwapRequest& request,
                                      std::optional<ports::ImageVersion> target,
                                      bool keep_without_storage) {
    SwapStorage result{};
    const bool ready = key_value != nullptr && key_value->ready();
    if (!ready && !keep_without_storage) return result;
    UpdateRecord record{};
    if (!dfu.running_version(record.from)) return result;
    if (target) {
        record.to = *target;
    } else if (!dfu.staged_version(record.to)) {
        return result;
    }
    record.hashed = dfu.running_hash(record.from_hash) && dfu.staged_hash(record.to_hash);
    if (ready) {
        uint8_t blob[kUpdateRecordBytes];
        const size_t bytes = to_blob(record, blob, sizeof(blob));
        result.update_written = bytes > 0 && is_ok(key_value->write(kUpdateKey, blob, bytes));
        if (!result.update_written && !keep_without_storage) return result;
    }
    record_ = record;
    InstallReport report{};
    report.request = request;
    report_ = report;
    if (result.update_written) result.report_failed = !write_report(key_value);
    return result;
}

bool InstallStore::note_proof(ports::KeyValueStore* key_value, Proof reached) {
    if (!report_ || !report_->proved(reached)) return true;
    return write_report(key_value);
}

void InstallStore::mark_confirmed(ports::KeyValueStore* key_value) {
    confirmed_ = true;
    image_state_ = ImageState::Confirmed;
    if (report_) (void)report_->proved(Proof::Proven);
    forget(key_value);
}

void InstallStore::forget(ports::KeyValueStore* key_value) {
    if (key_value != nullptr && key_value->ready()) {
        if (record_) (void)key_value->erase(kUpdateKey);
        (void)key_value->erase(kReportKey);
    }
    record_.reset();
    report_.reset();
}

bool InstallStore::write_report(ports::KeyValueStore* key_value) {
    if (!report_ || key_value == nullptr || !key_value->ready()) return true;
    uint8_t blob[kInstallReportBytes];
    const size_t bytes = to_blob(*report_, blob, sizeof(blob));
    return bytes > 0 && is_ok(key_value->write(kReportKey, blob, bytes));
}

}

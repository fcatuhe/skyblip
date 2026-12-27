#ifndef SKYBLIP_PRODUCTS_SKYPOST_SETTINGS_STORE_H
#define SKYBLIP_PRODUCTS_SKYPOST_SETTINGS_STORE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

#include "core/identity/unit.h"
#include "core/settings/blob.h"
#include "ports/kvstore.h"
#include "products/common/settings_store.h"
#include "products/skypost/settings.h"

namespace skyblip::skypost {

class StationControl {
   public:
    virtual ~StationControl() = default;
    virtual bool apply_settings(const Settings& settings) = 0;
    virtual void on_activated() = 0;
};

class SettingsStore : public common::SettingsStore {
   public:
    static constexpr const char* kSettingsKey = "settings";
    static constexpr const char* kPriorSettingsKey = "settings.prior";
    static constexpr const char* kLegacySettingsKey = "skypost_cfg";
    static constexpr int kConfigFrameBytes = 256;

    SettingsStore(Settings& settings, const identity::Unit& unit, ports::KeyValueStore& key_value,
                  StationControl& control)
        : settings_(settings), unit_(unit), key_value_(key_value), control_(control) {}

    void load() {
        fallback_ = settings::Fallback::None;
        newer_kept_ = false;
        legacy_migration_due_ = false;
        legacy_cleanup_due_ = false;
        stored_bytes_ = 0;
        if (!key_value_.ready()) return;

        uint8_t blob[kSettingsBlobBytes];
        size_t bytes = 0;
        const Status read = key_value_.read(kSettingsKey, blob, sizeof(blob), bytes);
        if (is_ok(read)) {
            Settings loaded{};
            if (is_ok(from_blob(blob, bytes, loaded)) && control_.apply_settings(loaded)) {
                remember(blob, bytes);
                note_legacy_present();
                return;
            }
            if (settings::sealed(blob, bytes) && settings::blob_version(blob) > kBlobVersion)
                newer_kept_ = true;
            load_prior();
            return;
        }
        if (read != Status::NotFound) {
            load_prior();
            return;
        }
        if (load_prior_if_present()) return;
        migrate_legacy();
    }

    void retire_legacy() {
        if (!key_value_.ready()) return;
        if (legacy_migration_due_) {
            uint8_t sealed[kSettingsBlobBytes];
            const size_t sealed_bytes = skypost::to_blob(settings_, sealed, sizeof(sealed));
            if (sealed_bytes == 0) return;
            if (!is_ok(key_value_.write(kSettingsKey, sealed, sealed_bytes))) return;
            remember(sealed, sealed_bytes);
            legacy_migration_due_ = false;
            legacy_cleanup_due_ = true;
        }
        if (!legacy_cleanup_due_) return;
        if (is_ok(key_value_.erase(kLegacySettingsKey))) legacy_cleanup_due_ = false;
    }

    void keep_for_revert() {
        if (!key_value_.ready()) return;
        uint8_t blob[kSettingsBlobBytes];
        const size_t bytes = skypost::to_blob(settings_, blob, sizeof(blob));
        if (bytes == 0) return;
        if (is_ok(key_value_.write(kPriorSettingsKey, blob, bytes)) && newer_kept_)
            remember(blob, bytes);
    }

    settings::Fallback fallback() const { return fallback_; }

    void write_fields(cbor::Writer& writer, std::optional<uint16_t>) const override {
        write_settings_fields(writer, settings_, unit_.activation().address(), false);
    }

    void write_default_fields(cbor::Writer& writer) const override {
        write_settings_fields(writer, Settings{}, std::nullopt, true);
    }

    Status apply(const cbor::Reader& frame) override {
        Settings candidate{};
        link::Reason refusal = link::Reason::Invalid;
        if (!parse_settings(frame, settings_, candidate, refusal))
            return status_of_refusal(refusal);
        if (!key_value_.ready()) return Status::Down;
        uint8_t blob[kSettingsBlobBytes];
        const size_t bytes = skypost::to_blob(candidate, blob, sizeof(blob));
        if (bytes == 0) return Status::Invalid;

        const Settings previous = settings_;
        if (!control_.apply_settings(candidate)) return Status::Invalid;
        if (legacy_migration_due_) {
            uint8_t legacy[kLegacySettingsBlobBytes];
            const size_t legacy_bytes =
                skypost::to_legacy_v2_blob(candidate, legacy, sizeof(legacy));
            if (legacy_bytes == 0) {
                (void)control_.apply_settings(previous);
                return Status::Invalid;
            }
            if (!is_ok(key_value_.write(kLegacySettingsKey, legacy, legacy_bytes))) {
                (void)control_.apply_settings(previous);
                return Status::Down;
            }
            return Status::Ok;
        }
        if (stored_bytes_ > 0 && !newer_kept_)
            (void)key_value_.write(kPriorSettingsKey, stored_, stored_bytes_);
        if (!is_ok(key_value_.write(write_key(), blob, bytes))) {
            (void)control_.apply_settings(previous);
            return Status::Down;
        }
        remember(blob, bytes);
        return Status::Ok;
    }

    Status describe_changes(const cbor::Reader& frame, char* out, int capacity) const override {
        Settings candidate{};
        link::Reason refusal = link::Reason::Invalid;
        if (!parse_settings(frame, settings_, candidate, refusal))
            return status_of_refusal(refusal);
        describe_settings_change(settings_, candidate, out, capacity);
        return Status::Ok;
    }

    bool config_fits(const cbor::Reader& frame, int payload_bytes) const override {
        Settings candidate{};
        link::Reason refusal = link::Reason::Invalid;
        if (!parse_settings(frame, settings_, candidate, refusal)) return false;
        uint8_t probe[kConfigFrameBytes];
        const int limit = std::min(kConfigFrameBytes, payload_bytes);
        return format_settings(link::Command::Config, candidate, unit_.activation().address(),
                               probe, limit) > 0;
    }

    void restore_defaults() override { settings_ = Settings{}; }

    uint8_t blob_version(int) const override { return kBlobVersion; }

    Status adopt(int, const uint8_t* blob, size_t blob_bytes) override {
        Settings loaded{};
        const Status status = from_blob(blob, blob_bytes, loaded);
        if (is_ok(status)) settings_ = loaded;
        return status;
    }

    size_t to_blob(int, uint8_t* out, size_t capacity) const override {
        return skypost::to_blob(settings_, out, capacity);
    }

   private:
    static Status status_of_refusal(link::Reason refusal) {
        return refusal == link::Reason::OutOfRange ? Status::OutOfRange : Status::Invalid;
    }

    const char* write_key() const { return newer_kept_ ? kPriorSettingsKey : kSettingsKey; }

    void remember(const uint8_t* blob, size_t bytes) {
        if (bytes > sizeof(stored_)) return;
        std::memcpy(stored_, blob, bytes);
        stored_bytes_ = bytes;
    }

    bool load_prior_if_present() {
        uint8_t blob[kSettingsBlobBytes];
        size_t bytes = 0;
        Settings loaded{};
        if (!is_ok(key_value_.read(kPriorSettingsKey, blob, sizeof(blob), bytes))) return false;
        if (!is_ok(from_blob(blob, bytes, loaded)) || !control_.apply_settings(loaded))
            return false;
        remember(blob, bytes);
        fallback_ = settings::Fallback::Prior;
        return true;
    }

    void load_prior() {
        if (!load_prior_if_present()) fallback_ = settings::Fallback::Defaults;
    }

    void note_legacy_present() {
        uint8_t legacy[kLegacySettingsBlobBytes];
        size_t legacy_bytes = 0;
        if (key_value_.read(kLegacySettingsKey, legacy, sizeof(legacy), legacy_bytes) !=
            Status::NotFound)
            legacy_cleanup_due_ = true;
    }

    void migrate_legacy() {
        uint8_t legacy[kLegacySettingsBlobBytes];
        size_t legacy_bytes = 0;
        const Status read =
            key_value_.read(kLegacySettingsKey, legacy, sizeof(legacy), legacy_bytes);
        if (read == Status::NotFound) return;
        Settings migrated{};
        if (!is_ok(read) || !from_legacy_blob(legacy, legacy_bytes, migrated) ||
            !control_.apply_settings(migrated)) {
            fallback_ = settings::Fallback::Defaults;
            return;
        }
        legacy_migration_due_ = true;
    }

    Settings& settings_;
    const identity::Unit& unit_;
    ports::KeyValueStore& key_value_;
    StationControl& control_;
    uint8_t stored_[kSettingsBlobBytes]{};
    size_t stored_bytes_{0};
    bool newer_kept_{false};
    bool legacy_migration_due_{false};
    bool legacy_cleanup_due_{false};
    settings::Fallback fallback_{settings::Fallback::None};
};

}

#endif

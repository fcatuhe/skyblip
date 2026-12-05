#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_SETTINGS_STORE_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_SETTINGS_STORE_H

#include <cstdint>
#include <optional>

#include "core/identity/activation.h"
#include "ports/capabilities.h"
#include "products/common/alarm.h"
#include "products/common/services/config_service.h"
#include "products/common/settings_store.h"
#include "products/skyblip_go/pages/settings_changes.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

static_assert(common::kPromptDetailBytes >= kSettingsChangesBytes, "the prompt holds every row");

class SettingsStore : public common::SettingsStore {
   public:
    SettingsStore(Settings& settings, const identity::Activation& activation,
                  const std::optional<comms::OwnTransponderHeard>& own_transponder,
                  const std::optional<traffic::AboardHeard>& aboard,
                  const ports::Capabilities& fitted = kSounding)
        : settings_(settings),
          activation_(activation),
          own_transponder_(own_transponder),
          aboard_(aboard),
          fitted_(fitted) {}

    void write_fields(cbor::Writer& writer, std::optional<uint16_t> paired_tag) const override {
        write_config_fields(writer, fitted(settings_), activation_.address());
        writer.add_boolean(link::config_key::kAnnunciatorFitted, common::can_sound(fitted_));
        if (paired_tag) writer.add_unsigned(link::config_key::kPairedTag, *paired_tag);
        writer.add_unsigned(link::config_key::kFlarmId, settings_.flarm_id);
        writer.add_code(link::config_key::kPanelDrive, settings_.panel_drive);
        writer.add_code(link::config_key::kPowerSwitch, settings_.power_switch);
    }

    void write_default_fields(cbor::Writer& writer) const override {
        const Settings shipped = fitted_defaults();
        write_settings_fields(writer, shipped);
        writer.add_unsigned(link::config_key::kFlarmId, shipped.flarm_id);
        writer.add_code(link::config_key::kPanelDrive, shipped.panel_drive);
        writer.add_code(link::config_key::kPowerSwitch, shipped.power_switch);
    }

    Status apply(const cbor::Reader& frame) override {
        Settings next = settings_;
        const Status applied = apply_fitted(next, frame);
        if (applied == Status::Ok) settings_ = next;
        return applied;
    }

    Status describe_changes(const cbor::Reader& frame, char* out, int capacity) const override {
        Settings next = settings_;
        const Status applied = apply_fitted(next, frame);
        if (applied == Status::Ok)
            (void)describe_settings_changes(settings_, next, out, capacity,
                                            common::can_sound(fitted_));
        return applied;
    }

    bool asks_pilot(const cbor::Reader& frame) const override {
        Settings next = settings_;
        if (apply_fitted(next, frame) != Status::Ok || next.panel_drive == settings_.panel_drive)
            return true;
        next.panel_drive = settings_.panel_drive;
        return next != settings_;
    }

    void restore_defaults() override { settings_ = fitted(defaults()); }

    uint8_t blob_version() const override { return kBlobVersion; }

    Status adopt(const uint8_t* blob, size_t blob_bytes) override {
        Settings loaded;
        const Status read = from_blob(blob, blob_bytes, loaded);
        if (is_ok(read)) settings_ = fitted(loaded);
        return read;
    }

    size_t to_blob(uint8_t* out, size_t capacity) const override {
        if (capacity < blob_size()) return 0;
        go::to_blob(settings_, out, capacity);
        return blob_size();
    }

   private:
    static constexpr ports::Capabilities kSounding =
        ports::Capability::Buzzer | ports::Capability::Haptic;

    Settings fitted(Settings settings) const {
        if (!alarm_sounds(settings, common::can_sound(fitted_)) && common::audible(settings.alarm))
            settings.alarm = Alarm::Visual;
        return settings;
    }

    Settings fitted_defaults() const {
        Settings settings = defaults();
        settings.bravo = settings_.bravo;
        return fitted(settings);
    }

    Status apply_fitted(Settings& next, const cbor::Reader& frame) const {
        const Status applied = apply_settings(
            next, frame, Heard{comms::address_of(own_transponder_), traffic::flarm_id_of(aboard_)});
        if (applied != Status::Ok) return applied;
        return common::audible(next.alarm) && !alarm_sounds(next, common::can_sound(fitted_))
                   ? Status::OutOfRange
                   : Status::Ok;
    }

    Settings& settings_;
    const identity::Activation& activation_;
    const std::optional<comms::OwnTransponderHeard>& own_transponder_;
    const std::optional<traffic::AboardHeard>& aboard_;
    const ports::Capabilities& fitted_;
};

}

#endif

#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_SETTINGS_STORE_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_SETTINGS_STORE_H

#include <cstdint>
#include <optional>

#include "core/identity/activation.h"
#include "ports/capabilities.h"
#include "products/common/alarm.h"
#include "products/common/services/config_service.h"
#include "products/common/settings_store.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/aircraft_set.h"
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

    void fit_panel_drive(ports::PanelDrive drive) { panel_drive_ = drive; }

    void write_fields(cbor::Writer& writer, std::optional<uint16_t> paired_tag) const override {
        const Settings shown = fitted(settings_);
        write_config_fields(writer, shown, activation_.address());
        writer.add_boolean(link::config_key::kAnnunciatorFitted, common::can_sound(fitted_));
        if (paired_tag) writer.add_unsigned(link::config_key::kPairedTag, *paired_tag);
        writer.add_unsigned(link::config_key::kFlarmId, shown.flown().flarm_id);
        write_drive_fields(writer, shown);
    }

    void write_later_fields(cbor::Writer& writer) const override {
        const Settings shown = fitted(settings_);
        write_radar_fields(writer, shown);
        writer.add_unsigned(link::config_key::kAircraftCount, shown.aircraft_count);
        writer.add_unsigned(link::config_key::kAircraftInUse,
                            static_cast<uint32_t>(shown.in_use()));
        writer.add_unsigned(link::config_key::kAircraftRevision, go::aircraft_revision(shown));
        const int before = used_before(shown, shown.in_use());
        if (before >= 0)
            writer.add_unsigned(link::config_key::kAircraftUsedBefore,
                                static_cast<uint32_t>(before));
    }

    void write_default_fields(cbor::Writer& writer) const override {
        const Settings shipped = fitted_defaults();
        write_settings_fields(writer, shipped);
        write_drive_fields(writer, shipped);
        write_radar_fields(writer, shipped);
    }

    bool keeps_aircraft() const override { return true; }

    std::optional<uint32_t> aircraft_revision() const override {
        return go::aircraft_revision(settings_);
    }

    void write_aircraft_fields(cbor::Writer& writer, uint32_t index) const override {
        writer.add_unsigned(link::aircraft_key::kIndex, index);
        writer.add_unsigned(link::aircraft_key::kAircraftCount, settings_.aircraft_count);
        writer.add_unsigned(link::aircraft_key::kAircraftRevision,
                            go::aircraft_revision(settings_));
        if (index >= settings_.aircraft_count) return;
        const Aircraft& aircraft = settings_.aircraft[index];
        writer.add_unsigned(link::aircraft_key::kAircraftType, aircraft.aircraft_type);
        writer.add_text(link::aircraft_key::kCallsign, aircraft.callsign);
        writer.add_unsigned(link::aircraft_key::kAircraftAddress, aircraft.aircraft_address);
        writer.add_unsigned(link::aircraft_key::kFlarmId, aircraft.flarm_id);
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
        if (applied != Status::Ok) return applied;
        if (const std::optional<AircraftChange> change = aircraft_change(settings_, frame))
            (void)describe_aircraft_change(*change, out, capacity);
        else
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

    void restore_defaults() override {
        settings_ = fitted(panel_defaults());
        list_in_settings_ = false;
    }

    int record_count() const override { return common::kMostRecords; }

    bool needs(int record) const override {
        return record == common::kListRecord && !list_in_settings_;
    }

    uint8_t blob_version(int record) const override {
        return record == common::kListRecord ? kListBlobVersion : kBlobVersion;
    }

    Status adopt(int record, const uint8_t* blob, size_t blob_bytes) override {
        Settings loaded = settings_;
        const bool list = record == common::kListRecord;
        const Status read =
            list ? list_from_blob(blob, blob_bytes, loaded) : from_blob(blob, blob_bytes, loaded);
        if (!is_ok(read)) return read;
        settings_ = fitted(loaded);
        if (!list) list_in_settings_ = carries_aircraft(settings::blob_version(blob));
        return read;
    }

    size_t to_blob(int record, uint8_t* out, size_t capacity) const override {
        const bool list = record == common::kListRecord;
        const size_t bytes = list ? list_blob_size() : blob_size();
        if (capacity < bytes) return 0;
        if (list)
            list_to_blob(settings_, out, capacity);
        else
            go::to_blob(settings_, out, capacity);
        return bytes;
    }

   private:
    static void write_drive_fields(cbor::Writer& writer, const Settings& settings) {
        writer.add_code(link::config_key::kPanelDrive, settings.panel_drive);
        writer.add_code(link::config_key::kPowerSwitch, settings.power_switch);
    }

    static void write_radar_fields(cbor::Writer& writer, const Settings& settings) {
        writer.add_code(link::config_key::kPlot, settings.plot);
        writer.add_boolean(link::config_key::kModeS, settings.mode_s);
    }

    static constexpr ports::Capabilities kSounding =
        ports::Capability::Buzzer | ports::Capability::Haptic;

    Settings fitted(Settings settings) const {
        if (!alarm_sounds(settings, common::can_sound(fitted_)) && common::audible(settings.alarm))
            settings.alarm = Alarm::Visual;
        return settings;
    }

    Settings panel_defaults() const {
        Settings settings = defaults();
        settings.panel_drive = panel_drive_;
        return settings;
    }

    Settings fitted_defaults() const {
        Settings settings = panel_defaults();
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
    ports::PanelDrive panel_drive_{ports::PanelDrive::Standard};
    bool list_in_settings_{false};
};

}

#endif

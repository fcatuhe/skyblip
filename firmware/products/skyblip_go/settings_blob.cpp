#include <cstddef>

#include "core/settings/blob.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

namespace {

struct LegacySettings {
    uint8_t version{Settings::kCurrentVersion};
    int16_t battery_offset_mv{0};
    int16_t frequency_trim_e1_ppm{0};
    bool battery_offset_manual{false};
    uint8_t aircraft_type{kAircraftTypeLight};
    Alarm alarm{Alarm::Loud};
    Units units{Units::Nautical};
    uint8_t range_step{kDefaultRangeStep};
    RadarPlot plot{RadarPlot::All};
    char callsign[kCallsignBytes]{0};
    uint32_t aircraft_address{kAircraftAddressUnset};
    events::BluetoothAddress bravo{};
    power::Switch power_switch{power::Switch::Button};
    uint32_t flarm_id{kFlarmIdUnset};
    bool mode_s{true};
    ports::PanelDrive panel_drive{ports::PanelDrive::Standard};
};

constexpr size_t kLegacyPayload = sizeof(LegacySettings);
static_assert(kLegacyPayload == 44, "a version 17 or 18 blob is read with this payload size");
static_assert(offsetof(LegacySettings, flarm_id) == kPayloadBeforeFlarmId,
              "version 16 appends flarm_id");
static_assert(offsetof(LegacySettings, mode_s) == kPayloadBeforeModeS, "version 17 appends mode_s");
static_assert(offsetof(LegacySettings, panel_drive) == kPayloadBeforeModeS + 1,
              "version 18 puts panel_drive in the padding after mode_s");

size_t legacy_payload_of(uint8_t version) {
    if (version == kBlobVersionBeforeAircraftList || version == kBlobVersionBeforePanelDrive)
        return kLegacyPayload;
    if (version == kBlobVersionBeforeModeS) return kPayloadBeforeModeS;
    if (version == kBlobVersionBeforeFlarmId || version == kBlobVersionBeforePowerSwitch)
        return kPayloadBeforeFlarmId;
    return 0;
}

ports::PanelDrive drive_or(ports::PanelDrive stored, ports::PanelDrive fallback) {
    return stored <= ports::PanelDrive::Held ? stored : fallback;
}

void copy_callsign(char* out, const char* in) {
    size_t at = 0;
    for (; at + 1 < kCallsignBytes && in[at] != 0; at++) out[at] = in[at];
    for (; at < kCallsignBytes; at++) out[at] = 0;
}

Settings migrated(const LegacySettings& legacy, uint8_t version, ports::PanelDrive fallback) {
    Settings settings = defaults();
    settings.version = legacy.version;
    settings.battery_offset_mv = legacy.battery_offset_mv;
    settings.frequency_trim_e1_ppm = legacy.frequency_trim_e1_ppm;
    settings.battery_offset_manual = legacy.battery_offset_manual;
    settings.alarm = legacy.alarm;
    settings.units = legacy.units;
    settings.range_step = legacy.range_step;
    settings.plot = legacy.plot;
    settings.bravo = legacy.bravo;
    settings.power_switch =
        version == kBlobVersionBeforePowerSwitch ? power::Switch::Button : legacy.power_switch;
    settings.mode_s = legacy.mode_s;
    settings.panel_drive = version == kBlobVersionBeforeAircraftList
                               ? drive_or(legacy.panel_drive, fallback)
                               : fallback;
    Aircraft& aircraft = settings.aircraft[0];
    aircraft.aircraft_type = legacy.aircraft_type;
    copy_callsign(aircraft.callsign, legacy.callsign);
    aircraft.aircraft_address = legacy.aircraft_address;
    aircraft.flarm_id = legacy.flarm_id;
    return settings;
}

Status open_legacy(const uint8_t* in, size_t length, uint8_t version, Settings& out) {
    const size_t payload = legacy_payload_of(version);
    if (payload == 0) return Status::Unsupported;
    LegacySettings legacy{};
    const Status status = settings::open(in, length, payload, &legacy);
    if (status != Status::Ok) return status;
    out = migrated(legacy, version, out.panel_drive);
    return Status::Ok;
}

struct SettingsRecord {
    uint8_t version{Settings::kCurrentVersion};
    bool battery_offset_manual{false};
    int16_t battery_offset_mv{0};
    int16_t frequency_trim_e1_ppm{0};
    Alarm alarm{Alarm::Loud};
    Units units{Units::Nautical};
    uint8_t range_step{kDefaultRangeStep};
    RadarPlot plot{RadarPlot::All};
    events::BluetoothAddress bravo{};
    power::Switch power_switch{power::Switch::Button};
    bool mode_s{true};
    ports::PanelDrive panel_drive{ports::PanelDrive::Standard};
};

static_assert(sizeof(SettingsRecord) == kSettingsPayload,
              "the settings record has no padding, so its stored bytes are all set");

struct ListRecord {
    uint8_t aircraft_count{1};
    uint8_t use_order[kAircraftCeiling]{};
    uint8_t reserved[3]{};
    Aircraft aircraft[kAircraftCeiling]{};
};

static_assert(sizeof(Aircraft) == 20 && offsetof(Aircraft, aircraft_address) == 12,
              "an aircraft has no padding, so its stored bytes are all set");
static_assert(sizeof(ListRecord) == kListPayload && offsetof(ListRecord, aircraft) == 12,
              "the list record has no padding, so its stored bytes are all set");

Status open_settings(const uint8_t* in, size_t length, Settings& out) {
    SettingsRecord record{};
    const Status status = settings::open(in, length, kSettingsPayload, &record);
    if (status != Status::Ok) return status;
    out.version = record.version;
    out.battery_offset_manual = record.battery_offset_manual;
    out.battery_offset_mv = record.battery_offset_mv;
    out.frequency_trim_e1_ppm = record.frequency_trim_e1_ppm;
    out.alarm = record.alarm;
    out.units = record.units;
    out.range_step = record.range_step;
    out.plot = record.plot;
    out.bravo = record.bravo;
    out.power_switch = record.power_switch;
    out.mode_s = record.mode_s;
    out.panel_drive = drive_or(record.panel_drive, out.panel_drive);
    return Status::Ok;
}

}

bool carries_aircraft(uint8_t settings_version) { return legacy_payload_of(settings_version) > 0; }

void to_blob(const Settings& settings, uint8_t* out, size_t capacity) {
    SettingsRecord record{};
    record.version = settings.version;
    record.battery_offset_manual = settings.battery_offset_manual;
    record.battery_offset_mv = settings.battery_offset_mv;
    record.frequency_trim_e1_ppm = settings.frequency_trim_e1_ppm;
    record.alarm = settings.alarm;
    record.units = settings.units;
    record.range_step = settings.range_step;
    record.plot = settings.plot;
    record.bravo = settings.bravo;
    record.power_switch = settings.power_switch;
    record.mode_s = settings.mode_s;
    record.panel_drive = settings.panel_drive;
    settings::seal(kBlobVersion, &record, kSettingsPayload, out, capacity);
}

Status from_blob(const uint8_t* in, size_t length, Settings& out) {
    if (length < settings::kBlobOverhead) return Status::Crc;
    const uint8_t version = settings::blob_version(in);
    Settings loaded = out;
    const Status status = version == kBlobVersion ? open_settings(in, length, loaded)
                                                  : open_legacy(in, length, version, loaded);
    if (status != Status::Ok) return status;
    if (validate(loaded) != Status::Ok) return Status::Invalid;
    out = loaded;
    return Status::Ok;
}

void list_to_blob(const Settings& settings, uint8_t* out, size_t capacity) {
    ListRecord record{};
    record.aircraft_count = settings.aircraft_count;
    for (int i = 0; i < kAircraftCeiling; i++) {
        record.use_order[i] = settings.use_order[i];
        record.aircraft[i] = settings.aircraft[i];
    }
    settings::seal(kListBlobVersion, &record, kListPayload, out, capacity);
}

Status list_from_blob(const uint8_t* in, size_t length, Settings& out) {
    if (length < settings::kBlobOverhead) return Status::Crc;
    if (settings::blob_version(in) != kListBlobVersion) return Status::Unsupported;
    ListRecord record{};
    const Status status = settings::open(in, length, kListPayload, &record);
    if (status != Status::Ok) return status;
    for (const uint8_t byte : record.reserved)
        if (byte != 0) return Status::Invalid;
    Settings loaded = out;
    loaded.aircraft_count = record.aircraft_count;
    for (int i = 0; i < kAircraftCeiling; i++) {
        loaded.use_order[i] = record.use_order[i];
        loaded.aircraft[i] = record.aircraft[i];
    }
    if (validate(loaded) != Status::Ok) return Status::Invalid;
    out = loaded;
    return Status::Ok;
}

}

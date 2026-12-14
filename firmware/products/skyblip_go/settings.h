#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_SETTINGS_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_SETTINGS_H

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/events/central.h"
#include "core/power/cable.h"
#include "core/settings/address.h"
#include "core/settings/blob.h"
#include "core/traffic/aboard.h"
#include "core/util/cbor.h"
#include "core/util/result.h"
#include "ports/display.h"
#include "products/common/alarm.h"

namespace skyblip::go {

enum class Units : uint8_t { Nautical = 0, Metric = 1 };

enum class RadarPlot : uint8_t { All = 0, ToScale = 1 };

using common::Alarm;

constexpr int kRangeStepCount = 4;
constexpr int kDefaultRangeStep = 2;

constexpr size_t kCallsignBytes = 10;

constexpr int16_t kFrequencyTrimCeilingE1Ppm = 100;

constexpr uint8_t kAircraftTypeLight = 1;

constexpr uint32_t kAircraftAddressUnset = 0;
constexpr uint32_t kFlarmIdUnset = 0;

constexpr uint8_t kBluetoothAddressTypeCeiling = 3;

constexpr int kAircraftCeiling = 8;

struct Aircraft {
    uint8_t aircraft_type{kAircraftTypeLight};
    char callsign[kCallsignBytes]{0};
    uint8_t reserved{0};
    uint32_t aircraft_address{kAircraftAddressUnset};
    uint32_t flarm_id{kFlarmIdUnset};

    bool operator==(const Aircraft&) const = default;
};

struct Settings {
    uint8_t version{kCurrentVersion};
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
    uint8_t aircraft_count{1};
    uint8_t use_order[kAircraftCeiling]{};
    uint8_t reserved[3]{};
    Aircraft aircraft[kAircraftCeiling]{};

    static constexpr uint8_t kCurrentVersion = 1;

    int in_use() const { return use_order[0]; }
    Aircraft& flown() { return aircraft[use_order[0]]; }
    const Aircraft& flown() const { return aircraft[use_order[0]]; }

    bool operator==(const Settings&) const = default;
};

constexpr uint8_t kBlobVersion = 19;
constexpr size_t kSettingsPayload = 20;
constexpr size_t kShippedSettingsReadBytes = 64;
constexpr uint8_t kListBlobVersion = 1;
constexpr size_t kListPayload = 172;
constexpr uint8_t kBlobVersionBeforeAircraftList = 18;
constexpr uint8_t kBlobVersionBeforePanelDrive = 17;
constexpr uint8_t kBlobVersionBeforeModeS = 16;
constexpr size_t kPayloadBeforeModeS = 40;
constexpr uint8_t kBlobVersionBeforeFlarmId = 15;
constexpr size_t kPayloadBeforeFlarmId = 36;
constexpr uint8_t kBlobVersionBeforePowerSwitch = 14;

Settings defaults();

inline bool paired(const Settings& settings) {
    return settings.bravo != events::BluetoothAddress{};
}

inline bool alarm_sounds(const Settings& settings, bool sounds) {
    return sounds || paired(settings);
}

inline uint8_t flown_aircraft_type(const Settings& settings) {
    return settings.flown().aircraft_type;
}

Status validate(const Aircraft& aircraft);
Status validate(const Settings& settings);

bool contradicts(uint32_t aircraft_address, std::optional<uint32_t> own_transponder);

bool contradicts_flarm(uint32_t flarm_id, std::optional<uint32_t> own_flarm);

struct Heard {
    std::optional<uint32_t> own_transponder{};
    std::optional<uint32_t> own_flarm{};
};

constexpr size_t blob_size() { return settings::blob_bytes(kSettingsPayload); }
static_assert(blob_size() <= kShippedSettingsReadBytes,
              "every shipped image reads the settings record into 64 bytes, so a revert finds it");
void to_blob(const Settings& settings, uint8_t* out, size_t capacity);
Status from_blob(const uint8_t* in, size_t length, Settings& out);
bool carries_aircraft(uint8_t settings_version);

constexpr size_t list_blob_size() { return settings::blob_bytes(kListPayload); }
void list_to_blob(const Settings& settings, uint8_t* out, size_t capacity);
Status list_from_blob(const uint8_t* in, size_t length, Settings& out);

void write_config_fields(cbor::Writer& writer, const Settings& settings,
                         settings::AirAddress address);

void write_settings_fields(cbor::Writer& writer, const Settings& settings);

Status apply_settings(Settings& settings, const cbor::Reader& frame, const Heard& heard = {});

}

#endif

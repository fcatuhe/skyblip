#ifndef SKYBLIP_TEST_SUPPORT_LEGACY_SETTINGS_H
#define SKYBLIP_TEST_SUPPORT_LEGACY_SETTINGS_H

#include <cstddef>
#include <cstdint>

#include "core/settings/blob.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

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

static_assert(sizeof(LegacySettings) == 44, "versions 17 and 18 stored 44 bytes");

constexpr size_t kLegacyBlobBytes = settings::blob_bytes(sizeof(LegacySettings));

inline size_t seal_legacy(const LegacySettings& legacy, uint8_t version, size_t payload,
                          uint8_t* out, size_t capacity) {
    settings::seal(version, &legacy, payload, out, capacity);
    return settings::blob_bytes(payload);
}

}

#endif

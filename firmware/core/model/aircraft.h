#ifndef SKYBLIP_CORE_MODEL_AIRCRAFT_H
#define SKYBLIP_CORE_MODEL_AIRCRAFT_H

#include <cstdint>

#include "core/events/stamp.h"

namespace skyblip::model {
enum class Source : uint8_t { AdslDirect = 0, AdslUplink = 1, Alptas = 2, Own = 3, Adsb = 4 };
enum class ClimbSource : uint8_t { Unknown = 0, Gnss = 1, Barometric = 2 };

constexpr const char* source_word(Source source) {
    switch (source) {
        case Source::AdslDirect: return "ADS-L";
        case Source::AdslUplink: return "UPLINK";
        case Source::Alptas: return "FLARM";
        case Source::Own: return "OWN";
        case Source::Adsb: return "ADS-B";
    }
    return "?";
}

constexpr char source_letter(Source source) {
    switch (source) {
        case Source::AdslDirect: return 'L';
        case Source::AdslUplink: return 'U';
        case Source::Alptas: return 'F';
        case Source::Own: return 'O';
        case Source::Adsb: return 'B';
    }
    return '?';
}

struct AircraftObservation {
    uint32_t address;
    int32_t latitude_1e7;
    int32_t longitude_1e7;
    int32_t altitude_m;
    int32_t pressure_altitude_ft;
    events::Stamp received;
    uint32_t at_ms;
    int32_t speed_age_ms;
    int32_t climb_age_ms;
    int32_t altitude_age_ms;
    int32_t pressure_altitude_age_ms;
    int32_t height_difference_age_ms;
    int32_t flight_state_age_ms;
    int32_t fix_age_ms{0};
    int16_t climb_e8;
    uint16_t speed_q;
    uint16_t track_c9;
    int16_t height_difference_ft;
    int16_t turn_cdps{0};
    uint8_t address_mapping_table;
    uint8_t aircraft_category;
    uint8_t flight_state;
    uint8_t emergency;
    int8_t rssi_dbm;
    bool rssi_valid{true};
    Source source;
    bool climb_valid;
    ClimbSource climb_source;
    bool speed_valid;
    bool position_valid;
    bool altitude_valid{true};
    bool pressure_altitude_valid;
    uint8_t adsb_version;
    bool adsb_version_valid;
    uint8_t adsl_version;
    uint8_t gva;
    bool gva_valid;
    bool height_difference_valid;
    bool turn_valid{false};
    bool stealth{false};
    bool no_track{false};
};

}

#endif

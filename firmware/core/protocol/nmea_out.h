#ifndef SKYBLIP_CORE_PROTOCOL_NMEA_OUT_H
#define SKYBLIP_CORE_PROTOCOL_NMEA_OUT_H

#include <cstddef>
#include <cstdint>

#include "core/model/aircraft.h"
#include "core/model/ownship.h"

namespace skyblip::protocol {

constexpr int kNmeaSentenceCeilingBytes = 82;

int nmea_finish(char* sentence, int body_bytes);

uint8_t adsl_category_to_alptas_type(uint8_t adsl_category);
uint8_t address_mapping_table_to_id_type(uint8_t address_mapping_table);

int format_pflaa(char* out, size_t capacity, const model::Ownship& own,
                 const model::AircraftObservation& target, uint8_t alarm_level,
                 const char* callsign);

constexpr uint32_t kPowerFlarmPcasRangeM = 7408;
// TODO: fc 07dec26 estimate the distance from the level once #239 finds a level that follows
// distance
constexpr uint32_t kNonDirectionalDistanceM = kPowerFlarmPcasRangeM;

int format_pflaa_non_directional(char* out, size_t capacity, uint32_t address, int32_t up_m,
                                 const char* callsign);

uint8_t pflau_gps(const model::Ownship& own);

int format_pflau(char* out, size_t capacity, const model::Ownship& own, bool transmitting,
                 int target_count, const model::AircraftObservation* threat, uint8_t alarm_level,
                 int16_t relative_bearing_deg, int32_t relative_altitude_m,
                 bool relative_altitude_valid, int32_t relative_distance_m);

int format_pgrmz(char* out, size_t capacity, int32_t altitude_ft);

constexpr uint32_t kLk8NoPressurePa = 999999;
constexpr int32_t kLk8NoAltitudeM = 99999;
constexpr int32_t kLk8NoVarioCmS = 9999;
constexpr int32_t kLk8NoTemperatureC = 99;
constexpr uint32_t kLk8NoBattery = 999;

constexpr uint32_t kLk8BatteryPercentBase = 1000;

constexpr uint32_t kLk8PressureCeilingPa = kLk8NoPressurePa - 1;
constexpr int32_t kLk8AltitudeFloorM = -1000;
constexpr int32_t kLk8AltitudeCeilingM = kLk8NoAltitudeM - 1;
constexpr int32_t kLk8VarioCeilingCmS = kLk8NoVarioCmS - 1;
constexpr int32_t kLk8VarioFloorCmS = -kLk8VarioCeilingCmS;
constexpr int32_t kLk8TemperatureFloorC = -99;
constexpr int32_t kLk8TemperatureCeilingC = kLk8NoTemperatureC - 1;

struct Lk8Ex1 {
    uint32_t pressure_pa{0};
    int32_t altitude_m{0};
    int32_t vario_cm_s{0};
    int32_t temperature_c{0};
    uint8_t battery_percent{0};
    bool pressure_valid{false};
    bool altitude_valid{false};
    bool vario_valid{false};
    bool temperature_valid{false};
    bool battery_valid{false};
};

int format_lk8ex1(char* out, size_t capacity, const Lk8Ex1& reading);

int format_gprmc(char* out, size_t capacity, const model::Ownship& own);
int format_gpgga(char* out, size_t capacity, const model::Ownship& own);
int format_gpgsa(char* out, size_t capacity, const model::Ownship& own);

}

#endif

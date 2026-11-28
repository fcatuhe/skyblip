#ifndef SKYBLIP_CORE_FLIGHT_LOG_RECORD_H
#define SKYBLIP_CORE_FLIGHT_LOG_RECORD_H

#include <cstddef>
#include <cstdint>

#include "core/model/ownship.h"
#include "core/store/sector.h"
#include "core/util/result.h"

namespace skyblip::flight {

constexpr uint32_t kLogRecordBytes = 24;

constexpr uint32_t kLogSectorBytes = 4096;

constexpr uint32_t log_slots_per_sector(uint32_t sector_bytes) {
    return sector_bytes <= store::kSectorHeaderBytes
               ? 0
               : (sector_bytes - store::kSectorHeaderBytes) / kLogRecordBytes;
}

constexpr uint32_t kLogSlotsPerSector = log_slots_per_sector(kLogSectorBytes);

constexpr uint32_t log_record_offset(uint32_t slot) {
    return store::kSectorHeaderBytes + slot * kLogRecordBytes;
}

constexpr uint8_t kLogFlagFixValid = 1u << 0;
constexpr uint8_t kLogFlagUtcValid = 1u << 1;
constexpr uint8_t kLogFlagPpsLocked = 1u << 2;
constexpr uint8_t kLogFlagClimbValid = 1u << 3;
constexpr uint8_t kLogFlagGeoidMeasured = 1u << 4;
constexpr uint8_t kLogFlagFlightStateShift = 5;
constexpr uint8_t kLogFlagFlightStateMask = 0x03;
constexpr uint8_t kLogFlagSessionEnd = 1u << 7;

struct LogRecord {
    uint32_t utc_s{0};
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    int32_t altitude_msl_m{0};
    int32_t altitude_hae_m{0};
    uint16_t speed_q{0};
    uint16_t track_c9{0};
    int16_t climb_e8{0};
    uint16_t hdop_e2{0};
    uint8_t satellites{0};
    uint8_t flight_state{0};
    bool fix_valid{false};
    bool utc_valid{false};
    bool pps_locked{false};
    bool climb_valid{false};
    bool geoid_measured{false};
    bool session_end{false};
};

constexpr uint32_t kLogKindOffset = 16;
constexpr uint8_t kLogEventMark = 0x80;

enum class LogKind : uint8_t { Fix = 0, Status = 1, Alarm = 2, Encounter = 3, Bravo = 4 };

struct LogStatus {
    uint16_t cell_mv{0};
    uint8_t percent{0};
    uint8_t power_level{0};
    uint8_t charge{0};
    uint8_t tracked{0};
    uint8_t tracked_peak{0};
    bool battery_valid{false};
    bool charging{false};
    bool external_power{false};
};

struct LogTarget {
    uint32_t address{0};
    uint8_t address_mapping_table{0};
    uint8_t aircraft_category{0};
    uint16_t distance_m{0};
    int16_t relative_altitude_m{0};
    uint16_t relative_bearing_deg{0};
    int16_t closing_mps{0};
    uint8_t alarm{0};
    uint8_t source{0};
    int8_t rssi_dbm{0};
    uint16_t heard_s{0};
    bool dismissed{false};
    bool in_formation{false};
    bool relative_altitude_valid{false};
};

struct LogEvent {
    LogKind kind{LogKind::Status};
    uint32_t utc_s{0};
    LogStatus status{};
    LogTarget target{};
    uint8_t bravo{0};
};

LogRecord log_record_from(const model::Ownship& own);

constexpr uint32_t kLogFixBodyBytes = 20;
void encode_log_fix_body(const LogRecord& record, uint8_t* body);
void seal_log_fix(const uint8_t* body, uint32_t utc_s, uint32_t base_utc_s, uint8_t* out);

Status decode_log_record(const uint8_t* raw, uint32_t base_utc_s, LogRecord& out);

void encode_log_event(const LogEvent& event, uint32_t base_utc_s, uint8_t* out);

bool log_slot_erased(const uint8_t* raw, uint32_t bytes);

}

#endif

#ifndef SKYBLIP_PRODUCTS_SKYPOST_STATE_H
#define SKYBLIP_PRODUCTS_SKYPOST_STATE_H

#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/identity/variant.h"
#include "core/power/charging.h"
#include "core/power/cutoff.h"
#include "core/power/reset_reason.h"
#include "core/uplink/relay_table.h"
#include "ports/dfu.h"
#include "ports/station_network.h"
#include "products/skypost/settings.h"

namespace skyblip::skypost {

enum class RelayStatusReason : uint8_t {
    OffBatteryFlat = 0,
    TxOffNoPps = 1,
    TxOffNotActivated = 2,
    TxOffAirtime = 3,
    NoFeedNoWifi = 4,
    NoFeedSource = 5,
    TxOffListOld = 6,
    IdleNoAircraft = 7,
    Relaying = 8,
};

struct PowerState {
    bool read{false};
    bool external_power{false};
    bool charging{false};
    bool charger_obeys{false};
    bool percent_valid{false};
    uint8_t percent{0};
    uint16_t battery_mv{0};
    power::PowerLevel level{power::PowerLevel::Unknown};
    power::ChargeCondition charge{power::ChargeCondition::Unknown};
    std::optional<int16_t> box_temperature_dc{};
    std::optional<uint32_t> hours_left{};
    bool battery_flat{false};
};

struct UtcInstant {
    uint32_t utc_s{0};
    int32_t into_ms{0};
};

struct GnssState {
    bool heard{false};
    bool fix_valid{false};
    uint8_t fix_mode{0};
    uint8_t satellites{0};
    bool pps_locked{false};
    bool geoid_measured{false};
    int32_t geoid_separation_m{0};
    uint16_t vdop_e2{0};
    std::optional<int32_t> altitude_msl_mm{};
    std::optional<uplink::StationPosition> position{};
};

struct MetarState {
    bool fresh{false};
    char icao[ports::MetarReport::kIcaoBytes + 1]{};
    uint16_t distance_km{0};
    uint32_t observed_utc_s{0};
    uint16_t qnh_hpa{0};
};

struct BaroState {
    bool seen{false};
    bool fresh{false};
    uint32_t pressure_mpa{0};
    std::optional<int16_t> temperature_dc{};
    std::optional<int32_t> pressure_altitude_m{};
    std::optional<uint32_t> qnh_mpa{};
    MetarState metar{};
};

struct FeedState {
    ports::WifiState wifi{};
    FeedSource source{FeedSource::Ogn};
    bool ogn_connected{false};
    bool adsbfi_connected{false};
    uint32_t aircraft_per_min{0};
    ports::FeedError last_error{ports::FeedError::None};

    bool wifi_connected() const { return wifi.status == ports::WifiStatus::Connected; }
    bool connected() const { return wifi_connected() && (ogn_connected || adsbfi_connected); }
};

struct ListState {
    bool loaded{false};
    bool fresh{false};
    uint32_t generated_utc_s{0};
    size_t entries{0};
    std::optional<uint32_t> age_s{};
};

struct RelayState {
    uplink::RelayMode mode{uplink::RelayMode::Normal};
    int aircraft{0};
    bool radio_healthy{false};
    bool airtime_left{true};
    uint32_t airtime_permille{0};
    uint32_t packets_per_min{0};
    uint32_t packets_sent{0};
    uint32_t deferrals{0};
    uint32_t missed{0};
    int8_t conducted_dbm{0};
    int32_t erp_centi_dbm{0};
    std::optional<int32_t> median_age_ms{};
    uint32_t idle_ms{0};
};

struct StationState {
    char slug[kStationSlugBytes]{};
    char name[sizeof(Settings::station_name)]{};
    uint32_t address{0};
    bool activated{false};
    identity::Variant variant{identity::Variant::Deck};
    bool production_key{false};
    ports::ImageVersion version{};
    power::ResetReason reset_reason{power::ResetReason::Unknown};
    uint32_t uptime_s{0};
};

enum class UpdateStage : uint8_t {
    OnTrial = 0,
    UpToDate = 1,
    Waiting = 2,
    Downloading = 3,
    Verifying = 4,
    Rebooting = 5,
    RefusedOlder = 6,
    Failed = 7,
    RollingBack = 8,
};

struct UpdateState {
    UpdateStage stage{UpdateStage::UpToDate};
    bool confirmed{false};
    std::optional<ports::ImageVersion> offered{};
    std::optional<uint32_t> checked_s_ago{};
    uint8_t progress_percent{0};
};

enum class PromptKind : uint8_t {
    None = 0,
    Settings = 1,
    Register = 2,
    Update = 3,
};

struct StationSnapshot {
    PowerState power{};
    GnssState gnss{};
    BaroState baro{};
    FeedState feed{};
    ListState list{};
    RelayState relay{};
    StationState station{};
    UpdateState update{};
    PromptKind prompt{PromptKind::None};
    char prompt_detail[33]{};
};

RelayStatusReason relay_status(const StationSnapshot& snapshot);

const char* status_text(RelayStatusReason reason, FeedSource source);

const char* status_heading(RelayStatusReason reason);

}

#endif

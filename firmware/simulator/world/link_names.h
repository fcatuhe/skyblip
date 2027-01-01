// clang-format off
#ifndef SKYBLIP_SIMULATOR_WORLD_LINK_NAMES_H
#define SKYBLIP_SIMULATOR_WORLD_LINK_NAMES_H

#include <cstdint>

#include "core/events/link.h"

namespace skyblip::simulator::link_names {

enum class Type : uint8_t { Unsigned, Integer, Boolean, Text, Bytes, UnsignedArray, Enum };

enum class Sender : uint8_t { Host, Unit, Both };

struct Value {
    const char* name;
    uint32_t code;
};

struct Enumeration {
    const Value* values;
    int count;
};

struct Key {
    const char* name;
    uint32_t number;
    Type type;
    const Enumeration* enumeration;
    int bytes;
    bool required;
    const char* product;
};

struct Frame {
    const char* command;
    uint32_t code;
    events::Endpoint endpoint;
    Sender sender;
    const Key* keys;
    int count;
};

inline constexpr Value kReasonValues[] = {
    {"confirm", 0},
    {"confirm_dfu", 1},
    {"confirm_recovery", 2},
    {"confirm_power_off", 3},
    {"confirm_gnss_cold_start", 4},
    {"confirm_erase_log", 5},
    {"confirm_register", 6},
    {"cancelled", 7},
    {"expired", 8},
    {"in_flight", 9},
    {"low_power", 10},
    {"claimed", 11},
    {"no_command", 12},
    {"unknown_command", 13},
    {"no_version", 14},
    {"older", 15},
    {"nothing_staged", 16},
    {"not_approved", 17},
    {"wrong_key", 18},
    {"no_statistics", 19},
    {"install", 20},
    {"dfu", 21},
    {"recovery", 22},
    {"power_off", 23},
    {"erase_log", 24},
    {"gnss_cold_start", 25},
    {"unlock", 26},
    {"keyless", 27},
    {"no_session", 28},
    {"bad_signature", 29},
    {"small_mtu", 30},
    {"flash", 31},
    {"invalid", 32},
    {"out_of_range", 33},
    {"unknown_log", 34},
    {"no_diagnostics", 35},
    {"no_storage", 36},
    {"busy", 37},
    {"flights_only", 38},
    {"read_failed", 40},
    {"erased", 41},
    {"prompt_pending", 42},
    {"refused_on_device", 43},
    {"confirm_capture", 44},
    {"capture", 45},
    {"capturing", 46},
    {"not_capturing", 47},
    {"trusted", 48},
    {"untrusted", 49},
    {"forgotten", 50},
    {"unknown_browser", 51},
    {"not_own_transponder", 52},
    {"set_on_go", 53},
    {"confirm_pair", 54},
    {"pair", 55},
    {"paired", 56},
    {"not_found", 57},
    {"phones_connected", 58},
    {"narrow_link", 59},
    {"no_answer", 60},
    {"link_lost", 61},
    {"unknown_protocol", 62},
    {"window_closed", 63},
    {"not_own_flarm", 64},
    {"alarm", 65},
    {"aircraft_changed", 66},
    {"aircraft_full", 67},
    {"aircraft_taken", 68},
};
inline constexpr Enumeration kReason{kReasonValues, 68};

inline constexpr Value kAlarmValues[] = {
    {"off", 0},
    {"visual", 1},
    {"soft", 2},
    {"loud", 3},
};
inline constexpr Enumeration kAlarm{kAlarmValues, 4};

inline constexpr Value kAlarmLevelValues[] = {
    {"none", 0},
    {"advisory", 1},
};
inline constexpr Enumeration kAlarmLevel{kAlarmLevelValues, 2};

inline constexpr Value kPanelDriveValues[] = {
    {"standard", 0},
    {"held", 1},
};
inline constexpr Enumeration kPanelDrive{kPanelDriveValues, 2};

inline constexpr Value kPowerSwitchValues[] = {
    {"button", 0},
    {"cable", 1},
};
inline constexpr Enumeration kPowerSwitch{kPowerSwitchValues, 2};

inline constexpr Value kFirmwareChannelValues[] = {
    {"none", 0},
    {"release", 1},
    {"beta", 2},
    {"development", 3},
};
inline constexpr Enumeration kFirmwareChannel{kFirmwareChannelValues, 4};

inline constexpr Value kPlotValues[] = {
    {"all", 0},
    {"to_scale", 1},
};
inline constexpr Enumeration kPlot{kPlotValues, 2};

inline constexpr Value kUnitsValues[] = {
    {"nautical", 0},
    {"metric", 1},
};
inline constexpr Enumeration kUnits{kUnitsValues, 2};

inline constexpr Value kFlightValues[] = {
    {"unknown", 0},
    {"ground", 1},
    {"airborne", 2},
};
inline constexpr Enumeration kFlight{kFlightValues, 3};

inline constexpr Value kPowerLevelValues[] = {
    {"unknown", 0},
    {"normal", 1},
    {"critical", 2},
    {"flat", 3},
    {"low", 4},
};
inline constexpr Enumeration kPowerLevel{kPowerLevelValues, 5};

inline constexpr Value kGroupValues[] = {
    {"system", 0},
    {"radio", 1},
    {"traffic", 2},
    {"gnss", 3},
    {"power", 4},
    {"adsb", 5},
    {"capture", 6},
};
inline constexpr Enumeration kGroup{kGroupValues, 7};

inline constexpr Value kResetValues[] = {
    {"unknown", 0},
    {"power_on", 1},
    {"pin", 2},
    {"brownout", 3},
    {"software", 4},
    {"watchdog", 5},
    {"lockup", 6},
    {"charger_wake", 7},
    {"low_power_wake", 8},
    {"debug", 9},
};
inline constexpr Enumeration kReset{kResetValues, 10};

inline constexpr Value kGnssConfigValues[] = {
    {"idle", 0},
    {"restarting", 1},
    {"waking", 2},
    {"identifying", 3},
    {"sending", 4},
    {"verifying", 5},
    {"confirming", 6},
    {"ready", 7},
    {"degraded", 8},
    {"probing", 9},
    {"resetting", 10},
};
inline constexpr Enumeration kGnssConfig{kGnssConfigValues, 11};

inline constexpr Value kGnssBandValues[] = {
    {"unknown", 0},
    {"l1", 1},
    {"l1_l5", 2},
};
inline constexpr Enumeration kGnssBand{kGnssBandValues, 3};

inline constexpr Value kRejectValues[] = {
    {"none", 0},
    {"no_solution", 1},
    {"missing_rmc", 2},
    {"missing_gga", 3},
    {"stale", 4},
    {"no_date", 5},
    {"jump", 6},
};
inline constexpr Enumeration kReject{kRejectValues, 7};

inline constexpr Value kChargeValues[] = {
    {"unknown", 0},
    {"ok", 1},
    {"too_cold", 2},
    {"too_hot", 3},
};
inline constexpr Enumeration kCharge{kChargeValues, 4};

inline constexpr Value kImageValues[] = {
    {"confirmed", 0},
    {"probation", 1},
    {"reverted", 2},
    {"refused", 3},
};
inline constexpr Enumeration kImage{kImageValues, 4};

inline constexpr Value kSettingsFallbackValues[] = {
    {"none", 0},
    {"prior", 1},
    {"defaults", 2},
};
inline constexpr Enumeration kSettingsFallback{kSettingsFallbackValues, 3};

inline constexpr Value kHubImageValues[] = {
    {"none", 0},
    {"missing", 1},
    {"corrupt", 2},
    {"unreadable", 3},
    {"writing", 4},
    {"held", 5},
};
inline constexpr Enumeration kHubImage{kHubImageValues, 6};

inline constexpr Value kExportReferenceValues[] = {
    {"none", 0},
    {"go", 1},
    {"own", 2},
};
inline constexpr Enumeration kExportReference{kExportReferenceValues, 3};

inline constexpr Value kBravoValues[] = {
    {"waiting", 1},
    {"live", 2},
    {"link_down", 3},
    {"receiver_down", 4},
    {"no_utc", 5},
    {"gps_off", 6},
    {"waiting_gps_off", 7},
    {"waiting_utc", 8},
    {"finds_fix", 9},
    {"cell_low", 10},
    {"untimed", 11},
};
inline constexpr Enumeration kBravo{kBravoValues, 11};

inline constexpr Value kUtcSourceValues[] = {
    {"own", 0},
    {"go", 1},
};
inline constexpr Enumeration kUtcSource{kUtcSourceValues, 2};

inline constexpr Value kGnssStageValues[] = {
    {"silent", 0},
    {"blind", 1},
    {"solving", 2},
    {"fixed", 3},
};
inline constexpr Enumeration kGnssStage{kGnssStageValues, 4};

inline constexpr Value kClimbSourceValues[] = {
    {"unknown", 0},
    {"gnss", 1},
    {"barometric", 2},
};
inline constexpr Enumeration kClimbSource{kClimbSourceValues, 3};

inline constexpr Value kProductValues[] = {
    {"go", 0},
    {"bravo", 1},
    {"skypost", 2},
};
inline constexpr Enumeration kProduct{kProductValues, 3};

inline constexpr Value kVariantValues[] = {
    {"standard", 0},
    {"plus", 1},
    {"deck", 2},
};
inline constexpr Enumeration kVariant{kVariantValues, 3};

inline constexpr Value kLogValues[] = {
    {"flights", 1},
    {"diagnostics", 2},
};
inline constexpr Enumeration kLog{kLogValues, 2};

inline constexpr Value kCaptureProfileValues[] = {
    {"full", 0},
    {"power_run", 1},
    {"flight_run", 2},
    {"stop", 3},
    {"mode_s", 4},
    {"screen", 5},
};
inline constexpr Enumeration kCaptureProfile{kCaptureProfileValues, 6};

inline constexpr Value kStagedCheckValues[] = {
    {"unchecked", 0},
    {"matched", 1},
    {"damaged", 2},
    {"unreadable", 3},
    {"undigested", 4},
};
inline constexpr Enumeration kStagedCheck{kStagedCheckValues, 5};

inline constexpr Value kSwapTypeValues[] = {
    {"unknown", 0},
    {"none", 1},
    {"test", 2},
    {"permanent", 3},
    {"revert", 4},
    {"fail", 5},
    {"panic", 6},
};
inline constexpr Enumeration kSwapType{kSwapTypeValues, 7};

inline constexpr Value kProofValues[] = {
    {"none", 0},
    {"booted", 1},
    {"started", 2},
    {"gnss_heard", 3},
    {"hub_bootable", 4},
    {"proven", 5},
    {"confirm_failed", 6},
};
inline constexpr Enumeration kProof{kProofValues, 7};

inline constexpr Value kNoTxValues[] = {
    {"address", 1},
    {"radio", 2},
    {"gnss", 3},
    {"fix", 4},
    {"utc", 5},
    {"pps", 6},
    {"held", 7},
};
inline constexpr Enumeration kNoTx{kNoTxValues, 7};

inline constexpr Value kScreenTestValues[] = {
    {"electrical", 1},
    {"stock", 2},
    {"held", 3},
    {"split", 4},
    {"vcom", 5},
    {"lilygo", 6},
    {"reink", 7},
    {"reink5", 8},
    {"lilygo_fast", 9},
    {"rested", 10},
};
inline constexpr Enumeration kScreenTest{kScreenTestValues, 10};

inline constexpr Value kRelayModeValues[] = {
    {"normal", 0},
    {"wide", 1},
};
inline constexpr Enumeration kRelayMode{kRelayModeValues, 2};

inline constexpr Value kFeedSourceValues[] = {
    {"ogn", 0},
    {"adsbfi", 1},
    {"both", 2},
};
inline constexpr Enumeration kFeedSource{kFeedSourceValues, 3};

inline constexpr Value kCapabilityValues[] = {
    {"station_status", 0},
    {"diagnostics", 1},
    {"protocols", 2},
    {"browsers", 3},
    {"capture", 4},
    {"pairing", 5},
    {"aircraft_list", 6},
    {"flight_log", 7},
    {"nmea", 8},
    {"recovery", 9},
    {"power_off", 10},
    {"gnss_cold_start", 11},
    {"wifi_update", 12},
};
inline constexpr Enumeration kCapability{kCapabilityValues, 13};

inline constexpr Value kStationRelayValues[] = {
    {"battery_flat", 0},
    {"no_pps", 1},
    {"not_activated", 2},
    {"airtime", 3},
    {"no_wifi", 4},
    {"no_feed", 5},
    {"list_old", 6},
    {"no_aircraft", 7},
    {"relaying", 8},
};
inline constexpr Enumeration kStationRelay{kStationRelayValues, 9};

inline constexpr Value kWifiStatusValues[] = {
    {"disconnected", 0},
    {"connecting", 1},
    {"connected", 2},
};
inline constexpr Enumeration kWifiStatus{kWifiStatusValues, 3};

inline constexpr Value kWifiJoinErrorValues[] = {
    {"none", 0},
    {"failed", 1},
    {"wrong_password", 2},
    {"timed_out", 3},
    {"not_found", 4},
    {"no_address", 5},
};
inline constexpr Enumeration kWifiJoinError{kWifiJoinErrorValues, 6};

inline constexpr Value kFeedErrorValues[] = {
    {"none", 0},
    {"no_network", 1},
    {"name_not_resolved", 2},
    {"connection_refused", 3},
    {"timed_out", 4},
    {"closed_by_server", 5},
    {"request_rejected", 6},
    {"line_too_long", 7},
};
inline constexpr Enumeration kFeedError{kFeedErrorValues, 8};

inline constexpr Value kStationUpdateValues[] = {
    {"on_trial", 0},
    {"up_to_date", 1},
    {"waiting", 2},
    {"downloading", 3},
    {"verifying", 4},
    {"rebooting", 5},
    {"refused_older", 6},
    {"failed", 7},
    {"rolling_back", 8},
};
inline constexpr Enumeration kStationUpdate{kStationUpdateValues, 9};

inline constexpr Value kCommandValues[] = {
    {"acknowledgement", 0},
    {"get", 1},
    {"config", 2},
    {"defaults", 3},
    {"set", 4},
    {"status", 5},
    {"timing", 6},
    {"flash", 7},
    {"radio", 8},
    {"diagnostics", 9},
    {"update", 10},
    {"dfu", 11},
    {"recovery", 12},
    {"power_off", 13},
    {"challenge", 14},
    {"register", 15},
    {"registration", 16},
    {"unlock", 17},
    {"list", 18},
    {"read", 19},
    {"erase", 20},
    {"log", 21},
    {"session", 22},
    {"chunk", 23},
    {"gnss_cold_start", 24},
    {"ownship", 25},
    {"observation", 26},
    {"health", 27},
    {"peer_claim", 28},
    {"capture", 29},
    {"browser_challenge", 30},
    {"trust_browser", 31},
    {"browsers", 32},
    {"browser", 33},
    {"forget_browser", 34},
    {"install_report", 35},
    {"protocols", 36},
    {"attest", 37},
    {"attestation", 38},
    {"identity", 39},
    {"pair", 40},
    {"aircraft_list", 41},
    {"aircraft", 42},
    {"station_status", 43},
};
inline constexpr Enumeration kCommand{kCommandValues, 44};

inline constexpr Key kAcknowledgementKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"acknowledge", 1, Type::Boolean, nullptr, 0, true, nullptr},
    {"pending", 2, Type::Boolean, nullptr, 0, false, nullptr},
    {"reason", 3, Type::Enum, &kReason, 0, false, nullptr},
    {"by", 4, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kGetKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
};

inline constexpr Key kConfigKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"version", 1, Type::Unsigned, nullptr, 0, false, nullptr},
    {"address", 2, Type::Unsigned, nullptr, 0, false, nullptr},
    {"address_mapping_table", 3, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_type", 4, Type::Unsigned, nullptr, 0, false, nullptr},
    {"units", 7, Type::Enum, &kUnits, 0, false, nullptr},
    {"callsign", 8, Type::Text, nullptr, 0, false, nullptr},
    {"battery_offset_mv", 9, Type::Integer, nullptr, 0, false, nullptr},
    {"frequency_trim_e1_ppm", 10, Type::Integer, nullptr, 0, false, nullptr},
    {"aircraft_address", 11, Type::Unsigned, nullptr, 0, false, nullptr},
    {"alarm", 12, Type::Enum, &kAlarm, 0, false, nullptr},
    {"alarm_from_go", 13, Type::Boolean, nullptr, 0, false, nullptr},
    {"annunciator_fitted", 14, Type::Boolean, nullptr, 0, false, nullptr},
    {"paired_tag", 15, Type::Unsigned, nullptr, 0, false, nullptr},
    {"flarm_id", 16, Type::Unsigned, nullptr, 0, false, nullptr},
    {"panel_drive", 17, Type::Enum, &kPanelDrive, 0, false, nullptr},
    {"power_switch", 18, Type::Enum, &kPowerSwitch, 0, false, nullptr},
    {"firmware_channel", 19, Type::Enum, &kFirmwareChannel, 0, false, nullptr},
    {"firmware_channel_at", 20, Type::Unsigned, nullptr, 0, false, nullptr},
    {"plot", 21, Type::Enum, &kPlot, 0, false, nullptr},
    {"mode_s", 22, Type::Boolean, nullptr, 0, false, nullptr},
    {"aircraft_count", 23, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_in_use", 24, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_revision", 25, Type::Unsigned, nullptr, 0, false, nullptr},
    {"edit_aircraft", 26, Type::Unsigned, nullptr, 0, false, nullptr},
    {"add_aircraft", 27, Type::Boolean, nullptr, 0, false, nullptr},
    {"use_aircraft", 28, Type::Unsigned, nullptr, 0, false, nullptr},
    {"delete_aircraft", 29, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_used_before", 30, Type::Unsigned, nullptr, 0, false, nullptr},
    {"station_name", 31, Type::Text, nullptr, 0, false, "skypost"},
    {"wifi_ssid", 32, Type::Text, nullptr, 0, false, "skypost"},
    {"wifi_passphrase", 33, Type::Text, nullptr, 0, false, "skypost"},
    {"relay_mode", 34, Type::Enum, &kRelayMode, 0, false, "skypost"},
    {"feed_source", 35, Type::Enum, &kFeedSource, 0, false, "skypost"},
    {"ogn_host", 36, Type::Text, nullptr, 0, false, "skypost"},
    {"ogn_port", 37, Type::Unsigned, nullptr, 0, false, "skypost"},
    {"adsbfi_host", 38, Type::Text, nullptr, 0, false, "skypost"},
    {"adsbfi_port", 39, Type::Unsigned, nullptr, 0, false, "skypost"},
    {"antenna_gain_centi_dbd", 40, Type::Integer, nullptr, 0, false, "skypost"},
    {"cable_loss_centi_db", 41, Type::Integer, nullptr, 0, false, "skypost"},
};

inline constexpr Key kStatusKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"flight", 1, Type::Enum, &kFlight, 0, true, nullptr},
    {"upload", 2, Type::Boolean, nullptr, 0, true, nullptr},
    {"battery_percent", 3, Type::Unsigned, nullptr, 0, false, nullptr},
    {"charging", 4, Type::Boolean, nullptr, 0, true, nullptr},
    {"power_level", 5, Type::Enum, &kPowerLevel, 0, true, nullptr},
    {"went_dark_flat", 6, Type::Boolean, nullptr, 0, true, nullptr},
    {"bravo", 8, Type::Enum, &kBravo, 0, false, nullptr},
    {"own_transponder", 9, Type::Unsigned, nullptr, 0, false, nullptr},
    {"own_transponder_callsign", 10, Type::Text, nullptr, 0, false, nullptr},
    {"own_transponder_category", 11, Type::Unsigned, nullptr, 0, false, nullptr},
    {"no_tx", 12, Type::Enum, &kNoTx, 0, false, nullptr},
    {"own_flarm", 13, Type::Unsigned, nullptr, 0, false, nullptr},
    {"charged", 14, Type::Boolean, nullptr, 0, false, nullptr},
    {"screen_test", 15, Type::Enum, &kScreenTest, 0, false, nullptr},
    {"aircraft_revision", 16, Type::Unsigned, nullptr, 0, false, nullptr},
    {"screen_reference", 17, Type::Boolean, nullptr, 0, false, nullptr},
    {"screen_drives", 18, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kTimingKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"part", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"more", 2, Type::Boolean, nullptr, 0, true, nullptr},
    {"pps_us", 3, Type::UnsignedArray, nullptr, 0, false, nullptr},
    {"pps_worst_us", 4, Type::Integer, nullptr, 0, false, nullptr},
    {"pps_samples", 5, Type::Unsigned, nullptr, 0, false, nullptr},
    {"dwell_us", 6, Type::UnsignedArray, nullptr, 0, false, nullptr},
    {"dwell_worst_us", 7, Type::Integer, nullptr, 0, false, nullptr},
    {"dwell_samples", 8, Type::Unsigned, nullptr, 0, false, nullptr},
    {"holdover_events", 9, Type::Unsigned, nullptr, 0, false, nullptr},
    {"missed", 10, Type::Unsigned, nullptr, 0, false, nullptr},
    {"refused", 11, Type::Unsigned, nullptr, 0, false, nullptr},
    {"switch_hop_us", 12, Type::Unsigned, nullptr, 0, false, nullptr},
    {"switch_to_o_band_us", 13, Type::Unsigned, nullptr, 0, false, nullptr},
    {"switch_to_m_band_us", 14, Type::Unsigned, nullptr, 0, false, nullptr},
    {"late_dwells", 15, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kFlashKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"writable", 1, Type::Boolean, nullptr, 0, true, nullptr},
    {"requests", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"writes", 3, Type::Unsigned, nullptr, 0, true, nullptr},
    {"forced", 4, Type::Unsigned, nullptr, 0, true, nullptr},
    {"worst_wait_ms", 5, Type::Unsigned, nullptr, 0, true, nullptr},
    {"pending", 6, Type::Boolean, nullptr, 0, true, nullptr},
    {"budget_ms", 7, Type::Unsigned, nullptr, 0, true, nullptr},
    {"bound_ms", 8, Type::Unsigned, nullptr, 0, true, nullptr},
};

inline constexpr Key kDiagnosticsKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"group", 1, Type::Enum, &kGroup, 0, true, nullptr},
    {"part", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"more", 3, Type::Boolean, nullptr, 0, true, nullptr},
    {"uptime_s", 4, Type::Unsigned, nullptr, 0, false, nullptr},
    {"reset", 5, Type::Enum, &kReset, 0, false, nullptr},
    {"link_drops", 6, Type::Unsigned, nullptr, 0, false, nullptr},
    {"noise_dbm", 7, Type::Integer, nullptr, 0, false, nullptr},
    {"duty_permille", 8, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_ok", 9, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_bad", 10, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_wait", 11, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_type", 12, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_unframed", 13, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_miskeyed", 14, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_noise", 15, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_named", 16, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_ok", 17, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_lost", 18, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_named", 19, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_keyed_us", 20, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_span_us", 21, Type::Unsigned, nullptr, 0, false, nullptr},
    {"range_refused", 22, Type::Unsigned, nullptr, 0, false, nullptr},
    {"dio1_armed", 23, Type::Boolean, nullptr, 0, false, nullptr},
    {"dio1_edges", 24, Type::Unsigned, nullptr, 0, false, nullptr},
    {"dio1_missed", 25, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tracked", 26, Type::Unsigned, nullptr, 0, false, nullptr},
    {"alarm", 27, Type::Unsigned, nullptr, 0, false, nullptr},
    {"fixes", 28, Type::Unsigned, nullptr, 0, false, nullptr},
    {"valid", 29, Type::Boolean, nullptr, 0, false, nullptr},
    {"baud", 30, Type::Unsigned, nullptr, 0, false, nullptr},
    {"config", 31, Type::Enum, &kGnssConfig, 0, false, nullptr},
    {"raises", 32, Type::Unsigned, nullptr, 0, false, nullptr},
    {"raise_fallbacks", 33, Type::Unsigned, nullptr, 0, false, nullptr},
    {"solution_phase_ms", 34, Type::Unsigned, nullptr, 0, false, nullptr},
    {"overruns", 35, Type::Unsigned, nullptr, 0, false, nullptr},
    {"identified", 36, Type::Boolean, nullptr, 0, false, nullptr},
    {"firmware", 37, Type::Text, nullptr, 0, false, nullptr},
    {"reject", 38, Type::Enum, &kReject, 0, false, nullptr},
    {"rejected", 39, Type::Unsigned, nullptr, 0, false, nullptr},
    {"residual_m", 40, Type::Unsigned, nullptr, 0, false, nullptr},
    {"cell_mv", 41, Type::Unsigned, nullptr, 0, false, nullptr},
    {"percent", 42, Type::Unsigned, nullptr, 0, false, nullptr},
    {"battery_valid", 43, Type::Boolean, nullptr, 0, false, nullptr},
    {"charging", 44, Type::Boolean, nullptr, 0, false, nullptr},
    {"power_level", 45, Type::Enum, &kPowerLevel, 0, false, nullptr},
    {"supply_warnings", 46, Type::Unsigned, nullptr, 0, false, nullptr},
    {"implausible", 47, Type::Unsigned, nullptr, 0, false, nullptr},
    {"die_temperature_c", 48, Type::Integer, nullptr, 0, false, nullptr},
    {"charge", 49, Type::Enum, &kCharge, 0, false, nullptr},
    {"charge_warnings", 50, Type::Unsigned, nullptr, 0, false, nullptr},
    {"frames", 51, Type::Unsigned, nullptr, 0, false, nullptr},
    {"frame_rate_hz", 52, Type::Unsigned, nullptr, 0, false, nullptr},
    {"dropped", 54, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rearms", 55, Type::Unsigned, nullptr, 0, false, nullptr},
    {"resets", 56, Type::Unsigned, nullptr, 0, false, nullptr},
    {"command_errors", 57, Type::Unsigned, nullptr, 0, false, nullptr},
    {"errors", 58, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rssi_dbm", 59, Type::UnsignedArray, nullptr, 0, false, nullptr},
    {"crc", 60, Type::Unsigned, nullptr, 0, false, nullptr},
    {"unsupported", 61, Type::Unsigned, nullptr, 0, false, nullptr},
    {"folded", 62, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft", 63, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_held_for_b5", 64, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rx_status", 65, Type::Unsigned, nullptr, 0, false, nullptr},
    {"uplink_stale", 66, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_given_up", 67, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_deferred", 68, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_forced", 69, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_busy_missed", 70, Type::Unsigned, nullptr, 0, false, nullptr},
    {"armed", 71, Type::Boolean, nullptr, 0, false, nullptr},
    {"profile", 72, Type::Enum, &kCaptureProfile, 0, false, nullptr},
    {"session", 73, Type::Unsigned, nullptr, 0, false, nullptr},
    {"records", 74, Type::Unsigned, nullptr, 0, false, nullptr},
    {"records_dropped", 75, Type::Unsigned, nullptr, 0, false, nullptr},
    {"sectors", 76, Type::Unsigned, nullptr, 0, false, nullptr},
    {"keeps_s", 77, Type::Unsigned, nullptr, 0, false, nullptr},
    {"takes_sectors", 78, Type::Unsigned, nullptr, 0, false, nullptr},
    {"evicts_flights", 79, Type::Unsigned, nullptr, 0, false, nullptr},
    {"keeps_full_s", 80, Type::Unsigned, nullptr, 0, false, nullptr},
    {"keeps_power_run_s", 81, Type::Unsigned, nullptr, 0, false, nullptr},
    {"uplink_frames", 82, Type::Unsigned, nullptr, 0, false, nullptr},
    {"uplink_bad", 83, Type::Unsigned, nullptr, 0, false, nullptr},
    {"uplink_targets", 84, Type::Unsigned, nullptr, 0, false, nullptr},
    {"formats", 85, Type::UnsignedArray, nullptr, 0, false, nullptr},
    {"transponders", 86, Type::Unsigned, nullptr, 0, false, nullptr},
    {"mode_s", 87, Type::Unsigned, nullptr, 0, false, nullptr},
    {"mode_s_altitude", 88, Type::Unsigned, nullptr, 0, false, nullptr},
    {"unmatched", 89, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_held_for_fix", 90, Type::Unsigned, nullptr, 0, false, nullptr},
    {"tx_redrawn_for_fix", 91, Type::Unsigned, nullptr, 0, false, nullptr},
    {"receiver_recoveries", 92, Type::Unsigned, nullptr, 0, false, nullptr},
    {"link_drop_reason", 94, Type::Unsigned, nullptr, 0, false, nullptr},
    {"no_tx", 95, Type::Enum, &kNoTx, 0, false, nullptr},
    {"irq_armed", 96, Type::Boolean, nullptr, 0, false, nullptr},
    {"failed_writes", 97, Type::Unsigned, nullptr, 0, false, nullptr},
    {"receiver_band", 98, Type::Enum, &kGnssBand, 0, false, nullptr},
    {"keeps_mode_s_s", 99, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kUpdateKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"image", 1, Type::Enum, &kImage, 0, true, nullptr},
    {"from", 2, Type::Text, nullptr, 0, false, nullptr},
    {"to", 3, Type::Text, nullptr, 0, false, nullptr},
    {"settings", 4, Type::Enum, &kSettingsFallback, 0, false, nullptr},
    {"swap_powered", 5, Type::Boolean, nullptr, 0, true, nullptr},
    {"imu", 6, Type::Enum, &kHubImage, 0, true, nullptr},
    {"imu_digest", 7, Type::Bytes, nullptr, 8, false, nullptr},
    {"downgrade", 8, Type::Boolean, nullptr, 0, false, nullptr},
    {"key", 9, Type::Bytes, nullptr, 4, false, nullptr},
    {"bootloader_keys", 11, Type::Bytes, nullptr, 0, false, nullptr},
    {"panel", 12, Type::Bytes, nullptr, 21, false, nullptr},
};

inline constexpr Key kDfuKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"version", 1, Type::Text, nullptr, 0, true, nullptr},
};

inline constexpr Key kRecoveryKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
};

inline constexpr Key kPowerOffKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
};

inline constexpr Key kChallengeKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"nonce", 1, Type::Bytes, nullptr, 16, true, nullptr},
    {"server_key_id", 2, Type::Bytes, nullptr, 4, true, nullptr},
};

inline constexpr Key kRegisterKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"server_nonce", 1, Type::Bytes, nullptr, 16, true, nullptr},
    {"signature", 2, Type::Bytes, nullptr, 64, true, nullptr},
};

inline constexpr Key kRegistrationKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"device_id", 1, Type::Bytes, nullptr, 8, true, nullptr},
    {"public_key", 2, Type::Bytes, nullptr, 32, true, nullptr},
    {"version", 3, Type::Text, nullptr, 0, true, nullptr},
    {"server_key_id", 4, Type::Bytes, nullptr, 4, true, nullptr},
    {"release", 5, Type::Boolean, nullptr, 0, true, nullptr},
    {"signature", 6, Type::Bytes, nullptr, 64, true, nullptr},
    {"product", 7, Type::Enum, &kProduct, 0, true, nullptr},
    {"variant", 8, Type::Enum, &kVariant, 0, true, nullptr},
    {"bluetooth_tag", 9, Type::Unsigned, nullptr, 0, true, nullptr},
};

inline constexpr Key kUnlockKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"serial", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"signature", 2, Type::Bytes, nullptr, 64, true, nullptr},
};

inline constexpr Key kListKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"log", 1, Type::Enum, &kLog, 0, false, nullptr},
    {"index", 2, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kReadKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"log", 1, Type::Enum, &kLog, 0, false, nullptr},
    {"session", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"from", 3, Type::Unsigned, nullptr, 0, false, nullptr},
    {"count", 4, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kEraseKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"log", 1, Type::Enum, &kLog, 0, false, nullptr},
};

inline constexpr Key kLogKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"log", 1, Type::Enum, &kLog, 0, false, nullptr},
    {"acknowledge", 2, Type::Boolean, nullptr, 0, true, nullptr},
    {"reason", 3, Type::Enum, &kReason, 0, false, nullptr},
    {"sessions", 4, Type::Unsigned, nullptr, 0, false, nullptr},
    {"truncated", 5, Type::Boolean, nullptr, 0, false, nullptr},
};

inline constexpr Key kSessionKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"log", 1, Type::Enum, &kLog, 0, false, nullptr},
    {"index", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"of", 3, Type::Unsigned, nullptr, 0, true, nullptr},
    {"session", 4, Type::Unsigned, nullptr, 0, true, nullptr},
    {"records", 5, Type::Unsigned, nullptr, 0, true, nullptr},
    {"closed", 6, Type::Boolean, nullptr, 0, true, nullptr},
    {"truncated", 7, Type::Boolean, nullptr, 0, true, nullptr},
    {"first", 8, Type::Unsigned, nullptr, 0, false, nullptr},
    {"recording", 9, Type::Boolean, nullptr, 0, false, nullptr},
};

inline constexpr Key kChunkKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"log", 1, Type::Enum, &kLog, 0, false, nullptr},
    {"session", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"from", 3, Type::Unsigned, nullptr, 0, true, nullptr},
    {"ends_session", 4, Type::Boolean, nullptr, 0, true, nullptr},
    {"records", 5, Type::Bytes, nullptr, 0, true, nullptr},
};

inline constexpr Key kGnssColdStartKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
};

inline constexpr Key kOwnshipKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"aircraft_type", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"width", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"hot_spot", 3, Type::Unsigned, nullptr, 0, true, nullptr},
    {"rows", 4, Type::Bytes, nullptr, 0, true, nullptr},
};

inline constexpr Key kObservationKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"address", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"boot_epoch", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"sequence", 3, Type::Unsigned, nullptr, 0, true, nullptr},
    {"at_s", 4, Type::Unsigned, nullptr, 0, true, nullptr},
    {"into_ms", 5, Type::Unsigned, nullptr, 0, false, nullptr},
    {"latitude_1e7", 6, Type::Integer, nullptr, 0, false, nullptr},
    {"longitude_1e7", 7, Type::Integer, nullptr, 0, false, nullptr},
    {"altitude_m", 8, Type::Integer, nullptr, 0, false, nullptr},
    {"altitude_age_ms", 9, Type::Integer, nullptr, 0, false, nullptr},
    {"pressure_altitude_ft", 10, Type::Integer, nullptr, 0, false, nullptr},
    {"pressure_altitude_age_ms", 11, Type::Integer, nullptr, 0, false, nullptr},
    {"speed_q", 12, Type::Unsigned, nullptr, 0, false, nullptr},
    {"track_c9", 13, Type::Unsigned, nullptr, 0, false, nullptr},
    {"speed_age_ms", 14, Type::Integer, nullptr, 0, false, nullptr},
    {"climb_e8", 15, Type::Integer, nullptr, 0, false, nullptr},
    {"climb_source", 16, Type::Enum, &kClimbSource, 0, false, nullptr},
    {"climb_age_ms", 17, Type::Integer, nullptr, 0, false, nullptr},
    {"flight_state", 18, Type::Enum, &kFlight, 0, false, nullptr},
    {"flight_state_age_ms", 19, Type::Integer, nullptr, 0, false, nullptr},
    {"aircraft_category", 20, Type::Unsigned, nullptr, 0, false, nullptr},
    {"adsb_version", 21, Type::Unsigned, nullptr, 0, false, nullptr},
    {"gva", 22, Type::Unsigned, nullptr, 0, false, nullptr},
    {"callsign", 23, Type::Text, nullptr, 0, false, nullptr},
    {"callsign_heard_s", 24, Type::Unsigned, nullptr, 0, false, nullptr},
    {"rssi_dbm", 25, Type::Integer, nullptr, 0, false, nullptr},
    {"address_mapping_table", 26, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kHealthKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"protocol_version", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"boot_epoch", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"listening", 3, Type::Boolean, nullptr, 0, true, nullptr},
    {"utc_valid", 4, Type::Boolean, nullptr, 0, true, nullptr},
    {"last_sequence", 5, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_address_set", 6, Type::Boolean, nullptr, 0, true, nullptr},
    {"export_reference", 11, Type::Enum, &kExportReference, 0, true, nullptr},
    {"paired", 12, Type::Boolean, nullptr, 0, true, nullptr},
    {"own_transponder", 13, Type::Unsigned, nullptr, 0, false, nullptr},
    {"own_transponder_callsign", 14, Type::Text, nullptr, 0, false, nullptr},
    {"own_transponder_category", 15, Type::Unsigned, nullptr, 0, false, nullptr},
    {"firmware", 16, Type::Text, nullptr, 0, false, nullptr},
    {"battery_percent", 17, Type::Unsigned, nullptr, 0, false, nullptr},
    {"charging", 18, Type::Boolean, nullptr, 0, true, nullptr},
    {"power_level", 19, Type::Enum, &kPowerLevel, 0, true, nullptr},
    {"frame_rate_hz", 20, Type::Unsigned, nullptr, 0, false, nullptr},
    {"dismissed_announcement", 21, Type::Unsigned, nullptr, 0, false, nullptr},
    {"gnss_stage", 22, Type::Enum, &kGnssStage, 0, false, nullptr},
    {"satellites", 23, Type::Unsigned, nullptr, 0, false, nullptr},
    {"utc_source", 24, Type::Enum, &kUtcSource, 0, false, nullptr},
    {"latitude_1e7", 25, Type::Integer, nullptr, 0, false, nullptr},
    {"longitude_1e7", 26, Type::Integer, nullptr, 0, false, nullptr},
    {"position_age_ms", 27, Type::Unsigned, nullptr, 0, false, nullptr},
    {"altitude_m", 28, Type::Integer, nullptr, 0, false, nullptr},
    {"speed_q", 29, Type::Unsigned, nullptr, 0, false, nullptr},
    {"track_c9", 30, Type::Unsigned, nullptr, 0, false, nullptr},
    {"charged", 31, Type::Boolean, nullptr, 0, false, nullptr},
    {"power_off", 32, Type::Boolean, nullptr, 0, false, nullptr},
    {"utc_s", 33, Type::Unsigned, nullptr, 0, false, nullptr},
    {"altitude_msl_m", 34, Type::Integer, nullptr, 0, false, nullptr},
    {"hdop_e2", 35, Type::Unsigned, nullptr, 0, false, nullptr},
    {"vdop_e2", 36, Type::Unsigned, nullptr, 0, false, nullptr},
    {"flight_state", 37, Type::Enum, &kFlight, 0, false, nullptr},
};

inline constexpr Key kPeerClaimKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"boot_epoch", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"at_s", 2, Type::Unsigned, nullptr, 0, false, nullptr},
    {"into_ms", 3, Type::Unsigned, nullptr, 0, false, nullptr},
    {"latitude_1e7", 4, Type::Integer, nullptr, 0, false, nullptr},
    {"longitude_1e7", 5, Type::Integer, nullptr, 0, false, nullptr},
    {"position_age_ms", 6, Type::Unsigned, nullptr, 0, false, nullptr},
    {"altitude_hae_mm", 7, Type::Integer, nullptr, 0, false, nullptr},
    {"altitude_hae_age_ms", 8, Type::Unsigned, nullptr, 0, false, nullptr},
    {"pressure_altitude_mm", 9, Type::Integer, nullptr, 0, false, nullptr},
    {"pressure_altitude_age_ms", 10, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_address", 11, Type::Unsigned, nullptr, 0, false, nullptr},
    {"paired", 18, Type::Boolean, nullptr, 0, true, nullptr},
    {"alarm", 19, Type::Enum, &kAlarm, 0, true, nullptr},
    {"announcing", 20, Type::Enum, &kAlarmLevel, 0, true, nullptr},
    {"announcement", 21, Type::Unsigned, nullptr, 0, true, nullptr},
    {"undismissed", 22, Type::Enum, &kAlarmLevel, 0, true, nullptr},
    {"power_off", 23, Type::Boolean, nullptr, 0, false, nullptr},
    {"backlight_permille", 24, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kCaptureKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"profile", 1, Type::Enum, &kCaptureProfile, 0, true, nullptr},
};

inline constexpr Key kBrowserChallengeKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"nonce", 1, Type::Bytes, nullptr, 16, true, nullptr},
};

inline constexpr Key kTrustBrowserKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"key", 1, Type::Bytes, nullptr, 32, true, nullptr},
    {"signature", 2, Type::Bytes, nullptr, 64, true, nullptr},
    {"label", 3, Type::Text, nullptr, 0, false, nullptr},
};

inline constexpr Key kBrowsersKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"index", 1, Type::Unsigned, nullptr, 0, true, nullptr},
};

inline constexpr Key kBrowserKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"index", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"count", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"id", 3, Type::Bytes, nullptr, 8, false, nullptr},
    {"label", 4, Type::Text, nullptr, 0, false, nullptr},
};

inline constexpr Key kForgetBrowserKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"id", 1, Type::Bytes, nullptr, 8, true, nullptr},
};

inline constexpr Key kInstallReportKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"check", 1, Type::Enum, &kStagedCheck, 0, false, nullptr},
    {"swap", 2, Type::Enum, &kSwapType, 0, false, nullptr},
    {"request_error", 3, Type::Integer, nullptr, 0, false, nullptr},
    {"boots", 4, Type::Unsigned, nullptr, 0, false, nullptr},
    {"probation_boots", 5, Type::Unsigned, nullptr, 0, false, nullptr},
    {"proof", 6, Type::Enum, &kProof, 0, false, nullptr},
    {"reset", 7, Type::Enum, &kReset, 0, false, nullptr},
    {"landed_check", 8, Type::Enum, &kStagedCheck, 0, false, nullptr},
    {"staged_key", 9, Type::Bytes, nullptr, 4, false, nullptr},
};

inline constexpr Key kProtocolsKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"adsb_version", 1, Type::Text, nullptr, 0, false, nullptr},
    {"adsl_version", 2, Type::Text, nullptr, 0, false, nullptr},
    {"alptas_version", 3, Type::Text, nullptr, 0, false, nullptr},
};

inline constexpr Key kAttestKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"server_nonce", 1, Type::Bytes, nullptr, 16, true, nullptr},
};

inline constexpr Key kAttestationKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"product", 1, Type::Enum, &kProduct, 0, true, nullptr},
    {"variant", 2, Type::Enum, &kVariant, 0, true, nullptr},
    {"version", 3, Type::Text, nullptr, 0, true, nullptr},
    {"release", 4, Type::Boolean, nullptr, 0, true, nullptr},
    {"device_id", 5, Type::Bytes, nullptr, 8, true, nullptr},
    {"signature", 6, Type::Bytes, nullptr, 64, true, nullptr},
};

inline constexpr Key kIdentityKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"product", 1, Type::Enum, &kProduct, 0, true, nullptr},
    {"variant", 2, Type::Enum, &kVariant, 0, true, nullptr},
    {"version", 3, Type::Text, nullptr, 0, true, nullptr},
    {"release", 4, Type::Boolean, nullptr, 0, true, nullptr},
    {"device_id", 5, Type::Bytes, nullptr, 8, true, nullptr},
    {"bluetooth_tag", 6, Type::Unsigned, nullptr, 0, true, nullptr},
    {"usb_link", 7, Type::Boolean, nullptr, 0, false, nullptr},
    {"capabilities", 8, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kPairKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"tag", 1, Type::Unsigned, nullptr, 0, true, nullptr},
};

inline constexpr Key kAircraftListKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"index", 1, Type::Unsigned, nullptr, 0, true, nullptr},
};

inline constexpr Key kAircraftKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"index", 1, Type::Unsigned, nullptr, 0, true, nullptr},
    {"aircraft_count", 2, Type::Unsigned, nullptr, 0, true, nullptr},
    {"aircraft_revision", 3, Type::Unsigned, nullptr, 0, true, nullptr},
    {"aircraft_type", 4, Type::Unsigned, nullptr, 0, false, nullptr},
    {"callsign", 5, Type::Text, nullptr, 0, false, nullptr},
    {"aircraft_address", 6, Type::Unsigned, nullptr, 0, false, nullptr},
    {"flarm_id", 7, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Key kStationStatusKeys[] = {
    {"command", 0, Type::Enum, &kCommand, 0, false, nullptr},
    {"relay", 1, Type::Enum, &kStationRelay, 0, true, nullptr},
    {"power_level", 2, Type::Enum, &kPowerLevel, 0, false, nullptr},
    {"external_power", 3, Type::Boolean, nullptr, 0, false, nullptr},
    {"charging", 4, Type::Boolean, nullptr, 0, false, nullptr},
    {"battery_percent", 5, Type::Unsigned, nullptr, 0, false, nullptr},
    {"wifi", 6, Type::Enum, &kWifiStatus, 0, false, nullptr},
    {"wifi_join_error", 7, Type::Enum, &kWifiJoinError, 0, false, nullptr},
    {"wifi_rssi_dbm", 8, Type::Integer, nullptr, 0, false, nullptr},
    {"feed_source", 9, Type::Enum, &kFeedSource, 0, false, nullptr},
    {"ogn_connected", 10, Type::Boolean, nullptr, 0, false, nullptr},
    {"adsbfi_connected", 11, Type::Boolean, nullptr, 0, false, nullptr},
    {"feed_error", 12, Type::Enum, &kFeedError, 0, false, nullptr},
    {"gnss_fix", 13, Type::Boolean, nullptr, 0, false, nullptr},
    {"satellites", 14, Type::Unsigned, nullptr, 0, false, nullptr},
    {"pps_locked", 15, Type::Boolean, nullptr, 0, false, nullptr},
    {"radio_healthy", 16, Type::Boolean, nullptr, 0, false, nullptr},
    {"airtime_left", 17, Type::Boolean, nullptr, 0, false, nullptr},
    {"airtime_permille", 18, Type::Unsigned, nullptr, 0, false, nullptr},
    {"list_fresh", 19, Type::Boolean, nullptr, 0, false, nullptr},
    {"list_age_s", 20, Type::Unsigned, nullptr, 0, false, nullptr},
    {"aircraft_count", 21, Type::Unsigned, nullptr, 0, false, nullptr},
    {"update_stage", 22, Type::Enum, &kStationUpdate, 0, false, nullptr},
    {"update_progress_percent", 23, Type::Unsigned, nullptr, 0, false, nullptr},
    {"update_checked_s_ago", 24, Type::Unsigned, nullptr, 0, false, nullptr},
};

inline constexpr Frame kFrames[] = {
    {"acknowledgement", 0, events::Endpoint::Config, Sender::Unit, kAcknowledgementKeys, 5},
    {"get", 1, events::Endpoint::Config, Sender::Host, kGetKeys, 1},
    {"config", 2, events::Endpoint::Config, Sender::Unit, kConfigKeys, 40},
    {"defaults", 3, events::Endpoint::Config, Sender::Both, kConfigKeys, 40},
    {"set", 4, events::Endpoint::Config, Sender::Host, kConfigKeys, 40},
    {"status", 5, events::Endpoint::Config, Sender::Both, kStatusKeys, 18},
    {"timing", 6, events::Endpoint::Config, Sender::Both, kTimingKeys, 16},
    {"flash", 7, events::Endpoint::Config, Sender::Both, kFlashKeys, 9},
    {"radio", 8, events::Endpoint::Config, Sender::Both, kDiagnosticsKeys, 98},
    {"diagnostics", 9, events::Endpoint::Config, Sender::Both, kDiagnosticsKeys, 98},
    {"update", 10, events::Endpoint::Config, Sender::Both, kUpdateKeys, 12},
    {"dfu", 11, events::Endpoint::Config, Sender::Host, kDfuKeys, 2},
    {"recovery", 12, events::Endpoint::Config, Sender::Host, kRecoveryKeys, 1},
    {"power_off", 13, events::Endpoint::Config, Sender::Host, kPowerOffKeys, 1},
    {"challenge", 14, events::Endpoint::Config, Sender::Both, kChallengeKeys, 3},
    {"register", 15, events::Endpoint::Config, Sender::Host, kRegisterKeys, 3},
    {"registration", 16, events::Endpoint::Config, Sender::Unit, kRegistrationKeys, 10},
    {"unlock", 17, events::Endpoint::Config, Sender::Host, kUnlockKeys, 3},
    {"list", 18, events::Endpoint::Log, Sender::Host, kListKeys, 3},
    {"read", 19, events::Endpoint::Log, Sender::Host, kReadKeys, 5},
    {"erase", 20, events::Endpoint::Log, Sender::Host, kEraseKeys, 2},
    {"log", 21, events::Endpoint::Log, Sender::Unit, kLogKeys, 6},
    {"session", 22, events::Endpoint::Log, Sender::Unit, kSessionKeys, 10},
    {"chunk", 23, events::Endpoint::Log, Sender::Unit, kChunkKeys, 6},
    {"gnss_cold_start", 24, events::Endpoint::Config, Sender::Host, kGnssColdStartKeys, 1},
    {"ownship", 25, events::Endpoint::Config, Sender::Host, kOwnshipKeys, 5},
    {"observation", 26, events::Endpoint::Peer, Sender::Unit, kObservationKeys, 27},
    {"health", 27, events::Endpoint::Peer, Sender::Unit, kHealthKeys, 34},
    {"peer_claim", 28, events::Endpoint::Peer, Sender::Host, kPeerClaimKeys, 19},
    {"capture", 29, events::Endpoint::Config, Sender::Host, kCaptureKeys, 2},
    {"browser_challenge", 30, events::Endpoint::Config, Sender::Both, kBrowserChallengeKeys, 2},
    {"trust_browser", 31, events::Endpoint::Config, Sender::Host, kTrustBrowserKeys, 4},
    {"browsers", 32, events::Endpoint::Config, Sender::Host, kBrowsersKeys, 2},
    {"browser", 33, events::Endpoint::Config, Sender::Unit, kBrowserKeys, 5},
    {"forget_browser", 34, events::Endpoint::Config, Sender::Host, kForgetBrowserKeys, 2},
    {"install_report", 35, events::Endpoint::Config, Sender::Both, kInstallReportKeys, 10},
    {"protocols", 36, events::Endpoint::Config, Sender::Both, kProtocolsKeys, 4},
    {"attest", 37, events::Endpoint::Config, Sender::Host, kAttestKeys, 2},
    {"attestation", 38, events::Endpoint::Config, Sender::Unit, kAttestationKeys, 7},
    {"identity", 39, events::Endpoint::Config, Sender::Both, kIdentityKeys, 9},
    {"pair", 40, events::Endpoint::Config, Sender::Host, kPairKeys, 2},
    {"aircraft_list", 41, events::Endpoint::Config, Sender::Host, kAircraftListKeys, 2},
    {"aircraft", 42, events::Endpoint::Config, Sender::Unit, kAircraftKeys, 8},
    {"station_status", 43, events::Endpoint::Config, Sender::Both, kStationStatusKeys, 25},
};

}

#endif

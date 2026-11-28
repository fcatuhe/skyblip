#ifndef SKYBLIP_CORE_COMMS_PEER_H
#define SKYBLIP_CORE_COMMS_PEER_H

#include <cstdint>
#include <cstring>
#include <optional>

#include "core/annunciation/call.h"
#include "core/comms/link_registry.h"
#include "core/events/stamp.h"
#include "core/gnss/acquisition.h"
#include "core/model/aircraft.h"
#include "core/power/cutoff.h"
#include "core/util/result.h"
#include "core/util/span.h"
#include "ports/random.h"

namespace skyblip::comms {

// INFO: fc 11nov26 the observation at its widest, the widest peer frame (#177)
constexpr uint16_t kPeerPayloadFloorBytes = 126;

constexpr int kPeerClaimWidestBytes = 82;

// INFO: fc 17nov26 schemas/link.v1.json: protocol_version 2, the Go grading traffic for both units
constexpr uint32_t kPeerProtocolVersion = 2;

// INFO: fc 17nov26 the alarm codes off to loud are common::Alarm's, which core cannot name
constexpr uint8_t kAlarmCodeCeiling = 3;

std::optional<uint32_t> draw_boot_epoch(ports::Random& random);

struct PeerClaim {
    uint32_t boot_epoch{0};
    bool utc_valid{false};
    uint32_t at_s{0};
    bool phase_valid{false};
    uint16_t into_ms{0};
    bool fix_valid{false};
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    uint32_t fix_age_ms{0};
    bool altitude_hae_valid{false};
    int32_t altitude_hae_mm{0};
    uint32_t altitude_hae_age_ms{0};
    bool pressure_altitude_valid{false};
    int32_t pressure_altitude_mm{0};
    uint32_t pressure_altitude_age_ms{0};
    uint32_t aircraft_address{0};
    uint8_t alarm{0};
    annunciation::Call call{};
    bool paired{false};
};

// INFO: fc 11nov26 0 when the frame would not fit capacity, never a frame with a key missing
int write_peer_claim(const PeerClaim& claim, uint8_t* out, int capacity);

// INFO: fc 11nov26 fix_valid and fix_age_ms are the position's, the height has its own pair
Result<PeerClaim> read_peer_claim(ConstByteSpan frame);

enum class ExportReference : uint8_t { None = 0, Go = 1, Own = 2 };

enum class UtcSource : uint8_t { Own = 0, Go = 1 };

// INFO: fc 12nov26 schemas/link.v1.json, observation: a callsign of at most eight characters
constexpr int kPeerCallsignBytes = 9;
// INFO: fc 15nov26 schemas/link.v1.json, health: a version of at most 13 characters, 9.99.99+99999
constexpr int kPeerFirmwareBytes = 14;

struct OwnTransponderHeard {
    uint32_t address{0};
    char callsign[kPeerCallsignBytes]{};
    uint8_t aircraft_category{0};
};

inline bool operator==(const OwnTransponderHeard& a, const OwnTransponderHeard& b) {
    return a.address == b.address && std::strcmp(a.callsign, b.callsign) == 0 &&
           a.aircraft_category == b.aircraft_category;
}

inline bool operator!=(const OwnTransponderHeard& a, const OwnTransponderHeard& b) {
    return !(a == b);
}

inline std::optional<uint32_t> address_of(const std::optional<OwnTransponderHeard>& heard) {
    return heard ? std::optional<uint32_t>(heard->address) : std::nullopt;
}

// INFO: fc 27nov26 Bravo's own fix, which a Go with none plots around and never transmits
struct BravoPosition {
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    uint16_t age_ms{0};
    std::optional<int16_t> altitude_m{};
    std::optional<uint16_t> speed_q{};
    uint16_t track_c9{0};
};

struct PeerHealth {
    uint32_t boot_epoch{0};
    bool listening{false};
    bool utc_valid{false};
    bool aircraft_address_set{false};
    bool last_sequence_valid{false};
    uint32_t last_sequence{0};
    ExportReference export_reference{ExportReference::None};
    bool paired{false};
    std::optional<OwnTransponderHeard> own_transponder{};
    char firmware[kPeerFirmwareBytes]{};
    std::optional<uint8_t> battery_percent{};
    bool charging{false};
    power::PowerLevel power_level{power::PowerLevel::Unknown};
    std::optional<uint32_t> frame_rate_hz{};
    std::optional<uint32_t> dismissed_announcement{};
    std::optional<gnss::Stage> gnss_stage{};
    std::optional<uint8_t> satellites{};
    std::optional<UtcSource> utc_source{};
    std::optional<BravoPosition> position{};
};

int write_health(const PeerHealth& health, uint8_t* out, int capacity);

struct ObservationFrame {
    uint32_t boot_epoch{0};
    uint32_t sequence{0};
    const char* callsign{nullptr};
    bool callsign_heard_valid{false};
    uint32_t callsign_heard_s{0};
};

int write_observation(const model::AircraftObservation& observation, const ObservationFrame& frame,
                      uint8_t* out, int capacity);

struct PeerObservation {
    uint32_t boot_epoch{0};
    uint32_t sequence{0};
    events::Stamp at{};
    model::AircraftObservation observation{};
    char callsign[kPeerCallsignBytes]{};
    uint32_t callsign_heard_s{0};
    bool callsign_dated{false};
};

// INFO: fc 12nov26 what a paired Go makes of its Bravo's health, the status frame's bravo
// | 27nov26 one code for each word the glass says
enum class BravoState : uint8_t {
    Unpaired = 0,
    Waiting = 1,
    Live = 2,
    LinkDown = 3,
    ReceiverDown = 4,
    NoUtc = 5,
    GpsOff = 6,
    WaitingGpsOff = 7,
    WaitingUtc = 8,
    FindsFix = 9,
    CellLow = 10,
    // INFO: fc 28nov26 Bravo exports, but the Go has no UTC second to time its ADS-B on
    Untimed = 11
};

constexpr bool lost(BravoState state) {
    return state == BravoState::LinkDown || state == BravoState::ReceiverDown ||
           state == BravoState::NoUtc || state == BravoState::GpsOff;
}

constexpr bool waiting(BravoState state) {
    return state == BravoState::Waiting || state == BravoState::WaitingGpsOff ||
           state == BravoState::WaitingUtc;
}

constexpr bool relaying(BravoState state) {
    return state == BravoState::Live || state == BravoState::CellLow;
}

constexpr bool dated(BravoState state) {
    return relaying(state) || state == BravoState::FindsFix || state == BravoState::Untimed;
}

Result<link::Command> peer_command(ConstByteSpan frame);
// INFO: fc 11nov26 Invalid without protocol_version, Unsupported for one this build does not speak
Result<PeerHealth> read_health(ConstByteSpan frame);
// INFO: fc 12nov26 at_ms and received are the reader's, on its own clock, so both are left at 0
Result<PeerObservation> read_observation(ConstByteSpan frame);

}  // namespace skyblip::comms

#endif

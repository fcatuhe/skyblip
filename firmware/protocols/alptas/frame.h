#ifndef SKYBLIP_PROTOCOLS_ALPTAS_FRAME_H
#define SKYBLIP_PROTOCOLS_ALPTAS_FRAME_H

#include <cstdint>

#include "protocols/common/status.h"

namespace skyblip::alptas {

constexpr uint32_t kSyncWord = 0xF531FAB6u;

constexpr uint8_t kFrameBytes = 26;
constexpr uint8_t kDataBytes = 24;

constexpr uint8_t kMessageTypePosition = 2;

constexpr uint16_t kCrcInit = 0x051E;

constexpr uint8_t kAddressTypeRandom = 0;
constexpr uint8_t kAddressTypeIcao = 1;
constexpr uint8_t kAddressTypeManufacturer = 2;
constexpr uint8_t kAddressTypeManufacturerExtended = 3;

constexpr uint8_t kUrgencyNormal = 0;
constexpr uint8_t kUrgencyHigh = 1;
constexpr uint8_t kUrgencyPanPan = 2;
constexpr uint8_t kUrgencyMayday = 3;

constexpr uint8_t kVersion3 = 3;

constexpr uint8_t kAircraftTypeGyrocopter = 10;
constexpr uint8_t kAircraftTypeUavCertified = 19;

constexpr uint8_t kAirborneOnGround = 1;
constexpr uint8_t kAirborneFlying = 2;
constexpr uint8_t kAirborneCircling = 3;

uint16_t crc(const uint8_t* data);
void set_crc(uint8_t* frame);
bool crc_ok(const uint8_t* frame);

int correct(uint8_t* frame, const uint8_t* erasures, int max_erasures = 6);
wire::Status receive(uint8_t* frame, const uint8_t* erasures);

constexpr int32_t kKeyWindowS = 18;

wire::Status keyed_second(const uint8_t* frame, uint32_t rx_utc_s, uint32_t& keyed_utc_s);

uint32_t address(const uint8_t* frame);
bool no_track(const uint8_t* frame);

struct Position {
    uint32_t address{0};
    uint8_t address_type{0};
    uint8_t random{0};
    uint16_t address_extension{0};
    uint8_t urgency{kUrgencyNormal};
    bool stealth{false};
    bool no_track{false};
    uint8_t max_version{kVersion3};
    uint8_t fix_quarters{0};
    uint8_t aircraft_type{0};
    uint8_t airborne{0};
    int32_t latitude_1e7{0};
    int32_t longitude_1e7{0};
    int32_t altitude_m{0};
    int32_t turn_rate_cdps{0};
    int32_t speed_e1{0};
    int32_t climb_e1{0};
    uint16_t track_deg{0};
    int32_t horizontal_accuracy_dm{0};
    int32_t vertical_accuracy_qm{0};
    int32_t velocity_accuracy_dmps{0};
    uint8_t sil{0};
    uint8_t sda{0};
    uint8_t nic{0};
};

uint32_t random_address_after(uint32_t address, uint8_t random);

wire::Status decode(const uint8_t* frame, uint32_t rx_utc_s, int32_t reference_latitude_1e7,
                    int32_t reference_longitude_1e7, Position& out);

void encode(uint8_t* frame, const Position& position, uint32_t utc_s);

}

#endif

#ifndef SKYBLIP_PROTOCOLS_ADSL_SOFT_VERSIONING_H
#define SKYBLIP_PROTOCOLS_ADSL_SOFT_VERSIONING_H

#include <cstdint>
#include <optional>

#include "protocols/adsl/packet.h"

namespace skyblip::adsl {

constexpr int32_t kCloseHorizontalM = 1000;
constexpr int32_t kCloseVerticalM = 800;
constexpr int32_t kCloseTcpaS = 30;

std::optional<uint8_t> status_max_version(const Packet& clear);
std::optional<uint8_t> traffic_max_version(const Packet& clear);

bool close_client(int32_t horizontal_m, int32_t vertical_m, int32_t closing_mm_s);

bool issue1_form(Packet& packet, std::optional<uint32_t> vfom_cm);

}

#endif

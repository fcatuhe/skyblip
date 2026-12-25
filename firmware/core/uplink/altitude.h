#ifndef SKYBLIP_CORE_UPLINK_ALTITUDE_H
#define SKYBLIP_CORE_UPLINK_ALTITUDE_H

#include <cstdint>

#include "protocols/common/geometry.h"

namespace skyblip::uplink {

constexpr int32_t metres_of_feet(int32_t feet) {
    return static_cast<int32_t>(wire::divide_rounded<int64_t>(int64_t{feet} * 3048, 10000));
}

constexpr int32_t ellipsoid_altitude_m(int32_t geoid_altitude_ft, int32_t geoid_separation_m) {
    return metres_of_feet(geoid_altitude_ft) + geoid_separation_m;
}

}

#endif

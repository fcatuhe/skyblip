#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SIXPACK_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SIXPACK_H

#include <cstdint>

#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/settings.h"

namespace skyblip::go {

constexpr int kSixPackMarks = 2;

struct SixPackSnapshot {
    bool fix_valid{false};
    go::Units units{go::Units::Nautical};
    int32_t speed_kt{0};
    int32_t altitude_ft{0};
    int32_t climb_fpm{0};
    bool climb_valid{false};
    uint16_t track_deg{0};
    int16_t turn_cdps{0};
    int32_t pressure_altitude_ft{0};
    bool pressure_altitude_valid{false};
    int16_t lateral_mg{0};
    bool inclinometer_fitted{false};
    bool lateral_valid{false};
    CornerPatch marks[kSixPackMarks]{};
};

void draw_sixpack(ui::Canvas& canvas, const SixPackSnapshot& snapshot);

}

#endif

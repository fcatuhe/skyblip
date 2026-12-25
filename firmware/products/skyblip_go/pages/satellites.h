#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SATELLITES_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_SATELLITES_H

#include <cstdint>

#include "core/gnss/acquisition.h"
#include "core/gnss/sky.h"
#include "ports/gnss.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"

namespace skyblip::go {

struct SatellitesSnapshot {
    bool fix_valid{false};
    bool levels_live{false};
    gnss::Stage stage{gnss::Stage::Silent};
    uint32_t stage_s{0};
    uint8_t satellites{0};
    uint16_t hdop_e2{0};
    uint16_t vdop_e2{0};
    uint16_t solution_phase_ms{0};
    bool solution_phase_valid{false};
    ports::GnssHealth health{};
    const gnss::SkyView* sky{nullptr};
    CornerPatch marks[2]{};
};

void draw_satellites(ui::Canvas& canvas, const SatellitesSnapshot& snapshot);

}

#endif

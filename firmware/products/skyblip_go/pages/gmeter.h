#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_GMETER_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_GMETER_H

#include <cstdint>

#include "core/flight/gload.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"

namespace skyblip::go {

struct GMeterSnapshot {
    bool inclinometer_fitted{false};
    bool gload_valid{false};
    flight::GLoad now{};
    flight::GLoad most{};
    flight::GLoad least{};
    CornerPatch marks[2]{};
};

void draw_gmeter(ui::Canvas& canvas, const GMeterSnapshot& snapshot);

}

#endif

#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_RF_CHECK_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_RF_CHECK_H

#include <cstdint>

#include "core/radio/signal_check.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pages/page.h"

namespace skyblip::go {

constexpr int kRfCheckRows = 13;

struct RfCheckSnapshot {
    bool fix_valid{false};
    bool airborne{false};
    int8_t noise_dbm{0};
    radio::SignalSummary summary{};
    int row_count{0};
    const radio::SignalEmitter* rows{nullptr};
    CornerPatch marks[2]{};
};

void draw_rf_check(ui::Canvas& canvas, const RfCheckSnapshot& snapshot);

}

#endif

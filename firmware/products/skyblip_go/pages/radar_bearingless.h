#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_RADAR_BEARINGLESS_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_RADAR_BEARINGLESS_H

#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pages/radar.h"

namespace skyblip::go {

constexpr int kBearinglessGapPx = 7;
constexpr int kBearinglessMarkGapPx = 3;
constexpr int kBearinglessCornerGapPx = 6;

int bearingless_column_x();
void framed_letter(ui::Canvas& canvas, int right, int bottom, const char* letter);
CornerPatch draw_bearingless(ui::Canvas& canvas, const RadarSnapshot& snapshot);

}

#endif

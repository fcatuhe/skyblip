#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_RADAR_TRAFFIC_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_RADAR_TRAFFIC_H

#include <cstdint>

#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pages/radar.h"
#include "ui/widgets/blip.h"

namespace skyblip::go::radar {

struct Bounds {
    int left;
    int top;
    int right;
    int bottom;
};

struct CornerOverlay {
    CornerPatch no_tx{};
    CornerPatch bravo{};
    bool bravo_lost{false};
};

ui::Vertical vertical_of(int32_t up_m, bool up_valid);
void plot_leaders(ui::Canvas& canvas, const RadarSnapshot& snapshot, int16_t track_angle16,
                  const CornerOverlay& corners);
void plot_blips(ui::Canvas& canvas, const RadarSnapshot& snapshot, int16_t track_angle16,
                const CornerOverlay& corners);
void plot_rim(ui::Canvas& canvas, const RadarSnapshot& snapshot, int16_t track_angle16,
              const Bounds* keep_outs, int keep_out_count);
bool traffic_overlaps(const RadarSnapshot& snapshot, int16_t track_angle16,
                      const CornerOverlay& corners, const Bounds* keep_outs, int keep_out_count,
                      const Bounds& box);

}

#endif

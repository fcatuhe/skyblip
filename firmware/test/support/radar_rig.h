#ifndef SKYBLIP_TEST_SUPPORT_RADAR_RIG_H
#define SKYBLIP_TEST_SUPPORT_RADAR_RIG_H

#include <cstdint>

#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/radar.h"
#include "test/support/glass_text.h"

namespace skyblip::go {

inline RadarSnapshot flying(uint16_t track_deg) {
    RadarSnapshot snapshot;
    snapshot.fix_valid = true;
    snapshot.plot = RadarPlot::ToScale;
    snapshot.range_step = kDefaultRangeStep;
    snapshot.track_cdeg = track_deg * 100;
    snapshot.flight_time_valid = true;
    snapshot.flight_running = true;
    snapshot.flight_seconds = 42 * 60;
    snapshot.receiver_listening = true;
    return snapshot;
}

inline Glass radar(const RadarSnapshot& snapshot) {
    Glass canvas;
    draw_radar(canvas, snapshot);
    return canvas;
}

inline bool corner_reads(const ui::Canvas& canvas, const char* text, bool ink = true) {
    return reads_in(canvas, text, 140, 0, kGlassWidth, 34, 1, ink);
}

inline bool marks_bravo_live(const ui::Canvas& canvas) {
    return reads_in(canvas, "B", 180, 158, kGlassWidth, 175);
}

inline bool marks_bravo_low_cell(const ui::Canvas& canvas) {
    return marks_bravo_live(canvas) && canvas.get_pixel(175, 160) && canvas.get_pixel(184, 172) &&
           !canvas.get_pixel(176, 163);
}

}

#endif

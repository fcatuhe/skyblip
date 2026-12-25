#include "products/skyblip_go/pages/radar_bearingless.h"

#include <algorithm>

#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_corner.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/radar_geometry.h"
#include "products/skyblip_go/pages/radar_traffic.h"
#include "ui/widgets/blip.h"

namespace skyblip::go {

using namespace radar;

namespace {
using ui::kCharacterHeight;
using ui::kCharacterWidth;
constexpr int kLetterPad = 3;
constexpr int kLetterWidth = kCharacterWidth + 2 * kLetterPad;
constexpr int kLetterHeight = kCharacterHeight + 2 * kLetterPad;
constexpr int kLetterMinTop = 2;
constexpr int kMoreCeiling = 99;

bool inside_to_scale_ring(int x, int y) {
    const int64_t half_x = 2 * (x - kFar) + 1;
    const int64_t half_y = 2 * (y - kFar) + 1;
    return half_x * half_x + half_y * half_y <=
           4 * static_cast<int64_t>(kToScaleRadius) * kToScaleRadius;
}

void clear(ui::Canvas& canvas, int x, int y, int width, int height, bool spare_ring = false) {
    for (int py = y - kLabelPad; py < y + height + kLabelPad; py++)
        for (int px = x - kLabelPad; px < x + width + kLabelPad; px++)
            if (!spare_ring || !inside_to_scale_ring(px, py)) canvas.set_pixel(px, py, false);
}

ui::Vertical vertical_at(const RadarSnapshot& snapshot, int i) {
    return vertical_of(snapshot.bearingless[i].up_m, true);
}

void more_count(ui::Canvas& canvas, int x, int y, int more, bool to_scale) {
    char text[8];
    int written = format_string(text, "+");
    written += format_unsigned(text + written, static_cast<uint32_t>(std::min(more, kMoreCeiling)));
    text[written] = 0;
    const int width = text_width(text, 1);
    const int left = std::min(x - width / 2, kGlassWidth - 2 - width);
    clear(canvas, left, y, width, kCharacterHeight, to_scale);
    canvas.draw_text(left, y, text, true, 1);
}

}

int bearingless_column_x() { return kGlassWidth - kMargin - ui::blip_beside(ui::Vertical::Above); }

void framed_letter(ui::Canvas& canvas, int right, int bottom, const char* letter) {
    const int x = right - kLetterWidth, y = bottom - kLetterHeight;
    canvas.rectangle(x, y, kLetterWidth, kLetterHeight, true);
    canvas.draw_text(x + kLetterPad, y + kLetterPad, letter, true, 1);
}

CornerPatch draw_bearingless(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    const int count = std::min(snapshot.bearingless_count, kBearinglessShown);
    if (count <= 0 || snapshot.bearingless == nullptr) return {};
    const bool to_scale = snapshot.plot == RadarPlot::ToScale;
    const int x = bearingless_column_x();
    const int half = ui::blip_beside(ui::Vertical::Above);
    const int first_y = kMargin + ui::blip_above(vertical_at(snapshot, 0), ui::Trend::Steady);
    int y = first_y;
    for (int i = 0; i < count; i++) {
        const ui::Vertical vertical = vertical_at(snapshot, i);
        if (i > 0)
            y += ui::blip_below(vertical_at(snapshot, i - 1), ui::Trend::Steady) +
                 kBearinglessGapPx + ui::blip_above(vertical, ui::Trend::Steady);
        const int above = ui::blip_above(vertical, ui::Trend::Steady);
        const int below = ui::blip_below(vertical, ui::Trend::Steady);
        clear(canvas, x - half, y - above, 2 * half, above + below + 1, to_scale);
        ui::draw_blip(canvas, x, y, vertical, ui::Trend::Steady, false);
    }
    int bottom = y + ui::blip_below(vertical_at(snapshot, count - 1), ui::Trend::Steady) + 1;
    int right = x + half + 1;
    if (snapshot.bearingless_more > 0) {
        const int more_y = bottom - 1 + kBearinglessGapPx;
        more_count(canvas, x, more_y, snapshot.bearingless_more, to_scale);
        bottom = more_y + kCharacterHeight;
        right = std::max(right, kGlassWidth - 2);
    }

    const int letter_right = x - half - kBearinglessMarkGapPx;
    const int letter_bottom =
        std::max(first_y + kLetterHeight / 2 + 1, kLetterMinTop + kLetterHeight);
    const int letter_left = letter_right - kLetterWidth;
    const int letter_top = letter_bottom - kLetterHeight;
    clear(canvas, letter_left, letter_top, kLetterWidth, kLetterHeight, to_scale);
    framed_letter(canvas, letter_right, letter_bottom, "S");
    const int top = std::min(kMargin, letter_top);
    bottom = std::max(bottom, letter_bottom);
    return {letter_left, top, right - letter_left, bottom - top};
}

}

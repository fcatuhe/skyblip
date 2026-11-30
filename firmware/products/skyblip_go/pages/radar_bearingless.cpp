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
constexpr int kMoreCeiling = 99;

void clear(ui::Canvas& canvas, int x, int y, int width, int height) {
    canvas.rectangle(x - kLabelPad, y - kLabelPad, width + 2 * kLabelPad, height + 2 * kLabelPad,
                     false, true);
}

ui::Vertical vertical_at(const RadarSnapshot& snapshot, int i) {
    return vertical_of(snapshot.bearingless[i].up_m, true);
}

void more_count(ui::Canvas& canvas, int x, int y, int more) {
    char text[8];
    int written = format_string(text, "+");
    written += format_unsigned(text + written, static_cast<uint32_t>(std::min(more, kMoreCeiling)));
    text[written] = 0;
    const int width = text_width(text, 1);
    clear(canvas, x - width / 2, y, width, kCharacterHeight);
    canvas.draw_text(x - width / 2, y, text, true, 1);
}

}

int bearingless_column_x() { return kGlassWidth - kMargin - ui::blip_beside(ui::Vertical::Above); }

void framed_letter(ui::Canvas& canvas, int right, int bottom, const char* letter) {
    const int x = right - kLetterWidth, y = bottom - kLetterHeight;
    canvas.rectangle(x, y, kLetterWidth, kLetterHeight, true);
    canvas.draw_text(x + kLetterPad, y + kLetterPad, letter, true, 1);
}

int draw_bearingless(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    const int count = std::min(snapshot.bearingless_count, kBearinglessShown);
    if (count <= 0 || snapshot.bearingless == nullptr) return kBravoCornerRight;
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
        clear(canvas, x - half, y - above, 2 * half, above + below + 1);
        ui::draw_blip(canvas, x, y, vertical, ui::Trend::Steady, false);
    }
    if (snapshot.bearingless_more > 0)
        more_count(canvas, x,
                   y + ui::blip_below(vertical_at(snapshot, count - 1), ui::Trend::Steady) +
                       kBearinglessGapPx,
                   snapshot.bearingless_more);

    const int letter_right = x - half - kBearinglessMarkGapPx;
    const int letter_bottom = first_y + kLetterHeight / 2 + 1;
    clear(canvas, letter_right - kLetterWidth, letter_bottom - kLetterHeight, kLetterWidth,
          kLetterHeight);
    framed_letter(canvas, letter_right, letter_bottom, "S");
    return letter_right - kLetterWidth - kBearinglessCornerGapPx;
}

}

#include "products/skyblip_go/pages/no_tx.h"

#include "products/skyblip_go/pages/frame.h"

namespace skyblip::go {

namespace {

constexpr int kRadarTxX = 34;
constexpr int kRadarTextY = 2;

bool in_bottom_right_round(int x, int y, int width, int height, int radius) {
    if (x < 0 || y < 0 || x >= width || y >= height) return false;
    const int half_x = 2 * x + 1;
    const int half_y = 2 * y + 1;
    const int corner_x = half_x > 2 * (width - radius) ? 2 * (width - radius) : half_x;
    const int corner_y = half_y > 2 * (height - radius) ? 2 * (height - radius) : half_y;
    const int dx = half_x - corner_x;
    const int dy = half_y - corner_y;
    return dx * dx + dy * dy <= 4 * radius * radius;
}

}

CornerPatch no_tx_patch(timing::NoTx reason, MarkLines lines) {
    if (reason == timing::NoTx::None) return {};
    const int width = text_width(kNoTxWord, 1);
    const int top = lines == MarkLines::TightOneLine ? kTightMarkTop : kNoTxMargin - kNoTxPad;
    return {kNoTxMargin - kNoTxPad, top, width + 2 * kNoTxPad, ui::kCharacterHeight + 2 * kNoTxPad};
}

void draw_no_tx(ui::Canvas& canvas, timing::NoTx reason, MarkLines lines) {
    if (reason == timing::NoTx::None) return;
    const CornerPatch patch = no_tx_patch(reason, lines);
    canvas.rectangle(patch.x, patch.y, patch.width, patch.height, true, true);
    canvas.draw_text(kNoTxMargin, patch.y + kNoTxPad, kNoTxWord, false, 1);
}

void draw_no_tx_pill(ui::Canvas& canvas, timing::NoTx reason, int right, int top) {
    if (reason == timing::NoTx::None) return;
    const int width = text_width(kNoTxWord, 1) + 2 * kNoTxPad + 2;
    const int height = ui::kCharacterHeight + 2 * kNoTxPad;
    const int x = right - width;
    canvas.rectangle(x, top, width, height, true, true);
    canvas.draw_text(x + kNoTxPad + 1, top + kNoTxPad, kNoTxWord, false, 1);
}

CornerPatch radar_no_tx_patch(timing::NoTx reason) {
    if (reason == timing::NoTx::None) return {};
    return {0, 0, kRadarNoTxWidth, kRadarNoTxHeight};
}

CornerPatch draw_radar_no_tx(ui::Canvas& canvas, timing::NoTx reason) {
    if (reason == timing::NoTx::None) return {};
    for (int y = 0; y < kRadarNoTxHeight; y++)
        for (int x = 0; x < kRadarNoTxWidth; x++)
            if (in_bottom_right_round(x, y, kRadarNoTxWidth, kRadarNoTxHeight, kRadarNoTxRadius))
                canvas.set_pixel(x, y, true);
    canvas.draw_text(kNoTxPad, kRadarTextY, "NO", false, 2);
    canvas.draw_text(kRadarTxX, kRadarTextY, "TX", false, 2);
    return radar_no_tx_patch(reason);
}

}

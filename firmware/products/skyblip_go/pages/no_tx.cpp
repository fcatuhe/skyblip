#include "products/skyblip_go/pages/no_tx.h"

#include <algorithm>

#include "core/util/format.h"
#include "products/skyblip_go/pages/frame.h"

namespace skyblip::go {

namespace {

constexpr int kTightSpaceWidth = 4;
constexpr int kRadarTxX = 34;
constexpr int kRadarTextY = 2;

int measure_tight(const char* text) {
    int width = 0;
    for (int i = 0; text[i] != 0; i++) {
        if (text[i] == ' ')
            width += kTightSpaceWidth;
        else
            width += text[i + 1] == 0 ? ui::kCharacterWidth : ui::kCellWidth;
    }
    return width;
}

void draw_tight(ui::Canvas& canvas, int x, int y, const char* text, bool black) {
    int at = x;
    for (int i = 0; text[i] != 0; i++) {
        if (text[i] == ' ')
            at += kTightSpaceWidth;
        else
            at = canvas.draw_character(at, y, text[i], black, 1);
    }
}

int format_one_line(char* out, const char* word) {
    int written = format_string(out, kNoTxWord);
    written += format_string(out + written, " ");
    written += format_string(out + written, word);
    out[written] = 0;
    return written;
}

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

int radar_tier_width(const char* word) { return text_width(word, 1) + 2 * kNoTxPad; }

}

const char* no_tx_word(timing::NoTx reason, gnss::Stage stage) {
    if (reason == timing::NoTx::Gnss && stage == gnss::Stage::Silent)
        return gnss::stage_name(gnss::Stage::Silent);
    if (reason == timing::NoTx::Fix && stage == gnss::Stage::Blind) return "SIGNAL";
    return timing::to_string(reason);
}

CornerPatch no_tx_patch(timing::NoTx reason, MarkLines lines, gnss::Stage stage) {
    if (reason == timing::NoTx::None) return {};
    const char* word = no_tx_word(reason, stage);
    if (lines == MarkLines::WordAndReason) {
        const int width = std::max(text_width(kNoTxWord, 1), text_width(word, 1));
        const int height = 2 * ui::kCharacterHeight + kNoTxTallStackGap + 2 * kNoTxPad;
        return {kNoTxMargin - kNoTxPad, kNoTxTallTop, width + 2 * kNoTxPad, height};
    }
    char one_line[kMarkLineBytes];
    format_one_line(one_line, word);
    const bool tight = lines == MarkLines::TightOneLine && text_cells(word) >= 7;
    const int width = tight ? measure_tight(one_line) : text_width(one_line, 1);
    const int top = lines == MarkLines::TightOneLine ? kTightMarkTop : kNoTxMargin - kNoTxPad;
    return {kNoTxMargin - kNoTxPad, top, width + 2 * kNoTxPad, ui::kCharacterHeight + 2 * kNoTxPad};
}

void draw_no_tx(ui::Canvas& canvas, timing::NoTx reason, MarkLines lines, gnss::Stage stage) {
    if (reason == timing::NoTx::None) return;
    const char* word = no_tx_word(reason, stage);
    const CornerPatch patch = no_tx_patch(reason, lines, stage);
    canvas.rectangle(patch.x, patch.y, patch.width, patch.height, true, true);
    if (lines == MarkLines::WordAndReason) {
        canvas.draw_text(kNoTxMargin, kNoTxTallTextY, kNoTxWord, false, 1);
        canvas.draw_text(kNoTxMargin, kNoTxReasonY, word, false, 1);
        return;
    }
    char one_line[kMarkLineBytes];
    format_one_line(one_line, word);
    const int text_y = patch.y + kNoTxPad;
    if (lines == MarkLines::TightOneLine && text_cells(word) >= 7)
        draw_tight(canvas, kNoTxMargin, text_y, one_line, false);
    else
        canvas.draw_text(kNoTxMargin, text_y, one_line, false, 1);
}

void draw_no_tx_pill(ui::Canvas& canvas, timing::NoTx reason, int right, int top,
                     gnss::Stage stage) {
    if (reason == timing::NoTx::None) return;
    char one_line[kMarkLineBytes];
    format_one_line(one_line, no_tx_word(reason, stage));
    const int width = text_width(one_line, 1) + 2 * kNoTxPad + 2;
    const int height = ui::kCharacterHeight + 2 * kNoTxPad;
    const int x = right - width;
    canvas.rectangle(x, top, width, height, true, true);
    canvas.draw_text(x + kNoTxPad + 1, top + kNoTxPad, one_line, false, 1);
}

CornerPatch radar_no_tx_patch(timing::NoTx reason) {
    if (reason == timing::NoTx::None) return {};
    return {0, 0, kRadarNoTxWidth, kRadarNoTxHeight + kRadarNoTxTierHeight};
}

bool in_radar_no_tx(timing::NoTx reason, int x, int y, gnss::Stage stage) {
    if (reason == timing::NoTx::None) return false;
    if (y < kRadarNoTxHeight)
        return in_bottom_right_round(x, y, kRadarNoTxWidth, kRadarNoTxHeight, kRadarNoTxRadius);
    return in_bottom_right_round(x, y - kRadarNoTxHeight,
                                 radar_tier_width(no_tx_word(reason, stage)), kRadarNoTxTierHeight,
                                 kRadarNoTxTierRadius);
}

CornerPatch draw_radar_no_tx(ui::Canvas& canvas, timing::NoTx reason, gnss::Stage stage) {
    if (reason == timing::NoTx::None) return {};
    for (int y = 0; y < kRadarNoTxHeight; y++)
        for (int x = 0; x < kRadarNoTxWidth; x++)
            if (in_bottom_right_round(x, y, kRadarNoTxWidth, kRadarNoTxHeight, kRadarNoTxRadius))
                canvas.set_pixel(x, y, true);
    canvas.draw_text(kNoTxPad, kRadarTextY, "NO", false, 2);
    canvas.draw_text(kRadarTxX, kRadarTextY, "TX", false, 2);

    const char* word = no_tx_word(reason, stage);
    const int tier_width = radar_tier_width(word);
    for (int dy = 0; dy < kRadarNoTxTierHeight; dy++)
        for (int dx = 0; dx < tier_width; dx++)
            if (in_bottom_right_round(dx, dy, tier_width, kRadarNoTxTierHeight,
                                      kRadarNoTxTierRadius))
                canvas.set_pixel(dx, kRadarNoTxHeight + dy, true);
    canvas.draw_text(kNoTxPad, kRadarNoTxHeight + 1, word, false, 1);
    return radar_no_tx_patch(reason);
}

}

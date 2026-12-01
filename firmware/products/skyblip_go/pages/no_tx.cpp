#include "products/skyblip_go/pages/no_tx.h"

#include <algorithm>

#include "core/util/format.h"
#include "products/skyblip_go/pages/frame.h"

namespace skyblip::go {

namespace {

struct NoTxText {
    char one_line[kMarkLineBytes]{};
    const char* rows[2]{};
    int count{0};
};

void fill(NoTxText& text, timing::NoTx reason, MarkLines lines) {
    if (lines == MarkLines::OneLine) {
        int written = format_string(text.one_line, kNoTxWord);
        written += format_string(text.one_line + written, " ");
        written += format_string(text.one_line + written, timing::to_string(reason));
        text.one_line[written] = 0;
        text.rows[text.count++] = text.one_line;
    } else {
        text.rows[text.count++] = kNoTxWord;
        text.rows[text.count++] = timing::to_string(reason);
    }
}

CornerPatch patch_of(const NoTxText& text) {
    int width = 0;
    for (int i = 0; i < text.count; i++) width = std::max(width, text_width(text.rows[i], 1));
    const int height = (text.count - 1) * (kNoTxReasonY - kNoTxMargin) + ui::kCharacterHeight;
    return {kNoTxMargin - kNoTxPad, kNoTxMargin - kNoTxPad, width + 2 * kNoTxPad,
            height + 2 * kNoTxPad};
}

}

CornerPatch no_tx_patch(timing::NoTx reason, MarkLines lines) {
    if (reason == timing::NoTx::None) return {};
    NoTxText text;
    fill(text, reason, lines);
    return patch_of(text);
}

void draw_no_tx(ui::Canvas& canvas, timing::NoTx reason, MarkLines lines) {
    if (reason == timing::NoTx::None) return;
    NoTxText text;
    fill(text, reason, lines);
    const CornerPatch patch = patch_of(text);
    canvas.rectangle(patch.x, patch.y, patch.width, patch.height, true, true);
    canvas.draw_text(kNoTxMargin, kNoTxMargin, text.rows[0], false, 1);
    if (text.count > 1) canvas.draw_text(kNoTxMargin, kNoTxReasonY, text.rows[1], false, 1);
}

}

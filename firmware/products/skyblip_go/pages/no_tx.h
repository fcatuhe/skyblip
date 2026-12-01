#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_NO_TX_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_NO_TX_H

#include "core/timing/transmit_gate.h"
#include "products/skyblip_go/glass.h"

namespace skyblip::go {

constexpr const char* kNoTxWord = "NO TX";
constexpr int kNoTxMargin = 4;
constexpr int kNoTxPad = 2;
constexpr int kNoTxStackGap = 2;
constexpr int kNoTxReasonY = kNoTxMargin + ui::kCharacterHeight + kNoTxStackGap;
constexpr int kOneLineMarkEndY = kNoTxMargin + ui::kCharacterHeight + kNoTxPad;
constexpr int kMarkLineBytes = 24;

enum class MarkLines : uint8_t { WordAndReason, OneLine };

struct CornerPatch {
    int x{0};
    int y{0};
    int width{0};
    int height{0};
};

constexpr bool overlaps(const CornerPatch& patch, int x, int y, int width, int height) {
    return patch.width > 0 && x < patch.x + patch.width && patch.x < x + width &&
           y < patch.y + patch.height && patch.y < y + height;
}

CornerPatch no_tx_patch(timing::NoTx reason, MarkLines lines = MarkLines::WordAndReason);
void draw_no_tx(ui::Canvas& canvas, timing::NoTx reason,
                MarkLines lines = MarkLines::WordAndReason);

}

#endif

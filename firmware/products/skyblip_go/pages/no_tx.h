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

enum class MarkLines : uint8_t { WordAndReason, WordOnly };

void draw_no_tx(ui::Canvas& canvas, timing::NoTx reason,
                MarkLines lines = MarkLines::WordAndReason);

}

#endif

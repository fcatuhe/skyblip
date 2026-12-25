#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_NO_TX_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_NO_TX_H

#include <cstdint>

#include "core/gnss/acquisition.h"
#include "core/timing/transmit_gate.h"
#include "products/skyblip_go/glass.h"

namespace skyblip::go {

constexpr const char* kNoTxWord = "NO TX";
constexpr int kNoTxMargin = 4;
constexpr int kNoTxPad = 2;
constexpr int kNoTxTallTop = 1;
constexpr int kNoTxTallStackGap = 1;
constexpr int kNoTxTallTextY = kNoTxTallTop + kNoTxPad;
constexpr int kNoTxReasonY = kNoTxTallTextY + ui::kCharacterHeight + kNoTxTallStackGap;
constexpr int kOneLineMarkEndY = kNoTxMargin + ui::kCharacterHeight + kNoTxPad;
constexpr int kTightMarkTop = 1;
constexpr int kTightMarkEndY = kTightMarkTop + ui::kCharacterHeight + 2 * kNoTxPad;
constexpr int kMarkLineBytes = 24;

constexpr int kRadarNoTxWidth = 58;
constexpr int kRadarNoTxHeight = 18;
constexpr int kRadarNoTxRadius = 4;
constexpr int kRadarNoTxTierHeight = 9;
constexpr int kRadarNoTxTierRadius = 2;

enum class MarkLines : uint8_t { WordAndReason, OneLine, TightOneLine };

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

const char* no_tx_word(timing::NoTx reason, gnss::Stage stage = gnss::Stage::Fixed);
CornerPatch no_tx_patch(timing::NoTx reason, MarkLines lines = MarkLines::WordAndReason,
                        gnss::Stage stage = gnss::Stage::Fixed);
void draw_no_tx(ui::Canvas& canvas, timing::NoTx reason, MarkLines lines = MarkLines::WordAndReason,
                gnss::Stage stage = gnss::Stage::Fixed);
void draw_no_tx_pill(ui::Canvas& canvas, timing::NoTx reason, int right, int top,
                     gnss::Stage stage = gnss::Stage::Fixed);

CornerPatch radar_no_tx_patch(timing::NoTx reason);
bool in_radar_no_tx(timing::NoTx reason, int x, int y, gnss::Stage stage = gnss::Stage::Fixed);
CornerPatch draw_radar_no_tx(ui::Canvas& canvas, timing::NoTx reason,
                             gnss::Stage stage = gnss::Stage::Fixed);

}

#endif

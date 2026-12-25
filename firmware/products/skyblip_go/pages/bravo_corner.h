#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_BRAVO_CORNER_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_BRAVO_CORNER_H

#include <cstdint>
#include <optional>

#include "core/comms/peer.h"
#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pairing.h"

namespace skyblip::go {

struct BravoCorner {
    comms::BravoState state{comms::BravoState::Unpaired};
    bool cell_low{false};
    std::optional<uint8_t> cell_percent{};
    BravoLink link{BravoLink::Down};
};

constexpr int kBravoBadgeHeight = 11;
constexpr int kBravoBadgeTop = kNoTxMargin - kNoTxPad;
constexpr int kBravoBadgeTightTop = kTightMarkTop;
constexpr int kBravoBadgeRight = kGlassWidth - kNoTxPad;
constexpr int kBravoBadgeTabWidth = 7;
constexpr int kBravoBadgeTabHeight = 9;
constexpr int kBravoBadgeDividerOffset = 8;
constexpr int kBravoBadgeReasonOffset = 12;
constexpr int kBravoBadgeChrome = 16;

int format_cell(char* out, std::optional<uint8_t> percent);
const char* bravo_reason(const BravoCorner& corner, char* cell);

CornerPatch bravo_corner_patch(const BravoCorner& corner,
                               MarkLines marks = MarkLines::WordAndReason,
                               int right = kBravoBadgeRight);
CornerPatch draw_bravo_corner(ui::Canvas& canvas, const BravoCorner& corner,
                              MarkLines marks = MarkLines::WordAndReason,
                              int right = kBravoBadgeRight);

}

#endif

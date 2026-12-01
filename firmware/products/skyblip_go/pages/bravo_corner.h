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

constexpr int kBravoCornerMargin = kNoTxMargin;
constexpr int kBravoCornerPad = kNoTxPad;
constexpr int kBravoCornerStackGap = kNoTxStackGap;
constexpr int kBravoCornerLines = 3;

int format_cell(char* out, std::optional<uint8_t> percent);
const char* bravo_reason(const BravoCorner& corner, char* cell);
constexpr int kBravoCornerRight = kGlassWidth - kBravoCornerMargin;

CornerPatch bravo_corner_patch(const BravoCorner& corner,
                               MarkLines marks = MarkLines::WordAndReason,
                               int right = kBravoCornerRight);
CornerPatch draw_bravo_corner(ui::Canvas& canvas, const BravoCorner& corner,
                              MarkLines marks = MarkLines::WordAndReason,
                              int right = kBravoCornerRight);
void reverse_bravo_corner(ui::Canvas& canvas, const CornerPatch& patch);
void draw_bravo_corner_over(ui::Canvas& canvas, const BravoCorner& corner,
                            MarkLines marks = MarkLines::WordAndReason);

}

#endif

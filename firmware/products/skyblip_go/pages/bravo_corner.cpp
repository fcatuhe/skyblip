#include "products/skyblip_go/pages/bravo_corner.h"

#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_word.h"
#include "products/skyblip_go/pages/frame.h"

namespace skyblip::go {

namespace {

int badge_top(MarkLines marks) {
    return marks == MarkLines::TightOneLine ? kBravoBadgeTightTop : kBravoBadgeTop;
}

}

int format_cell(char* out, std::optional<uint8_t> percent) {
    int written = format_string(out, "BAT ");
    if (percent && *percent < 100) {
        written += format_unsigned(out + written, *percent);
        written += format_string(out + written, "%");
    } else {
        written += format_string(out + written, "LOW");
    }
    out[written] = 0;
    return written;
}

const char* bravo_reason(const BravoCorner& corner, char* cell) {
    if (corner.state == comms::BravoState::Unpaired) return nullptr;
    if (const char* word = bravo_word(corner.state, corner.link)) return word;
    if (!corner.cell_low) return nullptr;
    format_cell(cell, corner.cell_percent);
    return cell;
}

CornerPatch bravo_corner_patch(const BravoCorner& corner, MarkLines marks, int right) {
    char cell[kMarkLineBytes];
    const char* reason = bravo_reason(corner, cell);
    if (reason == nullptr) return {};
    const int width = kBravoBadgeChrome + text_width(reason, 1);
    return {right - width, badge_top(marks), width, kBravoBadgeHeight};
}

CornerPatch draw_bravo_corner(ui::Canvas& canvas, const BravoCorner& corner, MarkLines marks,
                              int right) {
    char cell[kMarkLineBytes];
    const char* reason = bravo_reason(corner, cell);
    if (reason == nullptr) return {};
    const int width = kBravoBadgeChrome + text_width(reason, 1);
    const int x = right - width;
    const int y = badge_top(marks);
    const bool lost = bravo_badge_lost(corner.state, corner.link);
    if (lost) {
        canvas.rectangle(x, y, width, kBravoBadgeHeight, true, true);
        canvas.rectangle(x + 1, y + 1, kBravoBadgeTabWidth, kBravoBadgeTabHeight, false, true);
        canvas.draw_text(x + 2, y + 2, "B", true, 1);
        canvas.draw_text(x + kBravoBadgeReasonOffset, y + 2, reason, false, 1);
    } else {
        canvas.rectangle(x, y, width, kBravoBadgeHeight, false, true);
        canvas.rectangle(x, y, width, kBravoBadgeHeight, true);
        canvas.vertical_line(x + kBravoBadgeDividerOffset, y, kBravoBadgeHeight, true);
        canvas.draw_text(x + 2, y + 2, "B", true, 1);
        canvas.draw_text(x + kBravoBadgeReasonOffset, y + 2, reason, true, 1);
    }
    return {x, y, width, kBravoBadgeHeight};
}

}

#include "products/skyblip_go/pages/bravo_corner.h"

#include <algorithm>

#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_word.h"
#include "products/skyblip_go/pages/frame.h"

namespace skyblip::go {

namespace {

constexpr const char* kBravoWord = "BRAVO";

struct CornerText {
    char cell[kMarkLineBytes]{};
    char one_line[kMarkLineBytes]{};
    const char* rows[kBravoCornerLines]{};
    int count{0};
};

void fill(CornerText& text, const BravoCorner& corner, MarkLines marks) {
    if (corner.state == comms::BravoState::Unpaired) return;
    const char* word = bravo_word(corner.state, corner.link);
    if (marks == MarkLines::OneLine) {
        const char* reason = bravo_reason(corner, text.cell);
        if (reason == nullptr) return;
        int written = format_string(text.one_line, kBravoWord);
        written += format_string(text.one_line + written, " ");
        written += format_string(text.one_line + written, reason);
        text.one_line[written] = 0;
        text.rows[text.count++] = text.one_line;
        return;
    }
    if (!corner.cell_low && word == nullptr) return;
    text.rows[text.count++] = kBravoWord;
    if (corner.cell_low) {
        format_cell(text.cell, corner.cell_percent);
        text.rows[text.count++] = text.cell;
    }
    if (word != nullptr) text.rows[text.count++] = word;
}

CornerPatch patch_of(const CornerText& text, int right) {
    if (text.count == 0) return {};
    int width = 0;
    for (int i = 0; i < text.count; i++) width = std::max(width, text_width(text.rows[i], 1));
    const int pitch = ui::kCharacterHeight + kBravoCornerStackGap;
    return {right - width - kBravoCornerPad, kBravoCornerMargin - kBravoCornerPad,
            width + 2 * kBravoCornerPad,
            text.count * pitch - kBravoCornerStackGap + 2 * kBravoCornerPad};
}

}

int format_cell(char* out, std::optional<uint8_t> percent) {
    int written = format_string(out, "BAT ");
    if (percent) {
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
    CornerText text;
    fill(text, corner, marks);
    return patch_of(text, right);
}

CornerPatch draw_bravo_corner(ui::Canvas& canvas, const BravoCorner& corner, MarkLines marks,
                              int right) {
    CornerText text;
    fill(text, corner, marks);
    const CornerPatch patch = patch_of(text, right);
    if (text.count == 0) return patch;
    canvas.rectangle(patch.x, patch.y, patch.width, patch.height, false, true);
    if (!comms::lost(corner.state))
        canvas.rectangle(patch.x, patch.y, patch.width, patch.height, true);
    const int pitch = ui::kCharacterHeight + kBravoCornerStackGap;
    for (int i = 0; i < text.count; i++)
        canvas.draw_text(right - text_width(text.rows[i], 1), kBravoCornerMargin + i * pitch,
                         text.rows[i], true, 1);
    return patch;
}

void reverse_bravo_corner(ui::Canvas& canvas, const CornerPatch& patch) {
    for (int y = patch.y; y < patch.y + patch.height; y++)
        for (int x = patch.x; x < patch.x + patch.width; x++)
            canvas.set_pixel(x, y, !canvas.get_pixel(x, y));
}

void draw_bravo_corner_over(ui::Canvas& canvas, const BravoCorner& corner, MarkLines marks) {
    const CornerPatch patch = draw_bravo_corner(canvas, corner, marks);
    if (comms::lost(corner.state)) reverse_bravo_corner(canvas, patch);
}

}

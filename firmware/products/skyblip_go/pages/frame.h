#ifndef SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_FRAME_H
#define SKYBLIP_PRODUCTS_SKYBLIP_GO_PAGES_FRAME_H

#include <cstdint>

#include "products/skyblip_go/glass.h"
#include "products/skyblip_go/pages/no_tx.h"

namespace skyblip::go {

enum class Heading : uint8_t { Opened, Interrupt };
struct Keys {
    const char* button{""};
    const char* pad{""};
};

constexpr int kFrameScale = 2;
constexpr int kFrameCellWidth = ui::kCellWidth * kFrameScale;
constexpr int kFrameColumns = kGlassWidth / kFrameCellWidth;
constexpr int kFrameLeftX = 6;
constexpr int kParagraphGap = 10;

constexpr int kOpenedTitleY = 4;
constexpr int kOpenedRuleY = 22;
constexpr int kInterruptTitleY = 14;
constexpr int kInterruptRuleY = 38;
constexpr int kBodyBelowRule = 6;

constexpr int kKeyTop = 174;
constexpr int kKeyHeight = 24;
constexpr int kKeyWidth = 97;
constexpr int kButtonKeyX = 1;
constexpr int kPadKeyX = kGlassWidth - kButtonKeyX - kKeyWidth;
constexpr int kBodyBottom = kKeyTop - 4;
constexpr int kFootLineGap = 6;
constexpr int kFootLineY = kKeyTop - kFootLineGap - ui::kCharacterHeight * kFrameScale;

constexpr int text_cells(const char* text) {
    int count = 0;
    while (text[count]) count++;
    return count;
}

constexpr int text_width(const char* text, int scale) {
    return text_cells(text) * ui::kCellWidth * scale - scale;
}

inline void right_aligned(ui::Canvas& canvas, int x_end, int y, const char* text, int scale = 1) {
    canvas.draw_text(x_end - text_cells(text) * ui::kCellWidth * scale, y, text, true, scale);
}

constexpr int centred_x(const char* text, int scale) {
    return (kGlassWidth - text_cells(text) * ui::kCellWidth * scale) / 2;
}

constexpr int line_pitch(int scale) { return ui::kCharacterHeight * scale + 2 * scale; }

int heading_title_x(const char* title, Heading heading);
constexpr int heading_title_y(Heading heading) {
    return heading == Heading::Interrupt ? kInterruptTitleY : kOpenedTitleY;
}
int draw_heading(ui::Canvas& canvas, const char* title, Heading heading);
void draw_keys(ui::Canvas& canvas, const Keys& keys);

int take_line(const char* text, int from, char* out, int columns);

struct BodyLine {
    const char* text{""};
    int scale{kFrameScale};
};

int body_height(const BodyLine* lines, int count);
int body_top_above(Heading heading, int bottom, const BodyLine* lines, int count);
void draw_body(ui::Canvas& canvas, Heading heading, bool keys, const BodyLine* lines, int count);
void draw_body_above(ui::Canvas& canvas, Heading heading, int bottom, const BodyLine* lines,
                     int count);
void draw_foot_line(ui::Canvas& canvas, const char* text);
void draw_tight_title(ui::Canvas& canvas, const CornerPatch marks[2], int left_x, int right_end,
                      int title_y, const char* title, const char* short_title, const char* readout);

}

#endif

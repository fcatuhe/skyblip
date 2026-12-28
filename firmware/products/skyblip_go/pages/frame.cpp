#include "products/skyblip_go/pages/frame.h"

#include <cstring>

#include "ui/widgets/mark.h"

namespace skyblip::go {

namespace {

constexpr int kOpenedMarkGap = 6;
constexpr int kInterruptMarkGap = 8;
constexpr int kShortestRule = 140;
constexpr int kRuleOverhang = 8;
constexpr int kKeyRadius = 6;
constexpr int kKeyStroke = 2;
constexpr int kIconGap = 3;
constexpr int kPadIconWidth = 15;
constexpr int kPadIconHeight = 9;
constexpr int kPadIconRadius = 3;
constexpr int kButtonIconRadius = 4;
constexpr int kButtonIconWidth = 2 * kButtonIconRadius + 1;

enum class Icon : uint8_t { Pad, Button };

int icon_width(Icon icon) { return icon == Icon::Pad ? kPadIconWidth : kButtonIconWidth; }

void draw_icon(ui::Canvas& canvas, Icon icon, int x, int centre_y, bool ink) {
    if (icon == Icon::Pad) {
        canvas.rounded_rectangle(x, centre_y - kPadIconHeight / 2, kPadIconWidth, kPadIconHeight,
                                 kPadIconRadius, ink, false, kKeyStroke);
        return;
    }
    canvas.circle(x + kButtonIconRadius, centre_y, kButtonIconRadius, ink, true);
}

void draw_key(ui::Canvas& canvas, int x, Icon icon, const char* verb) {
    const bool button = icon != Icon::Pad;
    canvas.rounded_rectangle(x, kKeyTop, kKeyWidth, kKeyHeight, kKeyRadius, true, button,
                             kKeyStroke);
    const int width = icon_width(icon) + kIconGap + text_width(verb, kFrameScale);
    const int left = x + (kKeyWidth - width) / 2;
    const int centre_y = kKeyTop + kKeyHeight / 2;
    draw_icon(canvas, icon, left, centre_y, !button);
    canvas.draw_text(left + icon_width(icon) + kIconGap,
                     centre_y - ui::kCharacterHeight * kFrameScale / 2, verb, !button, kFrameScale);
}

int break_within(const char* text, int from, int to) {
    for (int i = from; i < to; i++)
        if (text[i] == '\n') return i;
    return -1;
}

ui::MarkSize mark_size(Heading heading) {
    return heading == Heading::Interrupt ? ui::MarkSize::Large : ui::MarkSize::Small;
}

int mark_gap(Heading heading) {
    return heading == Heading::Interrupt ? kInterruptMarkGap : kOpenedMarkGap;
}

int heading_group(const char* title, Heading heading) {
    return ui::mark_extent(mark_size(heading)).width + mark_gap(heading) +
           text_width(title, kFrameScale);
}

}

int heading_title_x(const char* title, Heading heading) {
    return (kGlassWidth - heading_group(title, heading)) / 2 +
           ui::mark_extent(mark_size(heading)).width + mark_gap(heading);
}

int draw_heading(ui::Canvas& canvas, const char* title, Heading heading) {
    const ui::MarkExtent mark = ui::mark_extent(mark_size(heading));
    const int group = heading_group(title, heading);
    const int title_y = heading_title_y(heading);
    const int rule_y = heading == Heading::Interrupt ? kInterruptRuleY : kOpenedRuleY;
    const int cap_height = ui::kCharacterHeight * kFrameScale;

    canvas.clear(true);
    ui::draw_mark(canvas, (kGlassWidth - group) / 2, title_y + (cap_height - mark.height) / 2,
                  mark_size(heading), true);
    canvas.draw_text(heading_title_x(title, heading), title_y, title, true, kFrameScale);
    const int rule =
        group + 2 * kRuleOverhang > kShortestRule ? group + 2 * kRuleOverhang : kShortestRule;
    canvas.horizontal_line((kGlassWidth - rule) / 2, rule_y, rule, true);
    return rule_y + kBodyBelowRule;
}

void draw_keys(ui::Canvas& canvas, const Keys& keys) {
    if (keys.button[0] != 0) draw_key(canvas, kButtonKeyX, Icon::Button, keys.button);
    if (keys.pad[0] != 0) draw_key(canvas, kPadKeyX, Icon::Pad, keys.pad);
}

int body_height(const BodyLine* lines, int count) {
    int height = 0;
    int trailing = 0;
    for (int i = 0; i < count; i++) {
        if (lines[i].text[0] == 0) {
            if (height > 0) trailing += kParagraphGap;
            continue;
        }
        height += trailing + (height > 0 ? 2 * lines[i].scale : 0);
        trailing = 0;
        height += ui::kCharacterHeight * lines[i].scale;
    }
    return height;
}

int body_top_above(Heading heading, int bottom, const BodyLine* lines, int count) {
    const int rule_y = heading == Heading::Interrupt ? kInterruptRuleY : kOpenedRuleY;
    const int top = rule_y + 1;
    return top + (bottom - top - body_height(lines, count)) / 2;
}

void draw_body(ui::Canvas& canvas, Heading heading, bool keys, const BodyLine* lines, int count) {
    draw_body_above(canvas, heading, keys ? kKeyTop : kGlassHeight, lines, count);
}

void draw_body_above(ui::Canvas& canvas, Heading heading, int bottom, const BodyLine* lines,
                     int count) {
    int y = body_top_above(heading, bottom, lines, count);
    bool started = false;
    for (int i = 0; i < count; i++) {
        if (lines[i].text[0] == 0) {
            if (started) y += kParagraphGap;
            continue;
        }
        if (started) y += 2 * lines[i].scale;
        canvas.draw_text(centred_x(lines[i].text, lines[i].scale), y, lines[i].text, true,
                         lines[i].scale);
        y += ui::kCharacterHeight * lines[i].scale;
        started = true;
    }
}

void draw_foot_line(ui::Canvas& canvas, const char* text) {
    canvas.draw_text(centred_x(text, kFrameScale), kFootLineY, text, true, kFrameScale);
}

void draw_tight_title(ui::Canvas& canvas, const CornerPatch marks[2], int left_x, int right_end,
                      int title_y, const char* title, const char* short_title,
                      const char* readout) {
    const int readout_x = right_end - text_cells(readout) * ui::kCellWidth;
    if (marks[0].width == 0 && marks[1].width == 0) {
        if (readout_x >= left_x + text_width(title, 1) + 4)
            canvas.draw_text(left_x, title_y, title, true, 1);
        right_aligned(canvas, right_end, title_y, readout);
        return;
    }

    const int y = kTightMarkTop + kNoTxPad;
    const int left = marks[0].width > 0 ? marks[0].x + marks[0].width + 2 : left_x;
    const int right = marks[1].width > 0 ? marks[1].x - 2 : right_end;
    if (marks[1].width == 0 && readout_x >= left + 2) {
        right_aligned(canvas, right_end, y, readout);
        if (left + text_width(title, 1) + 4 <= readout_x) canvas.draw_text(left, y, title, true, 1);
        return;
    }
    const int avail = right - left;
    const char* shown = text_width(title, 1) <= avail ? title : short_title;
    if (text_width(shown, 1) <= avail)
        canvas.draw_text(left + (avail - text_width(shown, 1)) / 2, y, shown, true, 1);
}

int take_line(const char* text, int from, char* out, int columns) {
    const int length = static_cast<int>(std::strlen(text));
    if (from >= length) {
        out[0] = 0;
        return from;
    }
    int end = from + columns;
    const int newline = break_within(text, from, end < length ? end + 1 : length);
    if (newline >= 0) {
        end = newline;
    } else if (end >= length) {
        end = length;
    } else {
        int space = end;
        while (space > from && text[space] != ' ') space--;
        if (space > from) end = space;
    }
    int written = 0;
    for (int i = from; i < end; i++) out[written++] = text[i];
    out[written] = 0;
    return text[end] == ' ' || text[end] == '\n' ? end + 1 : end;
}

}

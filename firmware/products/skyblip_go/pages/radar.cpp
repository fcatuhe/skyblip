#include "products/skyblip_go/pages/radar.h"

#include <cstring>

#include "core/units/units.h"
#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_corner.h"
#include "products/skyblip_go/pages/bravo_word.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pages/radar_bearingless.h"
#include "products/skyblip_go/pages/radar_geometry.h"
#include "products/skyblip_go/pages/radar_traffic.h"
#include "protocols/common/geometry.h"
#include "ui/widgets/skyship.h"

namespace skyblip::go {

using namespace radar;

namespace {
constexpr int kCentreX = kFar;
constexpr int kSecondsScale = 1;
constexpr int kSecondsGap = 2;
constexpr int kRangeScale = 2;
constexpr int kTrafficScale = 3;
constexpr int kRangePad = 4;
constexpr int kReadingCorner = 3;
constexpr int kFooterY = kFooterBottom - kCharacterHeight;
constexpr int kUnitGap = 3;
constexpr int kWedgeInnerRadius = 15;
constexpr int64_t kTangentScale = 10000;
constexpr int64_t kWedgeEdgeTangentE4 = 10000;
constexpr int kFormationHalfSide = 13;
constexpr int kFormationCorner = 4;
constexpr int kFormationInset = 3;
using ui::kCharacterWidth;
constexpr int kBannerScale = 2;
constexpr int kOwnshipTail = kNear - ui::kSkyshipRowsToNose + ui::kSkyshipRows;
constexpr int kNoteScale = 1;
constexpr int kNoteGap = 5;
constexpr int kNoteBelowBanner = kCharacterHeight * kBannerScale + kLabelPad + kNoteGap;
constexpr int kRingWordsHeight = kNoteBelowBanner + kCharacterHeight * kNoteScale;

struct Layout {
    int outer_radius;
    int range_y;
    int banner_y;
    int note_y;
};

constexpr Layout layout_with(int outer_radius, int range_y, int banner_y) {
    return {outer_radius, range_y, banner_y, banner_y + kNoteBelowBanner};
}

constexpr Layout kRangeOnTheRing =
    layout_with(kToScaleRadius, kFooterBottom - kCharacterHeight * kRangeScale,
                (kOwnshipTail + kFooterTop - kRingWordsHeight) / 2);
constexpr int kRangeOnRimY =
    kFar + kAllRadius - kRingWidth / 2 - kCharacterHeight * kRangeScale / 2;
constexpr Layout kRangeOnTheRim = layout_with(
    kAllRadius, kRangeOnRimY, (kOwnshipTail + kRangeOnRimY - kRangePad - kRingWordsHeight) / 2);

constexpr const Layout& layout_of(const RadarSnapshot& snapshot) {
    return snapshot.plot == RadarPlot::All ? kRangeOnTheRim : kRangeOnTheRing;
}

int half_chord_in_half_pixels(int radius, int row) {
    const int32_t squared = 4 * radius * radius - (2 * row + 1) * (2 * row + 1);
    if (squared < 0) return -1;
    int root = wire::square_root<int32_t>(squared);
    while (root * root > squared) root--;
    return (root - 1) / 2;
}

void ring(ui::Canvas& canvas, int radius) {
    for (int row = 0; row < radius; row++) {
        const int outer = half_chord_in_half_pixels(radius, row);
        if (outer < 0) continue;
        const int inner = half_chord_in_half_pixels(radius - kRingWidth, row) + 1;
        const int width = outer - inner + 1;
        canvas.horizontal_line(kFar + inner, kFar + row, width, true);
        canvas.horizontal_line(kFar + inner, kNear - row, width, true);
        canvas.horizontal_line(kNear - outer, kFar + row, width, true);
        canvas.horizontal_line(kNear - outer, kNear - row, width, true);
    }
}

struct Box {
    int x;
    int y;
    int width;
    int height;
};

Box padded(int x, int y, int width, int height, int pad = kLabelPad) {
    return {x - pad, y - pad, width + 2 * pad, height + 2 * pad};
}

void clear_behind(ui::Canvas& canvas, int x, int y, int width, int height) {
    const Box box = padded(x, y, width, height);
    canvas.rectangle(box.x, box.y, box.width, box.height, false, true);
}

bool flight_over(const RadarSnapshot& snapshot) {
    return snapshot.flight_time_valid && !snapshot.flight_running;
}

Box clock_box(const RadarSnapshot& snapshot) {
    char text[8];
    format_flight_clock(text, snapshot.flight_seconds, snapshot.flight_time_valid);
    int width = text_width(text, kClockScale);
    if (flight_over(snapshot)) width += kSecondsGap + text_width("00", kSecondsScale);
    return padded(kMargin, kClockY, width, kCharacterHeight * kClockScale);
}

void flight_clock(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    char text[8];
    format_flight_clock(text, snapshot.flight_seconds, snapshot.flight_time_valid);
    const int minutes_width = text_width(text, kClockScale);
    clear_behind(canvas, kMargin, kClockY, minutes_width, kCharacterHeight * kClockScale);
    canvas.draw_text(kMargin, kClockY, text, true, kClockScale);
    if (!flight_over(snapshot)) return;

    char seconds[4];
    seconds[format_unsigned(seconds, snapshot.flight_seconds % 60, 2)] = 0;
    const int x = kMargin + minutes_width + kSecondsGap;
    const int y = kClockY + kCharacterHeight * (kClockScale - kSecondsScale);
    clear_behind(canvas, x, y, text_width(seconds, kSecondsScale),
                 kCharacterHeight * kSecondsScale);
    canvas.draw_text(x, y, seconds, true, kSecondsScale);
}

struct RangeText {
    char number[8];
    const char* unit;
    int number_width;
    int width;
};

RangeText range_text(const RadarSnapshot& snapshot) {
    RangeText range;
    const int written = format_unsigned(
        range.number, static_cast<uint32_t>(range_value(snapshot.range_step, snapshot.units)));
    range.number[written] = 0;
    range.unit = range_unit(snapshot.units);
    range.number_width = text_width(range.number, kRangeScale);
    range.width = range.number_width + kUnitGap + text_width(range.unit, 1);
    return range;
}

Box range_box(const RadarSnapshot& snapshot) {
    const int width = range_text(snapshot).width;
    return padded(kCentreX - width / 2, layout_of(snapshot).range_y, width,
                  kCharacterHeight * kRangeScale, kRangePad);
}

void range_label(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    const RangeText range = range_text(snapshot);
    const Layout& at = layout_of(snapshot);
    const Box box = range_box(snapshot);
    const int x = box.x + kRangePad;
    canvas.rectangle(box.x, box.y, box.width, box.height, false, true);
    canvas.draw_text(x, at.range_y, range.number, true, kRangeScale);
    canvas.draw_text(x + range.number_width + kUnitGap,
                     at.range_y + kCharacterHeight * (kRangeScale - 1), range.unit, true, 1);
}

void flight_word(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    if (!snapshot.fix_valid || !snapshot.flight_running) return;
    const char* state = "FLIGHT";
    clear_behind(canvas, kMargin, kStateY, text_width(state, kStateScale),
                 kCharacterHeight * kStateScale);
    canvas.draw_text(kMargin, kStateY, state, true, kStateScale);
}

const char* ground_word(const RadarSnapshot& snapshot) {
    if (snapshot.flight_running) return nullptr;
    return snapshot.taxiing ? "TAXI" : "GROUND";
}

const char* cell_word(const RadarSnapshot& snapshot, char* out) {
    if (!snapshot.battery_low) return nullptr;
    format_cell(out, snapshot.battery_percent);
    return out;
}

struct RingWords {
    const char* banner{nullptr};
    const char* note{nullptr};
    bool split{false};
};

int format_off_in(char* out, uint8_t minutes) {
    int written = format_unsigned(out, minutes);
    written += format_string(out + written, " MIN");
    out[written] = 0;
    return written;
}

const char* lost_note(const RadarSnapshot& snapshot, const char* banner) {
    if (snapshot.bravo_fix) return "BRAVO GPS";
    const char* stage = gnss::stage_name(snapshot.stage);
    if (stage[0] == 0 || std::strcmp(stage, banner) == 0) return nullptr;
    return stage;
}

RingWords ring_words(const RadarSnapshot& snapshot, char* cell_buffer) {
    const bool own_fix = snapshot.fix_valid && !snapshot.bravo_fix;
    const char* state = own_fix ? ground_word(snapshot) : gnss::stage_name(gnss::Stage::Solving);
    const char* stage = own_fix ? nullptr : lost_note(snapshot, state);
    if (snapshot.off_in_min) {
        format_off_in(cell_buffer, *snapshot.off_in_min);
        return {"OFF IN", cell_buffer, true};
    }
    if (const char* cell = cell_word(snapshot, cell_buffer)) return {cell, state};
    if (own_fix && state != nullptr && snapshot.aircraft[0] != 0) return {state, snapshot.aircraft};
    return {state, stage};
}

bool bravo_live_relaying(const RadarSnapshot& snapshot) {
    return comms::relaying(snapshot.bravo) && !bravo_link_refused(snapshot.bravo_link);
}

BravoCorner bravo_corner(const RadarSnapshot& snapshot) {
    return {snapshot.bravo, snapshot.bravo_battery_low, snapshot.bravo_battery_percent,
            snapshot.bravo_link};
}

Box word_box(const char* word, int y, int scale) {
    const int width = text_width(word, scale);
    return padded(kCentreX - width / 2, y, width, kCharacterHeight * scale);
}

void state_word(ui::Canvas& canvas, const char* word, int y, int scale) {
    const Box box = word_box(word, y, scale);
    canvas.rectangle(box.x, box.y, box.width, box.height, false, true);
    canvas.draw_text(box.x + kLabelPad, box.y + kLabelPad, word, true, scale);
}

constexpr int kLiveBravoWidth = 11;
constexpr int kLiveBravoHeight = 13;
constexpr int kLowCellTabWidth = 11;
constexpr int kLowCellUnitWidth = 21;

Bounds bravo_live_mark(ui::Canvas& canvas, int right, int bottom, bool low_cell) {
    const int bx = right - kLiveBravoWidth;
    const int by = bottom - kLiveBravoHeight;
    if (low_cell) {
        const int cx = bx - (kLowCellTabWidth - 1);
        canvas.rectangle(cx, by, kLowCellTabWidth, kLiveBravoHeight, true, true);
        canvas.rectangle(cx + 1, by + 3, 7, 7, false);
        canvas.rectangle(cx + 8, by + 5, 1, 3, false, true);
        canvas.rectangle(cx + 3, by + 5, 1, 3, false, true);
    }
    canvas.rectangle(bx, by, kLiveBravoWidth, kLiveBravoHeight, false, true);
    framed_letter(canvas, right, bottom, "B");
    const int left = low_cell ? right - kLowCellUnitWidth : bx;
    return {left - 1, by - 1, right, bottom};
}

struct TrafficFooter {
    Box digit;
    Box word;
    Bounds live_bravo;
};

TrafficFooter traffic_count(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    char text[4];
    if (snapshot.receiver_listening || bravo_live_relaying(snapshot))
        text[format_unsigned(text, static_cast<uint32_t>(snapshot.heard_count))] = 0;
    else
        text[format_string(text, "-")] = 0;
    const int digit_width = text_width(text, kTrafficScale);
    const int x = kGlassWidth - kMargin - digit_width;
    const int y = kFooterBottom - kCharacterHeight * kTrafficScale;
    canvas.draw_text(x, y, text, true, kTrafficScale);
    const bool shortened = text[1] != 0;
    const char* word = shortened ? "TFC" : "TRAFFIC";
    const int word_width = text_width(word, 1);
    const int word_x = x - kUnitGap - word_width;
    canvas.draw_text(word_x, kFooterY, word, true, 1);
    const Box digit_box = padded(x, y, digit_width, kCharacterHeight * kTrafficScale);
    const Box word_box = padded(word_x, kFooterY, word_width, kCharacterHeight);
    if (!bravo_live_relaying(snapshot)) return {digit_box, word_box, {0, 0, -1, -1}};
    return {
        digit_box, word_box,
        bravo_live_mark(canvas, kGlassWidth - kMargin, y - kStackGap, snapshot.bravo_battery_low)};
}

bool stationary_on_ground(const RadarSnapshot& snapshot) {
    return snapshot.fix_valid && !snapshot.flight_running && !snapshot.taxiing;
}

bool boxes_overlap(const Box& first, const Box& second) {
    return first.width > 0 && second.width > 0 && first.x < second.x + second.width &&
           second.x < first.x + first.width && first.y < second.y + second.height &&
           second.y < first.y + first.height;
}

Box box_of(const CornerPatch& patch) { return {patch.x, patch.y, patch.width, patch.height}; }

Box box_of(const Bounds& bounds) {
    if (bounds.right < bounds.left || bounds.bottom < bounds.top) return {};
    return {bounds.left, bounds.top, bounds.right - bounds.left + 1,
            bounds.bottom - bounds.top + 1};
}

constexpr int kCardinalScale = 2;
constexpr int kCardinalPad = 4;
constexpr int kCardinalWidth = kCharacterWidth * kCardinalScale;
constexpr int kCardinalHeight = kCharacterHeight * kCardinalScale;

Bounds bounds_of(const Box& box) {
    return {box.x, box.y, box.x + box.width - 1, box.y + box.height - 1};
}

int draw_cardinals(ui::Canvas& canvas, const RadarSnapshot& snapshot, const Layout& layout,
                   int16_t track_angle16, const CornerOverlay& corners, const Box* keep_outs,
                   int keep_out_count, const Bounds* rim_keep_outs, int rim_keep_out_count,
                   Box* drawn_boxes) {
    if (!stationary_on_ground(snapshot)) return 0;
    static constexpr struct {
        char letter;
        int8_t north;
        int8_t east;
    } kCardinals[4] = {{'N', 1, 0}, {'E', 0, 1}, {'S', -1, 0}, {'W', 0, -1}};
    const int32_t half_radius = 2 * layout.outer_radius - kRingWidth;
    int drawn = 0;
    for (const auto& cardinal : kCardinals) {
        const HeadingUp at =
            heading_up(cardinal.north * half_radius, cardinal.east * half_radius, track_angle16);
        const int x = (2 * kFar + at.right - kCardinalWidth + (at.right > 0 ? 1 : 0)) / 2;
        const int y = (2 * kFar - at.ahead - kCardinalHeight + (at.ahead < 0 ? 1 : 0)) / 2;
        if (x < 0 || y < 0 || x + kCardinalWidth > kGlassWidth ||
            y + kCardinalHeight > kGlassHeight)
            continue;
        const Box box = padded(x, y, kCardinalWidth, kCardinalHeight, kCardinalPad);
        bool blocked = false;
        for (int i = 0; i < keep_out_count; i++) {
            if (boxes_overlap(box, keep_outs[i])) {
                blocked = true;
                break;
            }
        }
        if (blocked) continue;
        if (traffic_overlaps(snapshot, track_angle16, corners, rim_keep_outs, rim_keep_out_count,
                             bounds_of(box)))
            continue;
        canvas.rectangle(box.x, box.y, box.width, box.height, false, true);
        canvas.draw_character(x, y, cardinal.letter, true, kCardinalScale);
        drawn_boxes[drawn++] = box;
    }
    return drawn;
}

int banner_y_inside(const char* word, const Layout& layout) {
    const Box box = word_box(word, layout.banner_y, kBannerScale);
    const int half_width = box.width / 2 + 1;
    const int inside = layout.outer_radius - kRingWidth;
    int y = layout.banner_y;
    while (y > kOwnshipTail + kLabelPad) {
        const int below = y - layout.banner_y + box.y + box.height - kNear;
        if (half_width * half_width + below * below < inside * inside) break;
        y--;
    }
    return y;
}

Box formation_box() {
    return {kNear - kFormationHalfSide, kNear - kFormationHalfSide, 2 * kFormationHalfSide + 2,
            2 * kFormationHalfSide + 2};
}

void formation_square(ui::Canvas& canvas) {
    const int half_side = kFormationHalfSide, corner = kFormationCorner;
    const int x0 = kNear - half_side, x1 = kFar + half_side, y0 = kNear - half_side,
              y1 = kFar + half_side;
    canvas.horizontal_line(x0 + corner + 1, y0, x1 - x0 - 2 * corner - 1, true);
    canvas.horizontal_line(x0 + corner + 1, y1, x1 - x0 - 2 * corner - 1, true);
    canvas.vertical_line(x0, y0 + corner + 1, y1 - y0 - 2 * corner - 1, true);
    canvas.vertical_line(x1, y0 + corner + 1, y1 - y0 - 2 * corner - 1, true);
    for (int step = 0; step <= 90; step++) {
        const int16_t angle = angle16_of_degrees(step);
        const int delta_x = corner - (corner * wire::cosine(angle)) / wire::kTrigOne,
                  delta_y = corner - (corner * wire::sine(angle)) / wire::kTrigOne;
        canvas.set_pixel(x0 + delta_x, y0 + delta_y, true);
        canvas.set_pixel(x1 - delta_x, y0 + delta_y, true);
        canvas.set_pixel(x0 + delta_x, y1 - delta_y, true);
        canvas.set_pixel(x1 - delta_x, y1 - delta_y, true);
    }
}

void formation_counts(ui::Canvas& canvas, const RadarSnapshot& snapshot, int16_t track_angle16) {
    int count[4] = {0, 0, 0, 0};
    for (int i = 0; i < snapshot.target_count; i++) {
        const RadarTarget& target = snapshot.targets[i];
        if (!target.in_formation) continue;
        const HeadingUp at = heading_up(target.north_m, target.east_m, track_angle16);
        const int quadrant = (at.ahead < 0 ? 2 : 0) + (at.right >= 0 ? 1 : 0);
        count[quadrant]++;
    }

    const int left = kNear - kFormationHalfSide + kFormationInset;
    const int right = kFar + kFormationHalfSide - kFormationInset - kCharacterWidth + 1;
    const int fore = kNear - kFormationHalfSide + kFormationInset;
    const int aft = kFar + kFormationHalfSide - kFormationInset - kCharacterHeight + 1;
    const int x[4] = {left, right, left, right};
    const int y[4] = {fore, fore, aft, aft};
    for (int quadrant = 0; quadrant < 4; quadrant++) {
        if (count[quadrant] <= 0) continue;
        char text[4];
        text[format_unsigned(text,
                             static_cast<uint32_t>(count[quadrant] > 9 ? 9 : count[quadrant]))] = 0;
        canvas.draw_text(x[quadrant], y[quadrant], text, true, 1);
    }
}

struct Wedge {
    int32_t x{0};
    int32_t y{0};
};

int alarm_wedges(const RadarSnapshot& snapshot, int16_t track_angle16, Wedge* out) {
    if (!snapshot.alarm_flash) return 0;
    int count = 0;
    for (int i = 0; i < snapshot.target_count && count < kMaxRadarTargets; i++) {
        const RadarTarget& target = snapshot.targets[i];
        if (target.alarm_level < traffic::Level::Advisory || target.alarm_dismissed) continue;
        const HeadingUp at = heading_up(target.north_m, target.east_m, track_angle16);
        if (at.ahead == 0 && at.right == 0) continue;
        out[count++] = {at.right, -at.ahead};
    }
    return count;
}

bool in_wedge(const Wedge& wedge, int64_t half_x, int64_t half_y) {
    const int64_t along = half_x * wedge.x + half_y * wedge.y;
    if (along <= 0) return false;
    const int64_t across = half_x * wedge.y - half_y * wedge.x;
    return (across < 0 ? -across : across) * kTangentScale <= kWedgeEdgeTangentE4 * along;
}

bool in_any_wedge(const Wedge* wedges, int wedge_count, int64_t half_x, int64_t half_y) {
    for (int i = 0; i < wedge_count; i++)
        if (in_wedge(wedges[i], half_x, half_y)) return true;
    return false;
}

bool inside_rounded(const Box& box, int corner, int x, int y) {
    const int past_left = box.x + corner - x;
    const int past_right = x - (box.x + box.width - 1 - corner);
    const int past_top = box.y + corner - y;
    const int past_bottom = y - (box.y + box.height - 1 - corner);
    if (x < box.x || y < box.y || past_right > corner || past_bottom > corner) return false;
    const int delta_x = past_left > 0 ? past_left : (past_right > 0 ? past_right : 0);
    const int delta_y = past_top > 0 ? past_top : (past_bottom > 0 ? past_bottom : 0);
    return delta_x * delta_x + delta_y * delta_y <= corner * corner;
}

bool spared(const Box* keep_out, int keep_out_count, int x, int y) {
    for (int i = 0; i < keep_out_count; i++)
        if (inside_rounded(keep_out[i], kReadingCorner, x, y)) return true;
    return false;
}

bool at_the_apex(const Box* formation, int64_t radius_squared, int x, int y) {
    if (formation) return inside_rounded(*formation, kFormationCorner, x, y);
    return radius_squared < 4 * static_cast<int64_t>(kWedgeInnerRadius) * kWedgeInnerRadius;
}

void invert_wedges(ui::Canvas& canvas, int outer_radius, const Wedge* wedges, int wedge_count,
                   const Box* keep_out, int keep_out_count, const Box* formation) {
    const int inside = outer_radius - kRingWidth;
    const int64_t inside_squared = 4 * static_cast<int64_t>(inside) * inside;
    const int bottom = kFar + outer_radius < kGlassHeight ? kFar + outer_radius : kGlassHeight;
    for (int y = kFar - outer_radius; y < bottom; y++) {
        const int64_t half_y = 2 * (y - kFar) + 1;
        for (int x = kFar - outer_radius; x < kFar + outer_radius; x++) {
            const int64_t half_x = 2 * (x - kFar) + 1;
            const int64_t radius_squared = half_x * half_x + half_y * half_y;
            if (radius_squared > inside_squared || at_the_apex(formation, radius_squared, x, y))
                continue;
            if (!in_any_wedge(wedges, wedge_count, half_x, half_y)) continue;
            if (spared(keep_out, keep_out_count, x, y)) continue;
            canvas.set_pixel(x, y, !canvas.get_pixel(x, y));
        }
    }
}

}

void draw_radar(ui::Canvas& canvas, const RadarSnapshot& snapshot) {
    canvas.clear(true);

    const Layout& layout = layout_of(snapshot);
    ring(canvas, layout.outer_radius);
    ui::draw_skyship(canvas, kFar, kNear);
    flight_clock(canvas, snapshot);
    flight_word(canvas, snapshot);
    range_label(canvas, snapshot);
    const TrafficFooter traffic = traffic_count(canvas, snapshot);
    const Bounds live_bravo = traffic.live_bravo;
    CornerPatch bravo_patch{};
    CornerPatch bearingless_patch{};
    if (bravo_live_relaying(snapshot)) {
        bearingless_patch = draw_bearingless(canvas, snapshot);
    } else {
        bravo_patch = draw_bravo_corner(canvas, bravo_corner(snapshot), MarkLines::WordAndReason);
    }
    const CornerPatch no_tx_patch_box = draw_radar_no_tx(canvas, snapshot.no_tx);
    const CornerOverlay corners{no_tx_patch_box, bravo_patch,
                                bravo_badge_lost(snapshot.bravo, snapshot.bravo_link)};

    const Box range = range_box(snapshot);
    const Box clock = clock_box(snapshot);
    Box readings[8] = {range, clock};
    int reading_count = 2;
    char cell_buffer[12];
    const RingWords ring = ring_words(snapshot, cell_buffer);
    const int banner_y = ring.banner ? banner_y_inside(ring.banner, layout) : layout.banner_y;
    const int note_y = ring.split ? banner_y + line_pitch(kBannerScale)
                                  : layout.note_y - layout.banner_y + banner_y;
    const int note_scale = ring.split ? kBannerScale : kNoteScale;
    if (ring.banner) {
        state_word(canvas, ring.banner, banner_y, kBannerScale);
        readings[reading_count++] = word_box(ring.banner, banner_y, kBannerScale);
    }
    if (ring.note) {
        state_word(canvas, ring.note, note_y, note_scale);
        readings[reading_count++] = word_box(ring.note, note_y, note_scale);
    }

    const int16_t track_angle16 =
        angle16_of_degrees(to_degrees(CentiDegrees(snapshot.track_cdeg)).value);
    Bounds rim_keep_outs[4];
    int rim_keep_out_count = 0;
    rim_keep_outs[rim_keep_out_count++] = bounds_of(range);
    if (no_tx_patch_box.width > 0)
        rim_keep_outs[rim_keep_out_count++] = {no_tx_patch_box.x, no_tx_patch_box.y,
                                               no_tx_patch_box.x + no_tx_patch_box.width,
                                               no_tx_patch_box.y + no_tx_patch_box.height};
    if (bravo_patch.width > 0)
        rim_keep_outs[rim_keep_out_count++] = {bravo_patch.x - 1, bravo_patch.y,
                                               bravo_patch.x + bravo_patch.width - 1,
                                               bravo_patch.y + bravo_patch.height};
    if (live_bravo.right >= live_bravo.left) rim_keep_outs[rim_keep_out_count++] = live_bravo;

    const Box cardinal_keep_outs[] = {
        range,
        clock,
        traffic.digit,
        traffic.word,
        box_of(live_bravo),
        box_of(no_tx_patch_box),
        box_of(bravo_patch),
        box_of(bearingless_patch),
        reading_count > 2 ? readings[2] : Box{},
        reading_count > 3 ? readings[3] : Box{},
    };
    reading_count +=
        draw_cardinals(canvas, snapshot, layout, track_angle16, corners, cardinal_keep_outs,
                       static_cast<int>(sizeof(cardinal_keep_outs) / sizeof(cardinal_keep_outs[0])),
                       rim_keep_outs, rim_keep_out_count, readings + reading_count);

    if (snapshot.fix_valid) {
        plot_leaders(canvas, snapshot, track_angle16, corners);
        plot_blips(canvas, snapshot, track_angle16, corners);
    }

    Wedge wedges[kMaxRadarTargets];
    const int wedge_count = alarm_wedges(snapshot, track_angle16, wedges);
    if (wedge_count > 0) {
        const Box square = formation_box();
        invert_wedges(canvas, layout.outer_radius, wedges, wedge_count, readings, reading_count,
                      snapshot.formation_members > 0 ? &square : nullptr);
    }

    if (snapshot.formation_members > 0) {
        formation_square(canvas);
        formation_counts(canvas, snapshot, track_angle16);
    }

    if (snapshot.fix_valid && snapshot.plot == RadarPlot::All)
        plot_rim(canvas, snapshot, track_angle16, rim_keep_outs, rim_keep_out_count);
}

}

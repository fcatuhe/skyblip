#include "products/skyblip_go/pages/rf_check.h"

#include "core/util/format.h"
#include "products/skyblip_go/pages/frame.h"
#include "protocols/common/geometry.h"

namespace skyblip::go {

namespace {
constexpr int kLeft = 4;
using ui::kCellWidth;
constexpr int column_x(int cell) { return kLeft + cell * kCellWidth; }

constexpr int kTitleY = 2;
constexpr int kSummaryY = 13;
constexpr int kRuleY = 23;
constexpr int kHeaderY = 27;
constexpr int kFirstRowY = 39;
constexpr int kLineHeight = 10;
constexpr int kFooterRuleY = 171;
constexpr int kFooterLine1Y = 176;
constexpr int kFooterLine2Y = 187;

constexpr int kSourceX = column_x(0);
constexpr int kIdX = column_x(4);
constexpr int kDistEnd = column_x(16);
constexpr int kRssiEnd = column_x(21);
constexpr int kDiffEnd = column_x(28);
constexpr int kDirX = column_x(29);
constexpr int kRightEnd = column_x(32);

const char* source_tag(model::Source source) {
    switch (source) {
        case model::Source::AdslUplink: return "PST";
        case model::Source::AdslDirect: return "ADL";
        case model::Source::Alptas: return "FLR";
        case model::Source::Adsb: return "ADB";
        case model::Source::Own: return "OWN";
    }
    return "---";
}

int format_verdict(char* out, const RfCheckSnapshot& snapshot) {
    const radio::SignalSummary& summary = snapshot.summary;
    int written = 0;
    if (summary.verdict == radio::SignalVerdict::Weak) {
        written = format_string(out, "WEAK ");
    } else if (summary.verdict == radio::SignalVerdict::Ok) {
        written = format_string(out, "OK ");
    } else if (!snapshot.airborne && summary.best_diff_valid) {
        written = format_string(out, "GND ");
    } else {
        return format_string(out, "WAIT");
    }
    written += format_signed(out + written, summary.best_diff_db, 1, 0, true);
    written += format_string(out + written, "dB");
    return written;
}

void draw_title(ui::Canvas& canvas, const RfCheckSnapshot& snapshot) {
    char verdict[16];
    verdict[format_verdict(verdict, snapshot)] = 0;

    const int verdict_x = kRightEnd - text_cells(verdict) * kCellWidth;
    if (snapshot.marks[0].width == 0 && snapshot.marks[1].width == 0) {
        canvas.draw_text(kLeft, kTitleY, "RF CHECK", true, 1);
        right_aligned(canvas, kRightEnd, kTitleY, verdict);
        return;
    }

    const int y = kTightMarkTop + kNoTxPad;
    const int left =
        snapshot.marks[0].width > 0 ? snapshot.marks[0].x + snapshot.marks[0].width + 2 : kLeft;
    const int right = snapshot.marks[1].width > 0 ? snapshot.marks[1].x - 2 : kRightEnd;
    if (snapshot.marks[1].width == 0 && verdict_x >= left + 2) {
        right_aligned(canvas, kRightEnd, y, verdict);
        if (left + text_width("RF CHECK", 1) + 4 <= verdict_x)
            canvas.draw_text(left, y, "RF CHECK", true, 1);
        return;
    }
    const int avail = right - left;
    const char* title = text_width("RF CHECK", 1) <= avail ? "RF CHECK" : "RF";
    if (text_width(title, 1) <= avail)
        canvas.draw_text(left + (avail - text_width(title, 1)) / 2, y, title, true, 1);
}

void draw_summary_line(ui::Canvas& canvas, const RfCheckSnapshot& snapshot) {
    char text[24];
    int written = 0;
    if (!snapshot.fix_valid) {
        written = format_string(text, "NO FIX");
    } else {
        written = format_string(text, snapshot.airborne ? "AIR " : "GND ");
        written +=
            format_unsigned(text + written, static_cast<uint32_t>(snapshot.summary.total_emitters));
        written += format_string(text + written, " SEEN");
    }
    text[written] = 0;
    canvas.draw_text(kLeft, kSummaryY, text, true, 1);

    written = format_string(text, "BAND ");
    written += format_signed(text + written, snapshot.noise_dbm, 1, 0, true);
    text[written] = 0;
    right_aligned(canvas, kRightEnd, kSummaryY, text);
}

void draw_columns(ui::Canvas& canvas) {
    canvas.draw_text(kSourceX, kHeaderY, "SRC", true, 1);
    canvas.draw_text(kIdX, kHeaderY, "ID", true, 1);
    right_aligned(canvas, kDistEnd, kHeaderY, "DIST");
    right_aligned(canvas, kRssiEnd, kHeaderY, "RSSI");
    right_aligned(canvas, kDiffEnd, kHeaderY, "DIFF");
    canvas.draw_text(kDirX, kHeaderY, "DIR", true, 1);
}

int format_distance(char* out, uint32_t distance_m) {
    if (distance_m < 1000) {
        int written = format_unsigned(out, distance_m);
        return written + format_string(out + written, "m");
    }
    if (distance_m < 10000) {
        const uint32_t tenths = wire::divide_rounded<uint32_t>(distance_m, 100);
        int written = format_unsigned(out, tenths, 1, 1);
        return written + format_string(out + written, "k");
    }
    const uint32_t km = wire::divide_rounded<uint32_t>(distance_m, 1000);
    int written = format_unsigned(out, km);
    return written + format_string(out + written, "k");
}

void draw_row(ui::Canvas& canvas, int y, const radio::SignalEmitter& emitter) {
    char text[16];

    canvas.draw_text(kSourceX, y, source_tag(emitter.source), true, 1);

    if (emitter.source == model::Source::AdslUplink) {
        canvas.draw_text(kIdX, y, "UPLINK", true, 1);
    } else if (emitter.address_valid) {
        text[format_hex(text, emitter.address, 6)] = 0;
        canvas.draw_text(kIdX, y, text, true, 1);
    } else {
        canvas.draw_text(kIdX, y, "------", true, 1);
    }

    if (emitter.distance_valid) {
        text[format_distance(text, emitter.distance_m)] = 0;
        right_aligned(canvas, kDistEnd, y, text);
    } else {
        right_aligned(canvas, kDistEnd, y, "--");
    }

    text[format_signed(text, emitter.rssi_dbm(), 1, 0, true)] = 0;
    right_aligned(canvas, kRssiEnd, y, text);

    if (emitter.diff_valid) {
        int written = format_signed(text, emitter.diff_db, 1, 0, true);
        written += format_string(text + written, "dB");
        text[written] = 0;
        right_aligned(canvas, kDiffEnd, y, text);
    } else {
        right_aligned(canvas, kDiffEnd, y, "--");
    }

    canvas.draw_text(
        kDirX, y, emitter.distance_valid ? radio::compass_word(emitter.direction) : "--", true, 1);
}

void draw_footer(ui::Canvas& canvas, const RfCheckSnapshot& snapshot) {
    canvas.horizontal_line(kLeft, kFooterRuleY, kRightEnd - kLeft, true);

    if (snapshot.summary.verdict == radio::SignalVerdict::Weak) {
        canvas.draw_text(kLeft, kFooterLine1Y, "WEAK SIGNAL FOR DISTANCE", true, 1);
        canvas.draw_text(kLeft, kFooterLine2Y, "CHECK ANTENNA, PLACEMENT, RADIO", true, 1);
        return;
    }

    if (snapshot.summary.verdict == radio::SignalVerdict::Ok) {
        canvas.draw_text(kLeft, kFooterLine1Y, "SIGNAL MATCHES DISTANCE", true, 1);
        char line[36];
        int written = format_string(line, "BEST ");
        written += format_signed(line + written, snapshot.summary.best_diff_db, 1, 0, true);
        written += format_string(line + written, "dB ACROSS ");
        written += format_unsigned(line + written,
                                   static_cast<uint32_t>(snapshot.summary.qualifying_emitters));
        written += format_string(line + written, " AIRCRAFT");
        line[written] = 0;
        canvas.draw_text(kLeft, kFooterLine2Y, line, true, 1);
        return;
    }

    if (!snapshot.airborne) {
        canvas.draw_text(kLeft, kFooterLine1Y, "GROUND: COMPARE RSSI TO DIST", true, 1);
        canvas.draw_text(kLeft, kFooterLine2Y, "AUTO CHECK IN FLIGHT: 3+ AIR", true, 1);
        return;
    }

    canvas.draw_text(kLeft, kFooterLine1Y, "COMPARES SIGNAL TO DISTANCE", true, 1);
    char line[36];
    int written = format_string(line, "NEED ");
    written += format_unsigned(line + written,
                               static_cast<uint32_t>(radio::SignalCheck::kVerdictEmitterFloor));
    written += format_string(line + written, " AIRCRAFT, HAVE ");
    written += format_unsigned(line + written,
                               static_cast<uint32_t>(snapshot.summary.qualifying_emitters));
    written += format_string(line + written, "/");
    written += format_unsigned(line + written,
                               static_cast<uint32_t>(radio::SignalCheck::kVerdictEmitterFloor));
    line[written] = 0;
    canvas.draw_text(kLeft, kFooterLine2Y, line, true, 1);
}

}

void draw_rf_check(ui::Canvas& canvas, const RfCheckSnapshot& snapshot) {
    draw_title(canvas, snapshot);
    draw_summary_line(canvas, snapshot);
    canvas.horizontal_line(kLeft, kRuleY, kRightEnd - kLeft, true);
    draw_columns(canvas);

    if (snapshot.rows == nullptr || snapshot.row_count == 0) {
        canvas.draw_text(kLeft, kFirstRowY + kLineHeight, "NO EMITTERS HEARD", true, 1);
    } else {
        const int rows = snapshot.row_count < kRfCheckRows ? snapshot.row_count : kRfCheckRows;
        for (int i = 0; i < rows; i++)
            draw_row(canvas, kFirstRowY + i * kLineHeight, snapshot.rows[i]);
    }

    draw_footer(canvas, snapshot);
}

}

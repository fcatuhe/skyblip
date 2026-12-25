#include "products/skyblip_go/pages/bravo_log.h"

#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_word.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/page.h"

namespace skyblip::go {

namespace {
constexpr int kLeft = 4;
using ui::kCellWidth;
constexpr int column_x(int cell) { return kLeft + cell * kCellWidth; }

constexpr int kTitleY = 2;
constexpr int kFirmwareY = 14;
constexpr int kCountsY = 24;
constexpr int kRuleY = 34;
constexpr int kFirstRowY = 38;
constexpr int kLineHeight = 10;

constexpr int kClockX = column_x(0);
constexpr int kVerdictX = column_x(13);
constexpr int kAddressX = column_x(19);
constexpr int kRightEnd = column_x(32);

const char* state_word(comms::BravoState state, BravoLink link) {
    if (state == comms::BravoState::Unpaired) return "NOT PAIRED";
    if (const char* word = bravo_word(state, link)) return word;
    return "LIVE";
}

const char* verdict_word(BravoVerdict verdict) {
    switch (verdict) {
        case BravoVerdict::Refused: return "BAD";
        case BravoVerdict::Unplaced: return "TIME";
        case BravoVerdict::Bearingless: return "MODE S";
        case BravoVerdict::Folded: break;
    }
    return "ADS-B";
}

int format_stamp(char* out, const diagnostics::Instant& at) {
    if (!at.utc_dated) {
        const int written = format_string(out, "T+");
        return written + format_unsigned(out + written, at.at_s % kUptimeClockWrapS);
    }
    return format_seconds_of_day(out, at.at_s);
}

void draw_title(ui::Canvas& canvas, const BravoLogSnapshot& snapshot) {
    char text[16];
    if (snapshot.state == comms::BravoState::Unpaired) {
        text[format_string(text, "BRAVO")] = 0;
    } else {
        int written = format_string(text, "BRAVO ");
        written += format_hex(text + written, snapshot.tag, 4);
        text[written] = 0;
    }
    const char* state = state_word(snapshot.state, snapshot.link);
    const int y = snapshot.no_tx_mark.width > 0 ? kTightMarkTop + kNoTxPad : kTitleY;
    right_aligned(canvas, kRightEnd, y, state);
    if (snapshot.no_tx_mark.width == 0) {
        canvas.draw_text(kLeft, y, text, true, 1);
        return;
    }
    const int left = snapshot.no_tx_mark.x + snapshot.no_tx_mark.width + 2;
    const int state_left = kRightEnd - text_cells(state) * kCellWidth - 2;
    const int avail = state_left - left;
    if (text_width(text, 1) <= avail) {
        canvas.draw_text(left + (avail - text_width(text, 1)) / 2, y, text, true, 1);
        return;
    }
    if (snapshot.state != comms::BravoState::Unpaired) {
        int written = format_string(text, "B ");
        written += format_hex(text + written, snapshot.tag, 4);
        text[written] = 0;
        if (text_width(text, 1) <= avail)
            canvas.draw_text(left + (avail - text_width(text, 1)) / 2, y, text, true, 1);
    }
}

int format_cell(char* out, const comms::PeerHealth& health) {
    int written = format_string(out, "BAT ");
    if (health.charging) return written + format_string(out + written, "CHG");
    if (health.charged) return written + format_string(out + written, "FULL");
    if (!health.battery_percent) return written + format_string(out + written, "--");
    written += format_unsigned(out + written, *health.battery_percent);
    return written + format_string(out + written, "%");
}

void draw_health(ui::Canvas& canvas, const comms::PeerHealth& health) {
    char text[24];
    int written = format_string(text, "FW ");
    written += format_string(text + written, health.firmware[0] != 0 ? health.firmware : "--");
    text[written] = 0;
    canvas.draw_text(kLeft, kFirmwareY, text, true, 1);
    written = format_cell(text, health);
    text[written] = 0;
    right_aligned(canvas, kRightEnd, kFirmwareY, text);

    written = format_string(text, "1090 ");
    if (health.frame_rate_hz) {
        written += format_unsigned(text + written, *health.frame_rate_hz);
        written += format_string(text + written, "/S");
    } else {
        written += format_string(text + written, "OFF");
    }
    text[written] = 0;
    canvas.draw_text(kLeft, kCountsY, text, true, 1);
}

void draw_counts(ui::Canvas& canvas, const BravoLogSnapshot& snapshot) {
    char text[sizeof("B  IN  OUT ") + 3 * kUint32Digits];
    int written = format_string(text, "B ");
    written += format_unsigned(text + written, static_cast<uint32_t>(snapshot.tracked));
    written += format_string(text + written, " IN ");
    written += format_unsigned(text + written, snapshot.folded);
    if (snapshot.refused + snapshot.unplaced > 0) {
        written += format_string(text + written, " OUT ");
        written += format_unsigned(text + written, snapshot.refused + snapshot.unplaced);
    }
    text[written] = 0;
    right_aligned(canvas, kRightEnd, kCountsY, text);
}

void draw_row(ui::Canvas& canvas, int y, const BravoLogEntry& entry) {
    char text[16];
    int written = format_stamp(text, entry.at);
    text[written] = 0;
    canvas.draw_text(kClockX, y, text, true, 1);
    canvas.draw_text(kVerdictX, y, verdict_word(entry.verdict), true, 1);
    if (!entry.address_valid) return;
    written = format_hex(text, entry.address, 6);
    text[written] = 0;
    canvas.draw_text(kAddressX, y, text, true, 1);

    if (entry.callsign[0] != 0) {
        right_aligned(canvas, kRightEnd, y, entry.callsign);
        return;
    }
    if (!entry.pressure_altitude_valid) return;
    written = format_string(text, "FL");
    written += format_signed(text + written, entry.pressure_altitude_ft / 100, 3, 0, false);
    text[written] = 0;
    right_aligned(canvas, kRightEnd, y, text);
}

}

void draw_bravo_log(ui::Canvas& canvas, const BravoLogSnapshot& snapshot) {
    draw_title(canvas, snapshot);
    if (snapshot.health != nullptr) draw_health(canvas, *snapshot.health);
    if (snapshot.state != comms::BravoState::Unpaired) draw_counts(canvas, snapshot);
    canvas.horizontal_line(kLeft, kRuleY, kRightEnd - kLeft, true);

    if (snapshot.log == nullptr || snapshot.log->count() == 0) {
        canvas.draw_text(kLeft, kFirstRowY + kLineHeight, "NO FRAME FROM BRAVO", true, 1);
        return;
    }
    const int rows = snapshot.log->count();
    for (int i = 0; i < rows; i++)
        draw_row(canvas, kFirstRowY + i * kLineHeight, snapshot.log->newest(i));
}

}

#include "products/skyblip_go/pages/self_test.h"

#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_word.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/page.h"

namespace skyblip::go {

namespace {

constexpr int kLeft = kSelfTestLeftX;
constexpr int kRight = kSelfTestRightX;
using ui::kCellWidth;
constexpr int kLineHeight = kSelfTestRowHeight;

const char* verdict(PartState state) {
    switch (state) {
        case PartState::Pass: return "PASS";
        case PartState::Fail: return "FAIL";
        case PartState::Absent: break;
    }
    return "NOT FOUND";
}

void leaders(ui::Canvas& canvas, int from_x, int to_x, int y) {
    for (int x = from_x; x < to_x; x += 2 * kCellWidth) canvas.draw_text(x, y, ".", true, 1);
}

const char* bravo_verdict(comms::BravoState state, BravoLink link) {
    if (state == comms::BravoState::Unpaired) return "";
    if (const char* word = bravo_word(state, link)) return word;
    return "ON";
}

void named_row(ui::Canvas& canvas, int y, const char* name, const char* mark) {
    canvas.draw_text(kLeft, y, name, true, 1);
    leaders(canvas, kLeft + (text_cells(name) + 1) * kCellWidth,
            kRight - (text_cells(mark) + 1) * kCellWidth, y);
    right_aligned(canvas, kRight, y, mark);
}

void bravo_row(ui::Canvas& canvas, int y, const SelfTestSnapshot& snapshot) {
    char name[12];
    int written = format_string(name, "BRAVO ");
    written += format_hex(name + written, snapshot.bravo_tag, 4);
    name[written] = 0;
    named_row(canvas, y, name, bravo_verdict(snapshot.bravo, snapshot.bravo_link));
}

}

const char* radio_word(const timing::Requirements& met) { return met.radio ? "CCA OK" : "NO CCA"; }

const char* receiver_word(const timing::Requirements& met, const ports::GnssHealth& health) {
    if (!met.receiver) {
        if (health.rate_held) return "STAMP";
        if (health.config_stage == ports::GnssConfigStage::Ready) return "1 HZ";
        return ports::to_string(health.config_stage);
    }
    if (!met.fix) return "NO FIX";
    if (!met.utc) return "NO UTC";
    if (!met.pps) return "NO PPS";
    return "2 HZ";
}

void draw_self_test(ui::Canvas& canvas, const SelfTestSnapshot& snapshot) {
    canvas.clear(true);

    char text[32];
    int written = format_string(text, "SELF TEST");
    text[written] = 0;
    if (snapshot.marks[0].width == 0 && snapshot.marks[1].width == 0) {
        canvas.draw_text(kLeft, 3, text, true, 2);
    } else {
        const int left =
            snapshot.marks[0].width > 0 ? snapshot.marks[0].x + snapshot.marks[0].width + 3 : kLeft;
        const int right =
            snapshot.marks[1].width > 0 ? snapshot.marks[1].x - 3 : kGlassWidth - kLeft;
        const int avail = right - left;
        if (text_width(text, 2) <= avail)
            canvas.draw_text(left + (avail - text_width(text, 2)) / 2, 3, text, true, 2);
        else
            canvas.draw_text(left + (avail - text_width(text, 1)) / 2, 7, text, true, 1);
    }
    canvas.horizontal_line(kLeft, 21, kGlassWidth - 2 * kLeft, true);

    written = format_string(text, "ID ");
    written += format_air_address(text + written, snapshot.address);
    text[written] = 0;
    canvas.draw_text(kLeft, kSelfTestHeaderY, text, true, 1);
    right_aligned(canvas, kRight, kSelfTestHeaderY, snapshot.reset_reason);

    int y = kSelfTestFirstRowY;
    const int rows = snapshot.part_count < kSelfTestRows ? snapshot.part_count : kSelfTestRows;
    for (int i = 0; i < rows; i++) {
        const SelfTestPart& part = snapshot.parts[i];
        const char* mark = part.no_tx ? kSelfTestNoTxVerdict : verdict(part.state);
        int name_end = kLeft + (text_cells(part.name) + 1) * kCellWidth;
        canvas.draw_text(kLeft, y, part.name, true, 1);
        for (const char* said : {part.detail, part.now}) {
            if (!said) continue;
            canvas.draw_text(name_end, y, said, true, 1);
            name_end += (text_cells(said) + 1) * kCellWidth;
        }
        leaders(canvas, name_end, kRight - (text_cells(mark) + 1) * kCellWidth, y);
        right_aligned(canvas, kRight, y, mark);
        y += kLineHeight;
    }

    const bool show_i2c =
        (snapshot.i2c_addresses && snapshot.i2c_address_count > 0) || snapshot.i2c_scanned;
    if (show_i2c && rows < kSelfTestRows) {
        char bus[kSelfTestRowCells + 1];
        written = format_string(bus, "I2C");
        if (snapshot.i2c_addresses && snapshot.i2c_address_count > 0) {
            for (int i = 0; i < snapshot.i2c_address_count; i++) {
                const char* role = snapshot.i2c_roles ? snapshot.i2c_roles[i] : nullptr;
                if (written + 1 + (role ? text_cells(role) : 2) > kSelfTestRowCells) break;
                written += format_string(bus + written, " ");
                written += role ? format_string(bus + written, role)
                                : format_hex(bus + written, snapshot.i2c_addresses[i], 2);
            }
        } else {
            written += format_string(bus + written, " NONE");
        }
        bus[written] = 0;
        canvas.draw_text(kLeft, y, bus, true, 1);
        y += kLineHeight;
    }

    const bool paired = snapshot.bravo != comms::BravoState::Unpaired;
    const bool warned = snapshot.aircraft_address_warning && !comms::lost(snapshot.bravo) &&
                        !comms::waiting(snapshot.bravo);
    if (snapshot.failure && snapshot.failure[0] != 0 && y < self_test_row_y(kSelfTestRows)) {
        char line[kSelfTestRowCells + 1];
        int n = 0;
        while (n < kSelfTestRowCells && snapshot.failure[n] != 0) {
            line[n] = snapshot.failure[n];
            n++;
        }
        line[n] = 0;
        canvas.draw_text(kLeft, y, line, true, 1);
        y += kLineHeight;
    } else if ((paired || warned) && y < self_test_row_y(kSelfTestRows)) {
        if (warned)
            named_row(canvas, y, kSelfTestAircraftAddressName, kSelfTestUnsetVerdict);
        else
            bravo_row(canvas, y, snapshot);
        y += kLineHeight;
    }

    y += kSelfTestDividerGap;
    canvas.horizontal_line(kLeft, y, kGlassWidth - 2 * kLeft, true);
    y += kSelfTestFooterGap;

    written = 0;
    if (snapshot.battery_valid) {
        written = format_string(text, "BAT ");
        written += format_unsigned(text + written, (snapshot.battery_mv + 5u) / 10u, 1, 2);
        written += format_string(text + written, " V");
    }
    if (snapshot.went_dark_flat)
        written += format_string(text + written, written > 0 ? " WAS EMPTY" : "WAS EMPTY");
    text[written] = 0;
    canvas.draw_text(kLeft, y, text, true, 1);

    const char* status = snapshot.flyable ? "PASS" : "FAIL";
    const int width = (text_cells(status) + 2) * kCellWidth;
    canvas.rectangle(kRight - width, y - kSelfTestVerdictRise, width, kSelfTestVerdictHeight, true,
                     true);
    canvas.draw_text(kRight - width + kCellWidth, y, status, false, 1);
}

}

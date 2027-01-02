#include "products/skyblip_go/pages/nearby.h"

#include "core/model/aircraft.h"
#include "core/units/units.h"
#include "core/util/format.h"
#include "products/skyblip_go/pages/bravo_word.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/no_tx.h"
#include "products/skyblip_go/pages/page.h"
#include "protocols/common/geometry.h"

namespace skyblip::go {

namespace {
using ui::kCellWidth;
using ui::kCharacterHeight;
constexpr int kRuleDrop = 10;
constexpr int kFigureUnitGap = 1;
constexpr int kRelativeHundredsCeiling = 99;
constexpr int32_t kDistanceCeilingE1 = 999;
constexpr char kBearinglessLetter = 'S';

char source_letter(model::Source source) {
    switch (source) {
        case model::Source::AdslDirect: return 'L';
        case model::Source::AdslUplink: return 'U';
        case model::Source::Alptas: return 'F';
        case model::Source::Own: return 'O';
        case model::Source::Adsb: return 'B';
    }
    return '?';
}

void figure(ui::Canvas& canvas, int x_end, int y, const char* value, const char* unit) {
    int x = x_end;
    if (unit[0] != 0) {
        x -= text_cells(unit) * kCellWidth;
        canvas.draw_text(x, y + kCharacterHeight * (kNearbyScale - 1), unit, true, 1);
        x -= kFigureUnitGap;
    }
    canvas.draw_text(x - text_cells(value) * kNearbyCellWidth, y, value, true, kNearbyScale);
}

void battery(ui::Canvas& canvas, int y, std::optional<uint8_t> percent, bool charging,
             bool charged) {
    if (charging || charged) {
        right_aligned(canvas, kNearbyBatteryEnd, y, charging ? "CHG" : "FULL", kNearbyScale);
        return;
    }
    if (!percent) {
        right_aligned(canvas, kNearbyBatteryEnd, y, "--", kNearbyScale);
        return;
    }
    char text[4];
    text[format_unsigned(text, *percent)] = 0;
    figure(canvas, kNearbyBatteryEnd, y, text, "%");
}

void satellites_and_traffic(ui::Canvas& canvas, int y, std::optional<uint8_t> satellites,
                            int traffic) {
    char text[8];
    if (satellites)
        text[format_unsigned(text, *satellites)] = 0;
    else
        text[format_string(text, "--")] = 0;
    figure(canvas, kNearbySatellitesEnd, y, text, "SAT");
    text[format_unsigned(text, static_cast<uint32_t>(traffic))] = 0;
    figure(canvas, kNearbyRelativeAltitudeEnd, y, text, "TFC");
}

void unit_row(ui::Canvas& canvas, int y, const char* label, std::optional<uint8_t> percent,
              bool charging, bool charged, const char* word, std::optional<uint8_t> satellites,
              int traffic) {
    canvas.draw_text(kNearbyIdX, y, label, true, kNearbyScale);
    battery(canvas, y, percent, charging, charged);
    if (word != nullptr)
        right_aligned(canvas, kNearbyRelativeAltitudeEnd, y, word, kNearbyScale);
    else
        satellites_and_traffic(canvas, y, satellites, traffic);
}

const char* stage_word(gnss::Stage stage) {
    const char* word = gnss::stage_name(stage);
    return word[0] != 0 ? word : gnss::stage_name(gnss::Stage::Solving);
}

const char* go_word(const NearbySnapshot& snapshot) {
    return snapshot.fix_valid && !snapshot.bravo_fix ? nullptr : stage_word(snapshot.go.stage);
}

void draw_units(ui::Canvas& canvas, const NearbySnapshot& snapshot) {
    if (snapshot.no_tx != timing::NoTx::None) {
        canvas.draw_text(kNearbyIdX, kNearbyUnitY, "GO", true, kNearbyScale);
        battery(canvas, kNearbyUnitY, snapshot.go.battery_percent, snapshot.go.charging, false);
        draw_no_tx_pill(canvas, snapshot.no_tx, kNearbyRelativeAltitudeEnd, kNearbyUnitY + 1);
    } else {
        unit_row(canvas, kNearbyUnitY, "GO", snapshot.go.battery_percent, snapshot.go.charging,
                 false, go_word(snapshot), snapshot.go.satellites, snapshot.go.traffic);
    }
    const NearbyBravo& bravo = snapshot.bravo;
    if (bravo.state == comms::BravoState::Unpaired) return;
    unit_row(canvas, kNearbyUnitY + kNearbyLineHeight, "B", bravo.battery_percent, bravo.charging,
             bravo.charged, bravo_word(bravo.state, bravo.link), bravo.satellites, bravo.traffic);
}

void banner(ui::Canvas& canvas, int y, const char* text) {
    canvas.draw_text((kGlassWidth - text_cells(text) * kNearbyCellWidth) / 2, y, text, true,
                     kNearbyScale);
}

void draw_head(ui::Canvas& canvas, int y) {
    canvas.draw_text(kNearbyIdX, y, "SRC ID", true, 1);
    right_aligned(canvas, kNearbyDistanceEnd, y, "DIST");
    right_aligned(canvas, kNearbyRelativeAltitudeEnd, y, "ALT");
    canvas.horizontal_line(kNearbyIdX, y + kRuleDrop, kNearbyRelativeAltitudeEnd - kNearbyIdX,
                           true);
}

int32_t relative_hundreds_of_feet(int32_t up_m) {
    const int32_t feet = to_feet(Metres(up_m)).value;
    const int32_t rounded = (feet >= 0 ? feet + 50 : feet - 50) / 100;
    if (rounded > kRelativeHundredsCeiling) return kRelativeHundredsCeiling;
    if (rounded < -kRelativeHundredsCeiling) return -kRelativeHundredsCeiling;
    return rounded;
}

void draw_id(ui::Canvas& canvas, int y, char letter, uint32_t address, const char* callsign) {
    char text[16];
    text[0] = letter;
    text[1] = 0;
    canvas.draw_text(kNearbyIdX, y, text, true, kNearbyScale);
    if (callsign == nullptr || callsign[0] == 0) {
        text[format_hex(text, address, 6)] = 0;
        canvas.draw_text(kNearbyAddressX, y + kNearbyAddressDrop, text, true, 1);
        return;
    }
    int written = 0;
    while (written < kNearbyIdCharacters - 2 && callsign[written] != 0) {
        text[written] = callsign[written];
        written++;
    }
    text[written] = 0;
    canvas.draw_text(kNearbyAddressX, y, text, true, kNearbyScale);
}

void draw_relative_altitude(ui::Canvas& canvas, int y, int32_t up_m, bool up_valid) {
    char text[8];
    int written = 0;
    if (up_valid) {
        const int32_t relative = relative_hundreds_of_feet(up_m);
        written = format_signed(text, relative, 2, 0, relative != 0);
    } else {
        written = format_string(text, "--");
    }
    text[written] = 0;
    right_aligned(canvas, kNearbyRelativeAltitudeEnd, y, text, kNearbyScale);
}

void draw_row(ui::Canvas& canvas, int y, const traffic::RangeRow& row, bool metric) {
    char text[16];
    draw_id(canvas, y, source_letter(row.source), row.address, row.callsign);

    const int32_t distance_e1 =
        metric ? wire::divide_rounded(row.ground_m, 100) : to_nm_e1(Metres(row.ground_m)).value;
    int written = distance_e1 > kDistanceCeilingE1
                      ? format_string(text, "FAR")
                      : format_unsigned(text, static_cast<uint32_t>(distance_e1), 2, 1);
    text[written] = 0;
    right_aligned(canvas, kNearbyDistanceEnd, y, text, kNearbyScale);
    draw_relative_altitude(canvas, y, row.up_m, row.up_valid);
}

void draw_bearingless_row(ui::Canvas& canvas, int y, const traffic::BearinglessRow& row) {
    draw_id(canvas, y, kBearinglessLetter, row.address, row.callsign);
    right_aligned(canvas, kNearbyDistanceEnd, y, "--", kNearbyScale);
    draw_relative_altitude(canvas, y, row.up_m, true);
}

void draw_bearingless_more(ui::Canvas& canvas, int y, int more) {
    char text[16];
    text[0] = kBearinglessLetter;
    text[1] = 0;
    canvas.draw_text(kNearbyIdX, y, text, true, kNearbyScale);
    int written = format_string(text, "+");
    written += format_unsigned(text + written, static_cast<uint32_t>(more));
    written += format_string(text + written, " MORE");
    text[written] = 0;
    canvas.draw_text(kNearbyAddressX, y + kNearbyAddressDrop, text, true, 1);
}

int draw_bearingless(ui::Canvas& canvas, int y, const NearbySnapshot& snapshot) {
    int rows = 0;
    for (int i = 0; i < snapshot.bearingless_count && i < kBearinglessShown; i++)
        draw_bearingless_row(canvas, y + rows++ * kNearbyLineHeight, snapshot.bearingless[i]);
    if (snapshot.bearingless_more > 0)
        draw_bearingless_more(canvas, y + rows++ * kNearbyLineHeight, snapshot.bearingless_more);
    if (rows == 0) return 0;
    const int rule_y = y + (rows - 1) * kNearbyLineHeight + kNearbyBearinglessRuleDrop;
    for (int x = kNearbyIdX; x < kNearbyRelativeAltitudeEnd; x += 2 * kNearbyBearinglessDashPx)
        canvas.horizontal_line(x, rule_y, kNearbyBearinglessDashPx, true);
    return rows;
}

}

void draw_nearby(ui::Canvas& canvas, const NearbySnapshot& snapshot) {
    draw_units(canvas, snapshot);
    const bool paired = snapshot.bravo.state != comms::BravoState::Unpaired;
    const int shift = nearby_shift(paired);
    draw_head(canvas, kNearbyHeadY + shift);

    if (!snapshot.fix_valid) {
        banner(canvas, kNearbyBannerY + shift, stage_word(snapshot.go.stage));
        return;
    }
    const int top = kNearbyFirstRowY + shift;
    const int unplaced = snapshot.bearingless ? draw_bearingless(canvas, top, snapshot) : 0;
    const int placed = snapshot.rows ? snapshot.row_count : 0;
    if (unplaced == 0 && placed == 0) {
        banner(canvas, kNearbyBannerY + shift, "NO TRAFFIC");
        return;
    }

    const int fit = kNearbyRows - (paired ? 1 : 0) - unplaced;
    const int rows = placed < fit ? placed : fit;
    const bool metric = snapshot.units == go::Units::Metric;
    for (int i = 0; i < rows; i++)
        draw_row(canvas, top + (unplaced + i) * kNearbyLineHeight, snapshot.rows[i], metric);
}

}

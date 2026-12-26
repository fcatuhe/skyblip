#include "products/skyblip_go/pages/status.h"

#include "core/units/units.h"
#include "core/util/format.h"
#include "products/skyblip_go/pages/frame.h"
#include "products/skyblip_go/pages/page.h"
#include "protocols/common/geometry.h"

namespace skyblip::go {

namespace {
constexpr int kLeft = 4;
constexpr int kLineHeight = 16;
using ui::kCellWidth;
constexpr int column_x(int cell) { return kLeft + cell * kCellWidth; }

constexpr int kValueX = column_x(5);
constexpr int kAeronauticalNumberEnd = column_x(10);
constexpr int kAeronauticalUnitX = column_x(10);
constexpr int kAeronauticalUnitEnd = column_x(15);
constexpr int kMetricNumberEnd = column_x(22);
constexpr int kMetricUnitX = column_x(22);

const char* solution_dimensions(const StatusSnapshot& snapshot) {
    if (snapshot.fix_mode == gnss::kFixMode3D) return "3D";
    if (snapshot.fix_mode == gnss::kFixMode2D) return "2D";
    return snapshot.satellites >= kFewestSatellitesForAltitude ? "3D" : "2D";
}

int format_elapsed(char* out, uint32_t seconds) {
    constexpr uint32_t kElapsedCeilingS = 9 * 60 + 59;
    const uint32_t capped = seconds > kElapsedCeilingS ? kElapsedCeilingS : seconds;
    int written = format_unsigned(out, capped / 60, 1);
    out[written++] = ':';
    written += format_unsigned(out + written, capped % 60, 2);
    out[written] = 0;
    return written;
}
constexpr uint32_t kImuCountCeiling = 99;
constexpr uint8_t kImuMetaEventInitialised = 16;

int32_t knots(int32_t speed_mm_s) { return to_knots(MillimetresPerSecond(speed_mm_s)).value; }

int32_t centi_kilometres_per_hour(int32_t speed_mm_s) {
    return wire::divide_rounded(speed_mm_s * 36, 100);
}

void row(ui::Canvas& canvas, int y, const char* label, const char* value) {
    canvas.draw_text(kLeft, y, label, true, 1);
    canvas.draw_text(kValueX, y, value, true, 1);
}

void text_row(ui::Canvas& canvas, int y, const char* label, const char* value, const char* unit,
              const char* second_value = "", const char* second_unit = "") {
    canvas.draw_text(kLeft, y, label, true, 1);
    right_aligned(canvas, kAeronauticalNumberEnd, y, value);
    canvas.draw_text(kAeronauticalUnitX, y, unit, true, 1);
    right_aligned(canvas, kMetricNumberEnd, y, second_value);
    canvas.draw_text(kMetricUnitX, y, second_unit, true, 1);
}

struct Quantity {
    int32_t value{0};
    uint8_t decimals{0};
    const char* unit{""};
};

void dual_row(ui::Canvas& canvas, int y, const char* label, Quantity aeronautical, Quantity metric,
              bool plus_sign) {
    char text[16];
    canvas.draw_text(kLeft, y, label, true, 1);

    int written = format_signed(text, aeronautical.value, 1, aeronautical.decimals, plus_sign);
    text[written] = 0;
    right_aligned(canvas, kAeronauticalNumberEnd, y, text);
    canvas.draw_text(kAeronauticalUnitX, y, aeronautical.unit, true, 1);

    written = format_signed(text, metric.value, 1, metric.decimals, plus_sign);
    text[written] = 0;
    right_aligned(canvas, kMetricNumberEnd, y, text);
    canvas.draw_text(kMetricUnitX, y, metric.unit, true, 1);
}

void pressure_row(ui::Canvas& canvas, int y, uint32_t pressure_mpa) {
    char barometer[12];
    const int written =
        format_unsigned(barometer, wire::divide_rounded<uint32_t>(pressure_mpa, 100), 1, 3);
    barometer[written] = 0;

    canvas.draw_text(kLeft, y, "BARO", true, 1);
    right_aligned(canvas, kAeronauticalUnitEnd, y, barometer);
    canvas.draw_text(kMetricUnitX, y, " hPa", true, 1);
}

uint32_t at_most(uint32_t value, uint32_t ceiling) { return value > ceiling ? ceiling : value; }

int imu_sensor_error(char* out, const StatusSnapshot& snapshot) {
    int written = format_string(out, " SE");
    written += format_unsigned(out + written, snapshot.imu_errored_sensor, 1);
    out[written++] = ':';
    written += format_hex(out + written, snapshot.imu_sensor_error, 2);
    return written;
}

int imu_traffic(char* out, const StatusSnapshot& snapshot) {
    if (snapshot.imu_sensor_error != 0) return imu_sensor_error(out, snapshot);

    const bool stuck = snapshot.imu_unparsed != 0;
    int written = format_string(out, stuck ? " U" : " B");
    written += format_unsigned(
        out + written,
        at_most(stuck ? snapshot.imu_unparsed : snapshot.imu_fifo_bytes, kImuCountCeiling), 1);
    if (snapshot.imu_error != 0) {
        written += format_string(out + written, " E");
        written += format_hex(out + written, snapshot.imu_error, 2);
    } else if (snapshot.imu_meta_event != kImuMetaEventInitialised) {
        written += format_string(out + written, " M");
        written += format_unsigned(out + written, snapshot.imu_meta_event, 1);
    } else {
        written += format_string(out + written, " I");
        written += format_hex(out + written, snapshot.imu_interrupt, 2);
    }
    return written;
}

void imu_field(ui::Canvas& canvas, int y, const StatusSnapshot& snapshot) {
    char text[24];
    int written = format_string(text, "IMU ");
    written += format_string(text + written, snapshot.imu_stage);
    if (snapshot.imu_fault != nullptr && snapshot.imu_fault[0] != 0) {
        written += format_string(text + written, " ");
        written += format_string(text + written, snapshot.imu_fault);
    } else if (snapshot.slip_valid) {
        written += format_string(text + written, " ");
        written += format_signed(text + written, snapshot.slip_mg, 1, 0, true);
        written += format_string(text + written, "mg");
    } else {
        written += imu_traffic(text + written, snapshot);
    }
    text[written] = 0;
    right_aligned(canvas, kGlassWidth - kLeft, y, text);
}

void battery_row(ui::Canvas& canvas, int y, const StatusSnapshot& snapshot) {
    if (!snapshot.battery_valid && !snapshot.charging) {
        row(canvas, y, "BAT", "no sensor");
        return;
    }

    char volts[8] = "--";
    char percent[8] = "--";
    if (snapshot.battery_valid) {
        int written = format_unsigned(volts, snapshot.battery_mv, 1, 3);
        volts[written] = 0;
        written = format_unsigned(percent, snapshot.battery_percent, 1);
        percent[written] = 0;
    }

    const char* mark = snapshot.charge == power::ChargeCondition::TooHot    ? "% HOT"
                       : snapshot.charge == power::ChargeCondition::TooCold ? "% CLD"
                       : snapshot.charging                                  ? "% CHG"
                       : snapshot.battery_low                               ? "% LOW"
                                                                            : "%";
    text_row(canvas, y, "BAT", volts, " V", percent, mark);
}
}

void draw_status(ui::Canvas& canvas, const StatusSnapshot& snapshot) {
    canvas.clear(true);

    char text[32];
    char bare_id[16];
    bare_id[format_air_address(bare_id, snapshot.address)] = 0;
    int written = format_string(text, "ID ");
    written += format_string(text + written, bare_id);
    text[written] = 0;

    const bool has_callsign = snapshot.callsign != nullptr && snapshot.callsign[0] != 0;
    const bool show_callsign = has_callsign && snapshot.marks[1].width == 0;
    if (snapshot.marks[0].width == 0 && snapshot.marks[1].width == 0) {
        canvas.draw_text(kLeft, 3, text, true, 2);
        if (show_callsign) right_aligned(canvas, kGlassWidth - kLeft, 8, snapshot.callsign);
    } else {
        const int left =
            snapshot.marks[0].width > 0 ? snapshot.marks[0].x + snapshot.marks[0].width + 3 : kLeft;
        const int callsign_left =
            show_callsign ? kGlassWidth - kLeft - text_cells(snapshot.callsign) * kCellWidth - 3
                          : kGlassWidth - kLeft;
        const int right = snapshot.marks[1].width > 0 ? snapshot.marks[1].x - 3 : callsign_left;
        const int avail = right - left;
        if (text_width(text, 2) <= avail) {
            canvas.draw_text(left + (avail - text_width(text, 2)) / 2, 3, text, true, 2);
        } else if (text_width(bare_id, 2) <= avail) {
            canvas.draw_text(left + (avail - text_width(bare_id, 2)) / 2, 3, bare_id, true, 2);
        } else {
            canvas.draw_text(left + (avail - text_width(text, 1)) / 2, 7, text, true, 1);
        }
        if (show_callsign) right_aligned(canvas, kGlassWidth - kLeft, 8, snapshot.callsign);
    }
    canvas.horizontal_line(kLeft, 21, kGlassWidth - 2 * kLeft, true);

    int y = 27;

    written = format_string(text, " ");
    if (snapshot.utc_valid)
        written += format_seconds_of_day(text + written, snapshot.utc_s);
    else
        written += format_string(text + written, "--:--:--");
    text[written] = 0;

    if (snapshot.fix_valid) {
        char satellites[4];
        written = format_unsigned(satellites, snapshot.satellites, 2);
        satellites[written] = 0;
        text_row(canvas, y, "GNSS", satellites, " SAT", "UTC", text);
        canvas.draw_text(kValueX, y, solution_dimensions(snapshot), true, 1);
    } else {
        char stage[24];
        written = format_string(stage, gnss::stage_name(snapshot.stage));
        stage[written++] = ' ';
        written += format_elapsed(stage + written, snapshot.stage_s);
        stage[written] = 0;
        text_row(canvas, y, "GNSS", "", "", "UTC", text);
        canvas.draw_text(kValueX, y, stage, true, 1);
    }
    y += kLineHeight;

    if (snapshot.fix_valid) {
        written = format_signed(text, snapshot.latitude_1e7, 1, 7, false);
        text[written] = 0;
        canvas.draw_text(kLeft, y, "LAT", true, 1);
        right_aligned(canvas, kAeronauticalUnitEnd, y, text);

        written = format_string(text, "LON ");
        written += format_signed(text + written, snapshot.longitude_1e7, 1, 7, false);
        text[written] = 0;
        right_aligned(canvas, kGlassWidth - kLeft, y, text);
    } else {
        row(canvas, y, "LAT", "no fix");
    }
    y += kLineHeight;

    written = format_unsigned(text, static_cast<uint32_t>(snapshot.track_cdeg), 5, 2);
    text[written] = 0;
    text_row(canvas, y, "TRK", text, " TRUE");
    imu_field(canvas, y, snapshot);
    y += kLineHeight;

    char count[8];
    written = format_unsigned(count, static_cast<uint32_t>(snapshot.heard_count), 1);
    count[written] = 0;
    char transmit[16];
    written = format_string(transmit, snapshot.transmitting ? " ON" : " OFF");
    if (!snapshot.transmitting && snapshot.no_tx != timing::NoTx::None) {
        written += format_string(transmit + written, " ");
        written += format_string(transmit + written, timing::to_string(snapshot.no_tx));
    }
    transmit[written] = 0;
    if (kMetricUnitX + text_width(transmit, 1) > kGlassWidth - kLeft) {
        text_row(canvas, y, "TFC", count, "");
        char full_tx[20];
        int tx_written = format_string(full_tx, "TX");
        tx_written += format_string(full_tx + tx_written, transmit);
        full_tx[tx_written] = 0;
        right_aligned(canvas, kGlassWidth - kLeft, y, full_tx);
    } else {
        text_row(canvas, y, "TFC", count, "", "TX", transmit);
    }
    y += kLineHeight;

    if (snapshot.barometer_valid)
        pressure_row(canvas, y, snapshot.pressure_mpa);
    else
        row(canvas, y, "BARO", "no sensor");
    y += kLineHeight;

    dual_row(canvas, y, "GNSS", {to_feet(Millimetres(snapshot.altitude_mm)).value, 0, " ft"},
             {wire::divide_rounded(snapshot.altitude_mm, 100), 1, " m"}, false);
    y += kLineHeight;

    if (snapshot.barometer_valid)
        dual_row(canvas, y, "STD",
                 {to_feet(Millimetres(snapshot.altitude_standard_mm)).value, 0, " ft"},
                 {wire::divide_rounded(snapshot.altitude_standard_mm, 10), 2, " m"}, false);
    y += kLineHeight;

    dual_row(canvas, y, "SPD", {knots(snapshot.speed_mm_s), 0, " kt"},
             {centi_kilometres_per_hour(snapshot.speed_mm_s), 2, " km/h"}, false);
    y += kLineHeight;

    dual_row(canvas, y, "VS",
             {to_feet_per_minute(MillimetresPerSecond(snapshot.climb_mm_s)).value, 0, " fpm"},
             {snapshot.climb_mm_s, 3, " m/s"}, true);
    y += kLineHeight;

    battery_row(canvas, y, snapshot);
    if (snapshot.rf_weak) {
        char warning[36];
        int w = format_string(warning, "RF WEAK ");
        w += format_signed(warning + w, snapshot.rf_diff_db, 1, 0, true);
        w += format_string(warning + w, "dB CHECK ANT/POS/RX");
        warning[w] = 0;
        canvas.draw_text(kLeft, y + 14, warning, true, 1);
    }
}

}

#include "products/skyblip_go/pages/settings_changes.h"

#include <cstring>

#include "core/util/format.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/menu.h"

namespace skyblip::go {

namespace {

constexpr int kMaxChanges = 12;

constexpr int kRowBytes = 2 * kConfirmDetailColumns + 2;

struct Rows {
    char text[kMaxChanges][kRowBytes]{};
    int count{0};

    char* next() { return text[count++]; }
};

void menu_row(Rows& rows, MenuRow row, const Settings& to, bool sounds = true) {
    char* out = rows.next();
    int written = format_string(out, menu_row_label(row));
    out[written++] = ' ';
    MenuValues values;
    values.settings = to;
    values.aircraft = to.flown();
    values.sounds = sounds;
    menu_row_value(out + written, row, values);
}

void callsign_row(Rows& rows, const Aircraft& to) {
    char* out = rows.next();
    int written = format_string(out, menu_row_label(MenuRow::Callsign));
    out[written++] = ' ';
    written += format_string(out + written, to.callsign[0] != 0 ? to.callsign : "NONE");
    out[written] = 0;
}

const char* panel_drive_word(ports::PanelDrive drive) {
    switch (drive) {
        case ports::PanelDrive::Held: return "HELD";
        case ports::PanelDrive::Reink: return "REINK";
        case ports::PanelDrive::Full: return "FULL";
        case ports::PanelDrive::Standard: break;
    }
    return "STANDARD";
}

void panel_drive_row(Rows& rows, const Settings& to) {
    char* out = rows.next();
    int written = format_string(out, "SCREEN ");
    written += format_string(out + written, panel_drive_word(to.panel_drive));
    out[written] = 0;
}

void signed_row(Rows& rows, const char* label, int value, uint8_t fraction_digits,
                const char* unit) {
    char* out = rows.next();
    int written = format_string(out, label);
    out[written++] = ' ';
    written += format_signed(out + written, value, 1, fraction_digits);
    written += format_string(out + written, unit);
    out[written] = 0;
}

int lines_of(const char* row) { return text_cells(row) > kConfirmDetailColumns ? 2 : 1; }

int join(const Rows& rows, char* out) {
    int needed = 0;
    for (int i = 0; i < rows.count; i++) needed += lines_of(rows.text[i]);
    const int room = needed > kConfirmDetailRows ? kConfirmDetailRows - 1 : kConfirmDetailRows;
    int shown = 0;
    for (int used = 0; shown < rows.count && used + lines_of(rows.text[shown]) <= room; shown++)
        used += lines_of(rows.text[shown]);
    int written = 0;
    for (int i = 0; i < shown; i++) {
        if (i > 0) out[written++] = '\n';
        written += format_string(out + written, rows.text[i]);
    }
    if (shown < rows.count) {
        if (shown > 0) out[written++] = '\n';
        written += format_string(out + written, "AND ");
        written += format_unsigned(out + written, static_cast<uint32_t>(rows.count - shown));
        written += format_string(out + written, " MORE");
    }
    out[written] = 0;
    return written;
}

}

int describe_settings_changes(const Settings& from, const Settings& to, char* out, int capacity,
                              bool sounds) {
    if (capacity < kSettingsChangesBytes) return 0;
    Rows rows;
    const Aircraft& was = from.flown();
    const Aircraft& is = to.flown();
    if (is.aircraft_type != was.aircraft_type) menu_row(rows, MenuRow::AircraftType, to);
    if (std::strncmp(is.callsign, was.callsign, kCallsignBytes) != 0) callsign_row(rows, is);
    if (is.aircraft_address != was.aircraft_address) menu_row(rows, MenuRow::AircraftAddress, to);
    if (is.flarm_id != was.flarm_id) menu_row(rows, MenuRow::FlarmId, to);
    if (to.units != from.units) menu_row(rows, MenuRow::Units, to);
    if (to.plot != from.plot) menu_row(rows, MenuRow::Plot, to);
    if (to.mode_s != from.mode_s) menu_row(rows, MenuRow::ModeS, to);
    if (to.alarm != from.alarm) menu_row(rows, MenuRow::Alarm, to, sounds);
    if (to.panel_drive != from.panel_drive) panel_drive_row(rows, to);
    if (to.power_switch != from.power_switch) menu_row(rows, MenuRow::Power, to);
    if (to.battery_offset_mv != from.battery_offset_mv)
        signed_row(rows, "BATTERY", to.battery_offset_mv, 0, " MV");
    if (to.frequency_trim_e1_ppm != from.frequency_trim_e1_ppm)
        signed_row(rows, "FREQ", to.frequency_trim_e1_ppm, 1, " PPM");
    if (rows.count == 0) return 0;
    return join(rows, out);
}

const char* aircraft_change_title(AircraftOperation operation) {
    switch (operation) {
        case AircraftOperation::Use: return "USE AIRCRAFT";
        case AircraftOperation::Add:
        case AircraftOperation::AddAndUse: return "NEW AIRCRAFT";
        case AircraftOperation::Delete: return "DELETE AIRCRAFT";
        case AircraftOperation::Edit:
        case AircraftOperation::EditInUse: break;
    }
    return "EDIT AIRCRAFT";
}

int describe_aircraft_change(const AircraftChange& change, char* out, int capacity) {
    if (capacity < kSettingsChangesBytes) return 0;
    int written = format_string(out, aircraft_change_title(change.operation));
    out[written++] = '\n';
    written += aircraft_name(out + written, change.aircraft);
    if (change.operation == AircraftOperation::AddAndUse)
        written += format_string(out + written, "\nIN USE");
    if (change.next_in_use) {
        written += format_string(out + written, "\nTHEN ");
        written += aircraft_name(out + written, *change.next_in_use);
    }
    out[written] = 0;
    return written;
}

void draw_aircraft_confirm(ui::Canvas& canvas, const AircraftChange& change, bool trusts_browser,
                           uint32_t seconds_left) {
    draw_heading(canvas, aircraft_change_title(change.operation), Heading::Interrupt);
    const Aircraft& aircraft = change.aircraft;
    char name[kAircraftNameBytes];
    char address[kAircraftNameBytes];
    char flarm[kAircraftNameBytes];
    char next[kAircraftNameBytes];
    aircraft_name(name, aircraft);
    BodyLine body[8];
    int count = 0;
    const bool roomy = !trusts_browser && !change.next_in_use;
    const bool typed = aircraft.aircraft_type != 0 && named_aircraft_type(aircraft.aircraft_type);
    if (typed && roomy) body[count++] = {aircraft_type_name(aircraft.aircraft_type)};
    body[count++] = {name, text_cells(name) > kCallsignCharacters ? kMenuScale : kCallsignScale};
    if (aircraft.aircraft_address != kAircraftAddressUnset && aircraft.callsign[0] != 0) {
        int written = format_string(address, "ADS-B ");
        address[written + format_hex(address + written, aircraft.aircraft_address, 6)] = 0;
        body[count++] = {address};
    }
    if (aircraft.flarm_id != kFlarmIdUnset && roomy &&
        (aircraft.callsign[0] != 0 || aircraft.aircraft_address != kAircraftAddressUnset)) {
        int written = format_string(flarm, "FLARM ");
        flarm[written + format_hex(flarm + written, aircraft.flarm_id, 6)] = 0;
        body[count++] = {flarm};
    }
    if (change.operation == AircraftOperation::AddAndUse) body[count++] = {kInUseText};
    if (change.next_in_use) {
        aircraft_name(next, *change.next_in_use);
        body[count++] = {kThenInUseText};
        body[count++] = {next};
    }
    if (trusts_browser) {
        body[count++] = {""};
        body[count++] = {kConfirmTrustsBrowser};
    }
    draw_question_body(canvas, Heading::Interrupt, seconds_left, body, count);
    draw_keys(canvas, {kConfirmAllowVerb, kConfirmCancelVerb});
}

}

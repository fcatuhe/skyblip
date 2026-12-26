#include "products/skyblip_go/pages/menu.h"

#include "core/util/format.h"
#include "products/skyblip_go/pages/confirm.h"

namespace skyblip::go {

namespace {

constexpr MenuRow kRadarMenuRows[] = {MenuRow::Light, MenuRow::Aircraft, MenuRow::Range,
                                      MenuRow::Alarm, MenuRow::Setup};
constexpr MenuRow kSetupMenuRows[] = {MenuRow::Units, MenuRow::Plot, MenuRow::Bravo, MenuRow::ModeS,
                                      MenuRow::Power};
constexpr MenuRow kAircraftListRows[] = {
    MenuRow::ListedAircraft, MenuRow::ListedAircraft, MenuRow::ListedAircraft,
    MenuRow::ListedAircraft, MenuRow::ListedAircraft, MenuRow::ListedAircraft,
    MenuRow::ListedAircraft, MenuRow::ListedAircraft, MenuRow::NewAircraft};
static_assert(sizeof(kAircraftListRows) / sizeof(kAircraftListRows[0]) == kAircraftCeiling + 1,
              "one row per stored aircraft, then NEW AIRCRAFT");
constexpr MenuRow kAircraftEditorRows[] = {
    MenuRow::Detected,   MenuRow::AircraftType, MenuRow::Callsign, MenuRow::AircraftAddress,
    MenuRow::FlarmHeard, MenuRow::FlarmId,      MenuRow::Delete};
constexpr MenuRow kNearbyMenuRows[] = {MenuRow::Status,   MenuRow::RfCheck,  MenuRow::Satellites,
                                       MenuRow::RadioLog, MenuRow::BravoLog, MenuRow::SelfTest};

template <int Count>
constexpr Menu menu_of(const MenuRow (&rows)[Count]) {
    return Menu{rows, Count};
}

const char* alarm_name(const go::Settings& settings, bool sounds) {
    const go::Alarm alarm = settings.alarm;
    if (alarm == go::Alarm::Off) return "OFF";
    if (alarm == go::Alarm::Visual || !go::alarm_sounds(settings, sounds)) return "VISUAL";
    if (!sounds) return alarm == go::Alarm::Soft ? "BRAVO SOFT" : "BRAVO LOUD";
    return alarm == go::Alarm::Soft ? "SOFT" : "LOUD";
}

const char* backlight_name(ports::Backlight level) {
    switch (level) {
        case ports::Backlight::Off: return "OFF";
        case ports::Backlight::Low: return "LOW";
        case ports::Backlight::Medium: return "MEDIUM";
        case ports::Backlight::High: return "HIGH";
    }
    return "OFF";
}

}

void menu_row_text(ui::Canvas& canvas, int line, const char* label, const char* value,
                   bool focused) {
    const int top = menu_line_top(line);
    const int y = menu_line_text_y(line);
    if (focused)
        canvas.rounded_rectangle(2, top, kGlassWidth - 4, kMenuBarHeight, kMenuBarRadius, true,
                                 true);
    const bool ink = !focused;
    canvas.draw_text(kMenuLeftX, y, label, ink, kMenuScale);
    canvas.draw_text(kMenuRightX - text_cells(value) * kMenuCellWidth, y, value, ink, kMenuScale);
}

namespace {

int aircraft_row_value(char* out, const Aircraft& aircraft) {
    return aircraft_name(out, aircraft, kAircraftRowCells);
}

int callsign_value(char* out, const char* callsign) {
    if (callsign[0] == 0) return format_string(out, "NONE");
    int written = 0;
    while (written < kAircraftRowCells && callsign[written] != 0) {
        out[written] = callsign[written];
        written++;
    }
    return written;
}

const char* row_verb(const MenuSnapshot& snapshot) {
    const MenuValues& values = snapshot.values;
    switch (snapshot.focus) {
        case MenuRow::Detected:
            if (values.detected.state == Detection::Unpaired) return "OPEN";
            return notice_verb_word(heard_offer(snapshot.focus, values, snapshot.drafting).verb);
        case MenuRow::FlarmHeard:
            return notice_verb_word(heard_offer(snapshot.focus, values, snapshot.drafting).verb);
        case MenuRow::ListedAircraft:
            return snapshot.focus_index == values.settings.in_use() ? "EDIT" : "USE";
        case MenuRow::NewAircraft: return "ADD";
        case MenuRow::Delete: return kDeleteVerb;
        default: break;
    }
    return opens_a_page(snapshot.focus) || opens_a_submenu(snapshot.focus) ? "OPEN" : "CHANGE";
}

int hex_value(char* out, uint32_t value) {
    return value == kAircraftAddressUnset ? format_string(out, "NONE")
                                          : format_hex(out, value, kAircraftAddressCharacters);
}

void draw_lines_below_field(ui::Canvas& canvas, const char* const* lines, int count) {
    int y = kOwnTransponderY;
    for (int i = 0; i < count; i++) {
        if (lines[i][0] == 0) continue;
        canvas.draw_text(centred_x(lines[i], kMenuScale), y, lines[i], true, kMenuScale);
        y += line_pitch(kMenuScale);
    }
}

void draw_taken(ui::Canvas& canvas, const char* holder) {
    const char* lines[] = {kOwnTransponderRefusedText, kTakenText, holder};
    draw_lines_below_field(canvas, lines, 3);
}

void draw_heard(ui::Canvas& canvas, uint32_t address, const char* heard_text, bool refused) {
    char digits[kAircraftAddressCharacters + 1];
    digits[format_hex(digits, address, kAircraftAddressCharacters)] = 0;
    const char* lines[] = {refused ? kOwnTransponderRefusedText : "", heard_text, digits};
    draw_lines_below_field(canvas, lines, 3);
}

const char* menu_heading(char* out, const MenuSnapshot& snapshot) {
    switch (snapshot.submenu) {
        case Submenu::Setup: return kSetupTitle;
        case Submenu::AircraftList: return kAircraftListTitle;
        case Submenu::AircraftEditor:
            if (snapshot.drafting) return kNewAircraftTitle;
            aircraft_name(out, snapshot.values.aircraft);
            return out;
        case Submenu::None: break;
    }
    return menu_title(snapshot.page);
}

}

Menu menu_for(Page page) {
    switch (page) {
        case Page::Radar: return menu_of(kRadarMenuRows);
        case Page::Nearby: return menu_of(kNearbyMenuRows);
        default: return Menu{};
    }
}

Menu setup_menu() { return menu_of(kSetupMenuRows); }

Menu aircraft_list_menu(int aircraft_count) {
    if (aircraft_count >= kAircraftCeiling) return Menu{kAircraftListRows, kAircraftCeiling};
    return Menu{kAircraftListRows + (kAircraftCeiling - aircraft_count), aircraft_count + 1};
}

Menu aircraft_editor_menu(bool deletable) {
    const Menu all = menu_of(kAircraftEditorRows);
    return Menu{all.rows, deletable ? all.row_count : all.row_count - 1};
}

int menu_row_index(const Menu& menu, MenuRow row) {
    for (int i = 0; i < menu.row_count; i++)
        if (menu.rows[i] == row) return i;
    return -1;
}

int menu_first_row(const Menu&, int focus_index) {
    const int last_line = kMenuLines - 1;
    return focus_index > last_line ? focus_index - last_line : 0;
}

int editor_row_lines(MenuRow row, MenuRow focus) {
    const bool heard = row == MenuRow::Detected || row == MenuRow::FlarmHeard;
    return heard && row == focus ? kDetectedLines : 1;
}

int editor_first_row(const Menu& menu, int focus_index) {
    if (focus_index < 0 || focus_index >= menu.row_count) return 0;
    const MenuRow focus = menu.rows[focus_index];
    int first = 0;
    int lines = 0;
    for (int i = 0; i <= focus_index; i++) lines += editor_row_lines(menu.rows[i], focus);
    while (lines > kMenuLines && first < focus_index)
        lines -= editor_row_lines(menu.rows[first++], focus);
    return first;
}

const char* menu_row_label(MenuRow row) {
    switch (row) {
        case MenuRow::Light: return "LIGHT";
        case MenuRow::AircraftType: return "TYPE";
        case MenuRow::Callsign: return "CALLSIGN";
        case MenuRow::AircraftAddress: return "ADS-B";
        case MenuRow::Units: return "UNITS";
        case MenuRow::Range: return "RANGE";
        case MenuRow::Plot: return "PLOT";
        case MenuRow::Alarm: return "ALARM";
        case MenuRow::Status: return "STATUS";
        case MenuRow::RfCheck: return "RF CHECK";
        case MenuRow::Satellites: return "SATELLITES";
        case MenuRow::RadioLog: return "RADIO LOG";
        case MenuRow::BravoLog: return "BRAVO LOG";
        case MenuRow::SelfTest: return "SELF TEST";
        case MenuRow::Bravo: return "BRAVO";
        case MenuRow::Aircraft: return "AIRCRAFT";
        case MenuRow::Power: return "POWER";
        case MenuRow::ModeS: return "MODE S";
        case MenuRow::Setup: return kSetupTitle;
        case MenuRow::FlarmId: return kFlarmIdLabel;
        case MenuRow::Detected: return kTransponderHeardLabel;
        case MenuRow::FlarmHeard: return kFlarmHeardLabel;
        case MenuRow::NewAircraft: return kNewAircraftRow;
        case MenuRow::Delete: return kDeleteVerb;
        default: return "";
    }
}

Page page_behind(MenuRow row) {
    switch (row) {
        case MenuRow::RadioLog: return Page::RadioLog;
        case MenuRow::BravoLog: return Page::BravoLog;
        case MenuRow::Satellites: return Page::Satellites;
        case MenuRow::Status: return Page::Status;
        case MenuRow::RfCheck: return Page::RfCheck;
        case MenuRow::SelfTest: return Page::SelfTest;
        case MenuRow::Bravo: return Page::Bravo;
        default: return Page::Radar;
    }
}

bool named_aircraft_type(uint8_t code) { return aircraft_type_name(code)[0] != 0; }

const char* aircraft_type_name(uint8_t code) {
    for (const AircraftType& type : kAircraftTypes)
        if (type.code == code) return type.name;
    return "";
}

uint8_t next_aircraft_type(uint8_t code) {
    for (int i = 0; i + 1 < kNamedAircraftTypes; i++)
        if (kAircraftTypes[i].code == code) return kAircraftTypes[i + 1].code;
    return kAircraftTypes[0].code;
}

char next_callsign_character(char character) {
    if (character == kCallsignBlank) return '-';
    if (character == '-') return 'A';
    if (character >= 'A' && character < 'Z') return static_cast<char>(character + 1);
    if (character == 'Z') return '0';
    if (character >= '0' && character < '9') return static_cast<char>(character + 1);
    return kCallsignBlank;
}

bool callsign_press_clears(const char* text, int cursor) {
    return cursor == 0 && text[0] == kCallsignBlank;
}

char next_hex_character(char character) {
    if (character == kCallsignBlank) return '0';
    if (character >= '0' && character < '9') return static_cast<char>(character + 1);
    if (character == '9') return 'A';
    if (character >= 'A' && character < 'F') return static_cast<char>(character + 1);
    return kCallsignBlank;
}

uint32_t hex_typed(const char* edited) {
    uint32_t address = 0;
    for (int i = 0; i < kAircraftAddressCharacters; i++) {
        const char digit = edited[i];
        uint32_t nibble = 0;
        if (digit >= '0' && digit <= '9')
            nibble = static_cast<uint32_t>(digit - '0');
        else if (digit >= 'A' && digit <= 'F')
            nibble = static_cast<uint32_t>(digit - 'A' + 10);
        else
            return kAircraftAddressUnset;
        address = (address << 4) | nibble;
    }
    return address;
}

int callsign_stored(char* out, const char* edited) {
    int written = 0;
    while (written < kCallsignCharacters && edited[written] != 0) {
        out[written] = edited[written];
        written++;
    }
    while (written > 0 && out[written - 1] == kCallsignBlank) written--;
    for (int at = written; at < static_cast<int>(kCallsignBytes); at++) out[at] = 0;
    return written;
}

int menu_row_value(char* out, MenuRow row, const MenuValues& values) {
    int written = 0;
    switch (row) {
        case MenuRow::AircraftType: {
            const char* name = aircraft_type_name(values.aircraft.aircraft_type);
            if (name[0] != 0) {
                written = format_string(out, name);
            } else {
                written = format_string(out, "CODE ");
                written += format_unsigned(out + written, values.aircraft.aircraft_type);
            }
            break;
        }
        case MenuRow::Aircraft: written = aircraft_row_value(out, values.settings.flown()); break;
        case MenuRow::Callsign: written = callsign_value(out, values.aircraft.callsign); break;
        case MenuRow::AircraftAddress:
            written = hex_value(out, values.aircraft.aircraft_address);
            break;
        case MenuRow::FlarmId: written = hex_value(out, values.aircraft.flarm_id); break;
        case MenuRow::Detected: written = detected_value(out, values.detected); break;
        case MenuRow::FlarmHeard: written = flarm_detected_value(out, values.flarm); break;
        case MenuRow::Units:
            written = format_string(
                out, values.settings.units == go::Units::Metric ? "METRIC" : "NAUTICAL");
            break;
        case MenuRow::Range:
            written = format_unsigned(out, static_cast<uint32_t>(range_value(
                                               values.settings.range_step, values.settings.units)));
            written += format_string(out + written, " ");
            written += format_string(out + written, range_unit(values.settings.units));
            break;
        case MenuRow::Plot:
            written =
                format_string(out, values.settings.plot == RadarPlot::All ? "ALL" : "TO SCALE");
            break;
        case MenuRow::Light: written = format_string(out, backlight_name(values.light)); break;
        case MenuRow::ModeS:
            written = format_string(out, values.settings.mode_s ? "ON" : "OFF");
            break;
        case MenuRow::Power:
            written = format_string(
                out, values.settings.power_switch == power::Switch::Cable ? "CABLE" : "BUTTON");
            break;
        case MenuRow::Bravo:
            written = paired(values.settings)
                          ? format_hex(out, events::bluetooth_tag(values.settings.bravo), 4)
                          : format_string(out, "NONE");
            break;
        case MenuRow::Alarm:
            written = format_string(out, alarm_name(values.settings, values.sounds));
            break;
        default: break;
    }
    out[written] = 0;
    return written;
}

Menu snapshot_menu(const MenuSnapshot& snapshot) {
    switch (snapshot.submenu) {
        case Submenu::Setup: return setup_menu();
        case Submenu::AircraftList:
            return aircraft_list_menu(snapshot.values.settings.aircraft_count);
        case Submenu::AircraftEditor:
            return aircraft_editor_menu(!snapshot.drafting &&
                                        snapshot.values.settings.aircraft_count > 1);
        case Submenu::None: break;
    }
    return menu_for(snapshot.page);
}

Keys menu_keys(const MenuSnapshot& snapshot) {
    const Menu menu = snapshot_menu(snapshot);
    const bool last = snapshot.focus_index == menu.row_count - 1;
    return {row_verb(snapshot), last ? "BACK" : "NEXT"};
}

void draw_menu(ui::Canvas& canvas, const MenuSnapshot& snapshot) {
    char title[kAircraftNameBytes];
    draw_heading(canvas, menu_heading(title, snapshot), Heading::Opened);
    const Menu menu = snapshot_menu(snapshot);
    if (snapshot.submenu == Submenu::AircraftEditor) {
        draw_aircraft_editor(canvas, snapshot, menu);
    } else if (snapshot.submenu == Submenu::AircraftList) {
        draw_aircraft_list(canvas, snapshot, menu);
    } else {
        const int first = menu_first_row(menu, snapshot.focus_index);
        char value[kMenuValueBytes];
        for (int line = 0; line < kMenuLines && first + line < menu.row_count; line++) {
            const MenuRow row = menu.rows[first + line];
            menu_row_value(value, row, snapshot.values);
            menu_row_text(canvas, line, menu_row_label(row), value,
                          first + line == snapshot.focus_index);
        }
    }
    draw_keys(canvas, menu_keys(snapshot));
}

const char* field_button_verb(const CallsignSnapshot& snapshot) {
    if (snapshot.clears) return kFieldEraseVerb;
    return snapshot.cursor + 1 >= text_cells(snapshot.text) ? kFieldSaveVerb : kFieldNextVerb;
}

void draw_callsign(ui::Canvas& canvas, const CallsignSnapshot& snapshot) {
    draw_heading(canvas, snapshot.title, Heading::Opened);

    const int text_x = field_text_x(text_cells(snapshot.text));
    canvas.draw_text(text_x, kCallsignTextY, snapshot.text, true, kCallsignScale);
    const int at = text_x + snapshot.cursor * kCallsignCellWidth;
    canvas.rectangle(at, kCallsignCursorY, 5 * kCallsignScale, kCallsignCursorHeight, true, true);

    if (snapshot.taken_by[0] != 0)
        draw_taken(canvas, snapshot.taken_by);
    else if (snapshot.heard)
        draw_heard(canvas, *snapshot.heard, snapshot.heard_text, snapshot.refused);
    draw_keys(canvas, {field_button_verb(snapshot), kFieldChangeVerb});
}

void draw_clear(ui::Canvas& canvas, const ClearSnapshot& snapshot) {
    draw_heading(canvas, snapshot.title, Heading::Opened);
    constexpr int kMostLines = 3;
    BodyLine body[kMostLines + 2] = {{snapshot.text, snapshot.text_scale}, {""}};
    int count = 2;
    for (int i = 0; i < snapshot.line_count && i < kMostLines; i++)
        body[count++] = {snapshot.lines[i]};
    draw_question_body(canvas, Heading::Opened, snapshot.seconds_left, body, count);
    draw_keys(canvas, {snapshot.verb, kFieldKeepVerb});
}

}

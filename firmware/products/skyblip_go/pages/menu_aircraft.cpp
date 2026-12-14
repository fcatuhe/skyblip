#include <optional>

#include "core/util/format.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/pages/menu.h"

namespace skyblip::go {

int aircraft_row_label(char* out, const Aircraft& aircraft, bool in_use) {
    int written = format_string(out, in_use ? kInUseMark : " ");
    out[written++] = ' ';
    written += aircraft_name(out + written, aircraft);
    return written;
}

Settings offer_view(const Settings& settings, bool drafting) {
    Settings view = settings;
    if (drafting) (void)add_aircraft(view, Aircraft{}, true);
    return view;
}

NoticeOffer heard_offer(MenuRow row, const MenuValues& values, bool drafting) {
    const Settings view = offer_view(values.settings, drafting);
    if (row == MenuRow::Detected) return transponder_offer(view, values.detected);
    const bool heard = values.detected.state == Detection::Heard;
    return flarm_offer(view, values.flarm,
                       heard ? std::optional<uint32_t>(values.detected.address) : std::nullopt);
}

void draw_aircraft_list(ui::Canvas& canvas, const MenuSnapshot& snapshot, const Menu& menu) {
    const Settings& settings = snapshot.values.settings;
    const int first = menu_first_row(menu, snapshot.focus_index);
    char label[kAircraftNameBytes + 2];
    for (int line = 0; line < kMenuLines && first + line < menu.row_count; line++) {
        const int index = first + line;
        if (menu.rows[index] == MenuRow::NewAircraft) {
            int written = format_string(label, "  ");
            written += format_string(label + written, kNewAircraftRow);
            label[written] = 0;
        } else {
            aircraft_row_label(label, settings.aircraft[index], index == settings.in_use());
        }
        menu_row_text(canvas, line, label, "", index == snapshot.focus_index);
    }
}

void draw_aircraft_editor(ui::Canvas& canvas, const MenuSnapshot& snapshot, const Menu& menu) {
    const MenuValues& values = snapshot.values;
    const int first = editor_first_row(menu, snapshot.focus_index);
    char replaces[kMenuValueBytes] = {0};
    const NoticeOffer offer = heard_offer(snapshot.focus, values, snapshot.drafting);
    if (offer.verb == NoticeVerb::Replace) {
        const int written = format_string(replaces, kReplacesWord);
        aircraft_name(replaces + written, values.settings.aircraft[offer.index], kReplacedCells);
    }
    char value[kMenuValueBytes];
    int line = 0;
    for (int index = first; index < menu.row_count; index++) {
        const MenuRow row = menu.rows[index];
        const int lines = editor_row_lines(row, snapshot.focus);
        if (line + lines > kMenuLines) break;
        const bool focused = index == snapshot.focus_index;
        if (lines > 1 && row == MenuRow::Detected) {
            draw_detected(canvas, values.detected, values.aircraft, line, replaces);
        } else if (lines > 1) {
            draw_flarm_detected(canvas, values.flarm, values.aircraft, line, replaces);
        } else {
            menu_row_value(value, row, values);
            menu_row_text(canvas, line, menu_row_label(row), value, focused);
        }
        line += lines;
    }
}

}

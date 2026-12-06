#include "products/skyblip_go/pages/aircraft.h"

#include <cstring>

#include "core/util/format.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/menu.h"

namespace skyblip::go {

namespace {

constexpr int kStateInset = 4;
constexpr int kDetailInset = 22;
constexpr int kDetailRows = 3;
constexpr int kLabelBytes = 24;

const char* state_text(Detection state) {
    switch (state) {
        case Detection::Unpaired: return "NOT PAIRED";
        case Detection::NotConnected: return "NOT CONNECTED";
        case Detection::Airborne: return "IN FLIGHT";
        case Detection::NoFix: return "NO FIX";
        case Detection::Listening: return "NOT HEARD";
        case Detection::Heard: break;
    }
    return "";
}

const char* detail_text(Detection state) {
    switch (state) {
        case Detection::Unpaired: return "PAIR A BRAVO FIRST";
        case Detection::Airborne:
        case Detection::NoFix: return "BRAVO FINDS IT ON THE GROUND";
        case Detection::Listening: return "SET THE TRANSPONDER TO ALT";
        case Detection::NotConnected:
        case Detection::Heard: break;
    }
    return "";
}

bool named_type(uint8_t code) { return code != 0 && named_aircraft_type(code); }

const char* name_of(const Detected& detected, char* address) {
    address[format_hex(address, detected.address, kAircraftAddressCharacters)] = 0;
    return detected.callsign[0] != 0 ? detected.callsign : address;
}

void heard_label(char* out, const Detected& detected) {
    int written = format_string(out, "ADS-B ");
    written += format_hex(out + written, detected.address, kAircraftAddressCharacters);
    out[written] = 0;
}

const char* flarm_state_text(FlarmDetection state) {
    switch (state) {
        case FlarmDetection::Airborne: return "IN FLIGHT";
        case FlarmDetection::NoFix: return "NO FIX";
        case FlarmDetection::Listening: return "NOT HEARD";
        case FlarmDetection::Icao: return "ICAO ADDRESS";
        case FlarmDetection::Other: return "NO FLARM ID";
        case FlarmDetection::Heard: break;
    }
    return "";
}

const char* flarm_detail_text(FlarmDetection state) {
    switch (state) {
        case FlarmDetection::Airborne:
        case FlarmDetection::NoFix: return "THE GO FINDS IT ON THE GROUND";
        case FlarmDetection::Listening: return "START THE FLARM";
        case FlarmDetection::Icao: return "USE THE ADS-B ROW";
        case FlarmDetection::Other: return "THE GO CANNOT HIDE IT";
        case FlarmDetection::Heard: break;
    }
    return "";
}

void wrapped(ui::Canvas& canvas, int y, const char* text, bool ink) {
    char line[kFrameColumns + 1];
    int at = 0;
    for (int row = 0; row < kDetailRows; row++) {
        at = take_line(text, at, line, kFrameColumns);
        if (line[0] == 0) return;
        canvas.draw_text(kMenuLeftX, y + row * line_pitch(kMenuScale), line, ink, kMenuScale);
    }
}

}

bool adopt(const Detected& detected, Aircraft& aircraft) {
    if (detected.state != Detection::Heard) return false;
    Aircraft next = aircraft;
    next.aircraft_address = detected.address;
    if (detected.callsign[0] != 0)
        callsign_stored(next.callsign, detected.callsign);
    else if (detected.address != aircraft.aircraft_address)
        std::memset(next.callsign, 0, sizeof(next.callsign));
    if (named_type(detected.aircraft_type)) next.aircraft_type = detected.aircraft_type;
    if (next == aircraft || validate(next) != Status::Ok) return false;
    aircraft = next;
    return true;
}

bool matches(const Detected& detected, const Aircraft& aircraft) {
    Aircraft copy = aircraft;
    return detected.state == Detection::Heard && !adopt(detected, copy);
}

Aircraft heard_aircraft(const Detected& detected) {
    Aircraft aircraft{};
    (void)adopt(detected, aircraft);
    return aircraft;
}

bool same_aircraft(const Detected& a, const Detected& b) {
    return a.state == b.state && a.address == b.address &&
           std::strcmp(a.callsign, b.callsign) == 0 && a.aircraft_type == b.aircraft_type;
}

namespace {
void focus_block(ui::Canvas& canvas, int top) {
    canvas.rounded_rectangle(2, top, kGlassWidth - 4, kDetectedLines * kMenuRowHeight - 1,
                             kMenuBarRadius, true, true);
}
}

void draw_detected(ui::Canvas& canvas, const Detected& detected, const Aircraft& aircraft, int line,
                   const char* replaces) {
    const int top = menu_line_top(line);
    focus_block(canvas, top);
    const bool ink = false;
    if (detected.state != Detection::Heard) {
        canvas.draw_text(kMenuLeftX, top + kStateInset, state_text(detected.state), ink,
                         kMenuScale);
        wrapped(canvas, top + kDetailInset, detail_text(detected.state), ink);
        return;
    }
    const char* type = replaces[0] != 0              ? replaces
                       : matches(detected, aircraft) ? "SAME"
                       : named_type(detected.aircraft_type)
                           ? aircraft_type_name(detected.aircraft_type)
                           : "";
    canvas.draw_text(kMenuLeftX, top + kDetectedTypeInset, type, ink, kMenuScale);
    char address[kAircraftAddressCharacters + 1];
    canvas.draw_text(kMenuLeftX, top + kDetectedNameInset, name_of(detected, address), ink,
                     kCallsignScale);
    char label[kLabelBytes];
    heard_label(label, detected);
    canvas.draw_text(kMenuLeftX, top + kDetectedAddressInset, label, ink, kMenuScale);
}

bool adopt_flarm(const FlarmDetected& detected, Aircraft& aircraft) {
    if (detected.state != FlarmDetection::Heard || detected.id == aircraft.flarm_id) return false;
    Aircraft next = aircraft;
    next.flarm_id = detected.id;
    if (validate(next) != Status::Ok) return false;
    aircraft = next;
    return true;
}

bool flarm_matches(const FlarmDetected& detected, const Aircraft& aircraft) {
    return detected.state == FlarmDetection::Heard && detected.id == aircraft.flarm_id;
}

bool same_flarm(const FlarmDetected& a, const FlarmDetected& b) {
    return a.state == b.state && a.id == b.id;
}

void draw_flarm_detected(ui::Canvas& canvas, const FlarmDetected& detected,
                         const Aircraft& aircraft, int line, const char* replaces) {
    const int top = menu_line_top(line);
    focus_block(canvas, top);
    const bool ink = false;
    if (detected.state != FlarmDetection::Heard) {
        canvas.draw_text(kMenuLeftX, top + kStateInset, flarm_state_text(detected.state), ink,
                         kMenuScale);
        wrapped(canvas, top + kDetailInset, flarm_detail_text(detected.state), ink);
        return;
    }
    const char* top_line = replaces[0] != 0                    ? replaces
                           : flarm_matches(detected, aircraft) ? "SAME"
                                                               : kFlarmIdLabel;
    canvas.draw_text(kMenuLeftX, top + kDetectedTypeInset, top_line, ink, kMenuScale);
    char id[kAircraftAddressCharacters + 1];
    id[format_hex(id, detected.id, kAircraftAddressCharacters)] = 0;
    canvas.draw_text(kMenuLeftX, top + kDetectedNameInset, id, ink, kCallsignScale);
}

int detected_value(char* out, const Detected& detected) {
    int written = 0;
    switch (detected.state) {
        case Detection::Unpaired: written = format_string(out, "UNPAIRED"); break;
        case Detection::NotConnected: written = format_string(out, "NO LINK"); break;
        case Detection::Airborne: written = format_string(out, "IN FLIGHT"); break;
        case Detection::NoFix: written = format_string(out, "NO FIX"); break;
        case Detection::Listening: written = format_string(out, "NOT HEARD"); break;
        case Detection::Heard: {
            char address[kAircraftAddressCharacters + 1];
            written = format_string(out, name_of(detected, address));
            break;
        }
    }
    out[written] = 0;
    return written;
}

int flarm_detected_value(char* out, const FlarmDetected& detected) {
    int written = 0;
    switch (detected.state) {
        case FlarmDetection::Airborne: written = format_string(out, "IN FLIGHT"); break;
        case FlarmDetection::NoFix: written = format_string(out, "NO FIX"); break;
        case FlarmDetection::Listening: written = format_string(out, "NOT HEARD"); break;
        case FlarmDetection::Icao: written = format_string(out, "ICAO"); break;
        case FlarmDetection::Other: written = format_string(out, "NO ID"); break;
        case FlarmDetection::Heard:
            written = format_hex(out, detected.id, kAircraftAddressCharacters);
            break;
    }
    out[written] = 0;
    return written;
}

const char* notice_verb_word(NoticeVerb verb) {
    switch (verb) {
        case NoticeVerb::Use: return "USE";
        case NoticeVerb::Set: return "SET";
        case NoticeVerb::Add: return "ADD";
        case NoticeVerb::Replace: return "REPLACE";
        case NoticeVerb::None: break;
    }
    return "";
}

NoticeShown notice_shown(const Settings& settings, const NoticeOffer& offer) {
    NoticeShown shown;
    shown.verb = offer.verb;
    if (offer.verb == NoticeVerb::Replace)
        aircraft_name(shown.replaced, settings.aircraft[offer.index]);
    return shown;
}

namespace {

NoticeOffer add_or_replace(const Settings& settings) {
    if (aircraft_full(settings)) return {NoticeVerb::Replace, used_longest_ago(settings)};
    return {NoticeVerb::Add, -1};
}

bool callsign_fits(const Aircraft& flown, const Detected& detected) {
    if (flown.callsign[0] == 0) return true;
    char heard[kCallsignBytes];
    callsign_stored(heard, detected.callsign);
    return std::strncmp(heard, flown.callsign, kCallsignBytes) == 0;
}

bool take(Settings& settings, const NoticeOffer& offer, const Aircraft& heard) {
    Settings next = settings;
    switch (offer.verb) {
        case NoticeVerb::Use: use_aircraft(next, offer.index); break;
        case NoticeVerb::Add:
            if (add_aircraft(next, heard, true) != Status::Ok) return false;
            break;
        case NoticeVerb::Replace:
            if (replace_aircraft(next, heard) != Status::Ok) return false;
            break;
        case NoticeVerb::Set:
        case NoticeVerb::None: return false;
    }
    if (validate(next) != Status::Ok) return false;
    settings = next;
    return true;
}

void replaced_lines(BodyLine* body, int& count, const NoticeOffer& offer, const Settings& settings,
                    char* name) {
    if (offer.verb != NoticeVerb::Replace) return;
    aircraft_name(name, settings.aircraft[offer.index]);
    body[count++] = {kReplacesText};
    body[count++] = {name};
}

}

NoticeOffer transponder_offer(const Settings& settings, const Detected& detected) {
    const Aircraft& flown = settings.flown();
    if (detected.state != Detection::Heard || detected.address == flown.aircraft_address) return {};
    const int stored = aircraft_with_address(settings, detected.address);
    if (stored >= 0) return {NoticeVerb::Use, stored};
    if (flown.aircraft_address == kAircraftAddressUnset && callsign_fits(flown, detected))
        return {NoticeVerb::Set, settings.in_use()};
    return add_or_replace(settings);
}

NoticeOffer flarm_offer(const Settings& settings, const FlarmDetected& detected,
                        std::optional<uint32_t> transponder_heard) {
    const Aircraft& flown = settings.flown();
    if (detected.state != FlarmDetection::Heard || detected.id == flown.flarm_id) return {};
    const bool flown_unset = flown.flarm_id == kFlarmIdUnset;
    if (transponder_heard) {
        const bool aboard_flown = *transponder_heard == flown.aircraft_address;
        return aboard_flown && flown_unset ? NoticeOffer{NoticeVerb::Set, settings.in_use()}
                                           : NoticeOffer{};
    }
    const int sharing = aircraft_count_with_flarm(settings, detected.id);
    if (sharing == 1) return {NoticeVerb::Use, aircraft_with_flarm(settings, detected.id)};
    if (flown_unset) return {NoticeVerb::Set, settings.in_use()};
    if (sharing > 1) return {};
    return add_or_replace(settings);
}

bool take_transponder_offer(Settings& settings, const NoticeOffer& offer,
                            const Detected& detected) {
    if (offer.verb != NoticeVerb::Set) return take(settings, offer, heard_aircraft(detected));
    Settings next = settings;
    if (!adopt(detected, next.flown()) || validate(next) != Status::Ok) return false;
    settings = next;
    return true;
}

bool take_flarm_offer(Settings& settings, const NoticeOffer& offer, const FlarmDetected& detected) {
    Aircraft heard{};
    heard.flarm_id = detected.id;
    if (offer.verb != NoticeVerb::Set) return take(settings, offer, heard);
    Settings next = settings;
    if (!adopt_flarm(detected, next.flown()) || validate(next) != Status::Ok) return false;
    settings = next;
    return true;
}

void draw_aircraft_notice(ui::Canvas& canvas, const Detected& detected, const NoticeOffer& offer,
                          const Settings& settings, uint32_t seconds_left) {
    draw_heading(canvas, kAircraftNoticeTitle, Heading::Interrupt);
    char address[kAircraftAddressCharacters + 1];
    char label[kLabelBytes];
    char replaced[kAircraftNameBytes];
    heard_label(label, detected);
    BodyLine body[5];
    int count = 0;
    if (named_type(detected.aircraft_type) && offer.verb != NoticeVerb::Replace)
        body[count++] = {aircraft_type_name(detected.aircraft_type)};
    body[count++] = {name_of(detected, address), kCallsignScale};
    body[count++] = {label};
    replaced_lines(body, count, offer, settings, replaced);
    draw_question_body(canvas, Heading::Interrupt, seconds_left, body, count);
    draw_keys(canvas, {notice_verb_word(offer.verb), "CLOSE"});
}

void draw_flarm_notice(ui::Canvas& canvas, const FlarmDetected& detected, const NoticeOffer& offer,
                       const Settings& settings, uint32_t seconds_left) {
    draw_heading(canvas, kFlarmNoticeTitle, Heading::Interrupt);
    char id[kAircraftAddressCharacters + 1];
    char replaced[kAircraftNameBytes];
    id[format_hex(id, detected.id, kAircraftAddressCharacters)] = 0;
    BodyLine body[4] = {{kFlarmIdLabel}, {id, kCallsignScale}};
    int count = 2;
    replaced_lines(body, count, offer, settings, replaced);
    draw_question_body(canvas, Heading::Interrupt, seconds_left, body, count);
    draw_keys(canvas, {notice_verb_word(offer.verb), "CLOSE"});
}

}

#include "core/util/format.h"
#include "products/skyblip_go/aircraft_list.h"
#include "products/skyblip_go/pages/confirm.h"
#include "products/skyblip_go/pages/menu.h"

namespace skyblip::go {

namespace {
uint32_t stored_hex(MenuRow field, const Aircraft& aircraft) {
    return field == MenuRow::FlarmId ? aircraft.flarm_id : aircraft.aircraft_address;
}
}

void MenuEditor::enter(Page page, uint32_t now_ms) {
    page_ = page;
    focus_ = 0;
    submenu_ = Submenu::None;
    drafting_ = false;
    idle_since_ms_ = now_ms;
    active_ = menu_for(page).row_count > 0;
    pending_ = Pending::None;
    close_field();
}

void MenuEditor::leave() {
    focus_ = 0;
    submenu_ = Submenu::None;
    drafting_ = false;
    active_ = false;
    pending_ = Pending::None;
    close_field();
}

void MenuEditor::close_field() {
    editing_ = false;
    clearing_ = false;
    refusal_ = Refusal::None;
    cursor_ = 0;
}

Menu MenuEditor::menu(const Settings& settings) const {
    switch (submenu_) {
        case Submenu::Setup: return setup_menu();
        case Submenu::AircraftList: return aircraft_list_menu(settings.aircraft_count);
        case Submenu::AircraftEditor:
            return aircraft_editor_menu(!drafting_ && settings.aircraft_count > 1);
        case Submenu::None: break;
    }
    return menu_for(page_);
}

MenuRow MenuEditor::focus(const Settings& settings) const {
    const Menu menu = this->menu(settings);
    if (focus_ < 0 || focus_ >= menu.row_count) return MenuRow::kCount;
    return menu.rows[focus_];
}

Aircraft MenuEditor::edited(const Settings& settings) const {
    return drafting_ ? draft_ : settings.flown();
}

void MenuEditor::button(uint32_t now_ms) {
    if (!active_) return;
    idle_since_ms_ = now_ms;
    pending_ = Pending::Act;
}

void MenuEditor::pad(uint32_t now_ms) {
    if (!active_) return;
    idle_since_ms_ = now_ms;
    pending_ = Pending::Advance;
}

MenuAction MenuEditor::tick(uint32_t now_ms, const MenuValues& current, MenuValues& next) {
    if (!active_) return MenuAction::None;
    if (pinned() && aircraft_revision(current.settings) != pinned_revision_)
        return unpin(current.settings);
    const bool opened = pinned();
    const MenuAction action = handle(now_ms, current, next);
    if (pinned())
        pinned_revision_ = aircraft_revision(
            opened && action == MenuAction::Changed ? next.settings : current.settings);
    return action;
}

MenuAction MenuEditor::unpin(const Settings& settings) {
    close_field();
    pending_ = Pending::None;
    drafting_ = false;
    open(Submenu::AircraftList, settings.in_use());
    pinned_revision_ = aircraft_revision(settings);
    return MenuAction::Moved;
}

MenuAction MenuEditor::handle(uint32_t now_ms, const MenuValues& current, MenuValues& next) {
    const Pending pending = pending_;
    pending_ = Pending::None;
    if (pending == Pending::Act) {
        if (clearing_) return confirm_clear(current, next);
        return editing_ ? step(current, next) : act(current, next);
    }
    if (pending == Pending::Advance) {
        if (clearing_) return keep();
        return editing_ ? roll() : advance(current.settings);
    }
    if (clearing_ && now_ms - idle_since_ms_ >= kAskCeilingMs) return keep();
    if (now_ms - idle_since_ms_ >= kIdleReturnHoldMs) {
        leave();
        return MenuAction::Leave;
    }
    return MenuAction::None;
}

uint32_t MenuEditor::clear_seconds_left(uint32_t now_ms) const {
    return seconds_left(idle_since_ms_, now_ms, kAskCeilingMs);
}

MenuAction MenuEditor::advance(const Settings& settings) {
    if (focus_ + 1 < menu(settings).row_count) {
        focus_++;
        return MenuAction::Moved;
    }
    if (submenu_ != Submenu::None) {
        back_to_settings();
        return MenuAction::Moved;
    }
    leave();
    return MenuAction::Leave;
}

void MenuEditor::open(Submenu submenu, int focus) {
    submenu_ = submenu;
    focus_ = focus;
}

void MenuEditor::back_to_settings() {
    const MenuRow opener = submenu_ == Submenu::Setup ? MenuRow::Setup : MenuRow::Aircraft;
    submenu_ = Submenu::None;
    drafting_ = false;
    focus_ = menu_row_index(menu_for(page_), opener);
}

MenuAction MenuEditor::use(const MenuValues& current, MenuValues& next, int index) {
    next = current;
    use_aircraft(next.settings, index);
    leave();
    return MenuAction::Use;
}

MenuAction MenuEditor::commit(const MenuValues& current, MenuValues& next,
                              const Aircraft& aircraft) {
    next = current;
    const Status placed = drafting_ ? add_aircraft(next.settings, aircraft, true) : Status::Ok;
    if (!drafting_) next.settings.flown() = aircraft;
    if (placed != Status::Ok || go::validate(next.settings) != Status::Ok) {
        next = current;
        return MenuAction::None;
    }
    drafting_ = false;
    return MenuAction::Changed;
}

MenuAction MenuEditor::open_listed(const MenuValues& current, MenuValues& next) {
    if (focus_ != current.settings.in_use()) return use(current, next, focus_);
    drafting_ = false;
    open(Submenu::AircraftEditor, 0);
    return MenuAction::Moved;
}

MenuAction MenuEditor::take_heard(MenuRow row, const MenuValues& current, MenuValues& next) {
    if (row == MenuRow::Detected && current.detected.state == Detection::Unpaired) {
        opening_ = Page::Bravo;
        leave();
        return MenuAction::Open;
    }
    const NoticeOffer offer = heard_offer(row, current, drafting_);
    if (offer.verb == NoticeVerb::None) return MenuAction::None;
    if (offer.verb == NoticeVerb::Use) return use(current, next, offer.index);
    next = current;
    next.settings = offer_view(current.settings, drafting_);
    const bool taken = row == MenuRow::Detected
                           ? take_transponder_offer(next.settings, offer, current.detected)
                           : take_flarm_offer(next.settings, offer, current.flarm);
    if (!taken) {
        next = current;
        return MenuAction::None;
    }
    drafting_ = false;
    if (offer.verb == NoticeVerb::Set) {
        back_to_settings();
        return MenuAction::Changed;
    }
    leave();
    return MenuAction::Use;
}

void MenuEditor::edit(MenuRow field, const Aircraft& aircraft) {
    field_ = field;
    editing_ = true;
    clearing_ = false;
    refusal_ = Refusal::None;
    cursor_ = 0;
    int written = 0;
    if (hex_field(field)) {
        const uint32_t stored = stored_hex(field, aircraft);
        if (stored != kAircraftAddressUnset)
            written = format_hex(text_, stored, kAircraftAddressCharacters);
    } else {
        while (written < kCallsignCharacters && aircraft.callsign[written] != 0) {
            text_[written] = aircraft.callsign[written];
            written++;
        }
    }
    while (written < characters()) text_[written++] = kCallsignBlank;
    text_[characters()] = 0;
}

int MenuEditor::characters() const {
    return hex_field(field_) ? kAircraftAddressCharacters : kCallsignCharacters;
}

MenuAction MenuEditor::roll() {
    refusal_ = Refusal::None;
    text_[cursor_] = hex_field(field_) ? next_hex_character(text_[cursor_])
                                       : next_callsign_character(text_[cursor_]);
    return MenuAction::Moved;
}

MenuAction MenuEditor::step(const MenuValues& current, MenuValues& next) {
    if (callsign_press_clears(text_, cursor_)) return clear(current, next);
    if (cursor_ + 1 < characters()) {
        cursor_++;
        return MenuAction::Moved;
    }
    return store(current, next);
}

MenuAction MenuEditor::refuse(Refusal refusal, const Aircraft* holder) {
    refusal_ = refusal;
    cursor_ = 0;
    if (holder != nullptr) aircraft_name(name_, *holder);
    return MenuAction::Moved;
}

MenuAction MenuEditor::store(const MenuValues& current, MenuValues& next) {
    Aircraft aircraft = edited(current.settings);
    bool typed = true;
    if (field_ == MenuRow::AircraftAddress) {
        aircraft.aircraft_address = hex_typed(text_);
        typed = aircraft.aircraft_address != kAircraftAddressUnset;
        if (contradicts(aircraft.aircraft_address, current.own_transponder))
            return refuse(Refusal::Heard);
        const int holder = aircraft_with_address(current.settings, aircraft.aircraft_address);
        if (holder >= 0 && (drafting_ || holder != current.settings.in_use()))
            return refuse(Refusal::Taken, &current.settings.aircraft[holder]);
    } else if (field_ == MenuRow::FlarmId) {
        aircraft.flarm_id = hex_typed(text_);
        typed = aircraft.flarm_id != kFlarmIdUnset;
        if (contradicts_flarm(aircraft.flarm_id, current.own_flarm)) return refuse(Refusal::Heard);
    } else {
        callsign_stored(aircraft.callsign, text_);
    }
    close_field();
    if (!typed || go::validate(aircraft) != Status::Ok) {
        next = current;
        return MenuAction::Moved;
    }
    const MenuAction committed = commit(current, next, aircraft);
    return committed == MenuAction::None ? MenuAction::Moved : committed;
}

MenuAction MenuEditor::clear(const MenuValues& current, MenuValues& next) {
    const Aircraft aircraft = edited(current.settings);
    if (hex_field(field_)) {
        const uint32_t stored = stored_hex(field_, aircraft);
        if (stored == kAircraftAddressUnset) {
            close_field();
            return MenuAction::Moved;
        }
        format_hex(text_, stored, kAircraftAddressCharacters);
        text_[kAircraftAddressCharacters] = 0;
        clearing_ = true;
        return MenuAction::Moved;
    }
    close_field();
    if (aircraft.callsign[0] == 0) return MenuAction::Moved;
    Aircraft cleared = aircraft;
    callsign_stored(cleared.callsign, "");
    return commit(current, next, cleared);
}

MenuAction MenuEditor::confirm_clear(const MenuValues& current, MenuValues& next) {
    const MenuRow field = field_;
    close_field();
    if (field == MenuRow::Delete) return delete_flown(current, next);
    Aircraft aircraft = edited(current.settings);
    if (field == MenuRow::FlarmId)
        aircraft.flarm_id = kFlarmIdUnset;
    else
        aircraft.aircraft_address = kAircraftAddressUnset;
    return commit(current, next, aircraft);
}

MenuAction MenuEditor::delete_flown(const MenuValues& current, MenuValues& next) {
    next = current;
    if (drafting_ || delete_aircraft(next.settings, current.settings.in_use()) != Status::Ok) {
        next = current;
        return MenuAction::Moved;
    }
    open(Submenu::AircraftList, next.settings.in_use());
    return MenuAction::Changed;
}

MenuAction MenuEditor::keep() {
    close_field();
    return MenuAction::Moved;
}

MenuAction MenuEditor::act(const MenuValues& current, MenuValues& next) {
    next = current;
    const MenuRow row = focus(current.settings);
    if (opens_a_page(row)) {
        opening_ = page_behind(row);
        leave();
        return MenuAction::Open;
    }
    switch (row) {
        case MenuRow::Light:
            next.light = ports::next_backlight(current.light);
            return MenuAction::Light;
        case MenuRow::Aircraft: open(Submenu::AircraftList, 0); return MenuAction::Moved;
        case MenuRow::Setup: open(Submenu::Setup, 0); return MenuAction::Moved;
        case MenuRow::ListedAircraft: return open_listed(current, next);
        case MenuRow::NewAircraft:
            drafting_ = true;
            draft_ = Aircraft{};
            open(Submenu::AircraftEditor, 0);
            return MenuAction::Moved;
        case MenuRow::Detected:
        case MenuRow::FlarmHeard: return take_heard(row, current, next);
        case MenuRow::Callsign:
        case MenuRow::AircraftAddress:
        case MenuRow::FlarmId: edit(row, edited(current.settings)); return MenuAction::Moved;
        case MenuRow::Delete:
            field_ = MenuRow::Delete;
            aircraft_name(name_, current.settings.flown());
            clearing_ = true;
            return MenuAction::Moved;
        case MenuRow::AircraftType: {
            Aircraft aircraft = edited(current.settings);
            aircraft.aircraft_type = next_aircraft_type(aircraft.aircraft_type);
            return commit(current, next, aircraft);
        }
        case MenuRow::Units:
            next.settings.units = current.settings.units == go::Units::Metric ? go::Units::Nautical
                                                                              : go::Units::Metric;
            break;
        case MenuRow::Range:
            next.settings.range_step =
                static_cast<uint8_t>(next_range_step(current.settings.range_step));
            break;
        case MenuRow::Plot: next.settings.plot = next_radar_plot(current.settings.plot); break;
        case MenuRow::ModeS: next.settings.mode_s = !current.settings.mode_s; break;
        case MenuRow::Power:
            next.settings.power_switch = current.settings.power_switch == power::Switch::Cable
                                             ? power::Switch::Button
                                             : power::Switch::Cable;
            break;
        case MenuRow::Alarm:
            next.settings.alarm =
                next_alarm(current.settings.alarm, alarm_sounds(current.settings, current.sounds));
            break;
        default: leave(); return MenuAction::Leave;
    }

    if (go::validate(next.settings) != Status::Ok) {
        next = current;
        return MenuAction::None;
    }
    return MenuAction::Changed;
}

}

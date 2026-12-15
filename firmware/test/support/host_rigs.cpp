#include "test/support/bravo_rig.h"
#include "test/support/product_rig.h"

namespace skyblip {

go::Glass Rig::self_test_page() const {
    go::Glass page{};
    go::draw_self_test(page, product.self_test());
    return page;
}

Status Rig::setup() {
    const Status status = product.setup();
    if (barometer_by_hand_) platform.barometer().fitted = false;
    return status;
}

void Rig::pass(uint32_t at_ms) {
    if (receiver_live_) platform.chips().gnss.tick(at_ms);
    product.run_pass(at_ms);
}

bool Rig::bring_receiver_up() {
    models::L76k& chip = platform.chips().gnss;
    platform.retune_gnss_port(true);
    chip.fix_valid = false;
    receiver_live_ = true;
    for (int step = 0; step < 400 && !product.board().gnss().holds_rate(); step++) {
        platform.clock().set_milliseconds(now_ms);
        pass(now_ms);
        if (world) world(now_ms);
        now_ms += 50;
    }
    now_ms = (now_ms / 1000 + 1) * 1000;
    return product.board().gnss().holds_rate();
}

void Rig::run(uint32_t from_ms, uint32_t to_ms, uint32_t step_ms) {
    for (uint32_t at_ms = from_ms; at_ms <= to_ms; at_ms += step_ms) {
        platform.clock().set_milliseconds(at_ms);
        pass(at_ms);
        if (world) world(at_ms);
    }
}

void Rig::run_for(uint32_t span_ms, uint32_t step_ms) {
    run(now_ms, now_ms + span_ms, step_ms);
    now_ms += span_ms;
}

void Rig::sleep_again(uint32_t step_ms) {
    for (uint32_t at_ms = 0; at_ms <= 20000; at_ms += step_ms) {
        platform.clock().set_milliseconds(at_ms);
        if (product.park_refusal(at_ms)) return;
    }
}

void Rig::push_fix(int32_t altitude_m, uint32_t updates) {
    gnss::GnssSolution solution{};
    solution.fix_valid = true;
    solution.speed_valid = true;
    solution.track_valid = true;
    solution.altitude_hae_mm = altitude_m * 1000;
    solution.vdop_e2 = 150;
    solution.sentences = updates;
    product.bus().gnss.push(solution);
}

void Rig::push_2d_fix(int32_t altitude_m, uint32_t updates) {
    gnss::GnssSolution solution{};
    solution.fix_valid = true;
    solution.speed_valid = true;
    solution.track_valid = true;
    solution.fix_mode = gnss::kFixMode2D;
    solution.altitude_hae_mm = altitude_m * 1000;
    solution.sentences = updates;
    product.bus().gnss.push(solution);
}

void Rig::push_timed_fix(int32_t speed_mm_s, int32_t altitude_msl_m) {
    if (receiver_live_) {
        fly_receiver(speed_mm_s, altitude_msl_m);
        return;
    }
    product.bus().gnss.push(timed_fix({.utc_offset_s = utc_offset_s,
                                       .sentences = ++fix_updates,
                                       .latitude_1e7 = flown_latitude_1e7(),
                                       .altitude_msl_mm = altitude_msl_m * 1000,
                                       .speed_mm_s = speed_mm_s,
                                       .track_cdeg = 9000}));
}

int32_t Rig::flown_latitude_1e7() const {
    return kFixLatitude1e7 + static_cast<int32_t>(utc_offset_s) * 3000;
}

void Rig::fly_receiver(int32_t speed_mm_s, int32_t altitude_msl_m) {
    models::L76k& chip = platform.chips().gnss;
    chip.fix_valid = true;
    chip.latitude_1e7 = flown_latitude_1e7();
    chip.longitude_1e7 = kFixLongitude1e7;
    chip.geoid_separation_m = gnss::kDefaultGeoidSeparationMm / 1000;
    chip.altitude_m = altitude_msl_m + chip.geoid_separation_m;
    chip.speed_mm_s = speed_mm_s;
    chip.track_deg = 90;
    chip.date = "020826";
    chip.utc_seconds_of_day = (kBaseUtcS + utc_offset_s) % 86400;
    ++fix_updates;
}

void Rig::second(uint32_t& clock_ms, int32_t speed_mm_s, int32_t altitude_msl_m) {
    push_timed_fix(speed_mm_s, altitude_msl_m);
    run(clock_ms, clock_ms + 950);
    clock_ms += 1000;
    utc_offset_s++;
}

void Rig::blind_second() {
    gnss::GnssSolution solution{};
    solution.fix_valid = false;
    solution.sentences = ++fix_updates;
    product.bus().gnss.push(solution);
    run(now_ms, now_ms + 950);
    now_ms += 1000;
    utc_offset_s++;
}

void Rig::blind_seconds(uint32_t count) {
    for (uint32_t i = 0; i < count; i++) blind_second();
}

void Rig::seconds(uint32_t& clock_ms, uint32_t count, int32_t speed_mm_s, int32_t altitude_msl_m) {
    for (uint32_t i = 0; i < count; i++) second(clock_ms, speed_mm_s, altitude_msl_m);
}

void Rig::run_span(uint32_t span_ms, uint32_t step_ms) {
    for (uint32_t stepped = 0; stepped <= span_ms; stepped += step_ms) {
        platform.clock().set_milliseconds(now_ms);
        pass(now_ms);
        now_ms += step_ms;
    }
}

void Rig::run_span_from_us(uint64_t& now_us, uint32_t span_ms, uint32_t step_ms) {
    for (uint32_t stepped = 0; stepped <= span_ms; stepped += step_ms) {
        platform.clock().set_microseconds(now_us);
        pass(platform.clock().milliseconds());
        now_us += static_cast<uint64_t>(step_ms) * 1000;
    }
}

void Rig::second_across(int32_t speed_mm_s, int32_t altitude_msl_m) {
    push_timed_fix(speed_mm_s, altitude_msl_m);
    run_span(950);
    utc_offset_s++;
}

void Rig::push_barometer(int32_t altitude_cm, uint32_t at_ms) {
    events::BarometerSample sample{};
    sample.pressure_mpa = flight::altitude_mm_to_pressure_mpa(altitude_cm * 10);
    sample.at_ms = at_ms;
    product.bus().barometer.push(sample);
}

void Rig::press(uint32_t& clock_ms) {
    platform.board_gpio().button_down = true;
    settle(clock_ms);
    platform.board_gpio().button_down = false;
    settle(clock_ms);
}

void Rig::settle(uint32_t& clock_ms) {
    for (int i = 0; i < 2; i++) {
        platform.clock().set_milliseconds(clock_ms);
        pass(clock_ms);
        if (world) world(clock_ms);
        clock_ms += 40;
    }
}

void Rig::show(uint32_t& clock_ms, go::Page page) {
    for (int i = 0; i < go::kPageCount && product.screen().page() != go::menu_owner(page); i++)
        tap(clock_ms);
    if (go::walked(page)) return;
    press(clock_ms);
    const go::MenuRow row = row_for(page);
    if (go::menu_row_index(go::setup_menu(), row) >= 0) {
        walk_to(clock_ms, go::MenuRow::Setup);
        press(clock_ms);
    }
    walk_to(clock_ms, row);
    press(clock_ms);
    run(clock_ms, clock_ms + 200);
    clock_ms += 200;
}

void Rig::walk_to(uint32_t& clock_ms, go::MenuRow row) {
    for (int i = 0; i < 2 * go::kMenuLines && product.screen().menu_focus() != row; i++)
        tap(clock_ms);
}

go::MenuRow Rig::row_for(go::Page page) {
    for (const go::Menu menu : {go::menu_for(go::menu_owner(page)), go::setup_menu()})
        for (int i = 0; i < menu.row_count; i++)
            if (go::page_behind(menu.rows[i]) == page) return menu.rows[i];
    return go::MenuRow::kCount;
}

void Rig::touch_pad(uint32_t& clock_ms, uint32_t held_ms) {
    platform.board_gpio().pad_down = true;
    run(clock_ms, clock_ms + held_ms);
    clock_ms += held_ms;
    platform.board_gpio().pad_down = false;
    run(clock_ms, clock_ms + 100);
    clock_ms += 100;
}

std::string Rig::last_on(events::Endpoint endpoint) {
    const auto& sent = platform.link().sent;
    for (auto it = sent.rbegin(); it != sent.rend(); ++it)
        if (it->endpoint == endpoint) return link_text(it->bytes);
    return std::string();
}

void Rig::send(const char* json) {
    if (!platform.link().up()) raise_link();
    send_from(platform.link().session_id(), json);
}

void Rig::send_from(uint16_t session_id, const char* json) {
    platform.link().push_rx(link_frame(events::Endpoint::Config, session_id, json));
}

void Rig::send_log(const char* json) {
    if (!platform.link().up()) raise_link();
    send_log_from(platform.link().session_id(), json);
}

void Rig::send_log_from(uint16_t session_id, const char* json) {
    platform.link().push_rx(link_frame(events::Endpoint::Log, session_id, json));
}

void BravoRig::step() {
    platform.clock().set_milliseconds(now_ms);
    if (gnss_on_air) platform.gnss().tick(now_ms);
    product.run_pass(now_ms);
}

void BravoRig::run_for(uint32_t span_ms, uint32_t step_ms) {
    const uint32_t until_ms = now_ms + span_ms;
    for (; static_cast<int32_t>(until_ms - now_ms) > 0; now_ms += step_ms) step();
    now_ms = until_ms;
    step();
}

void BravoRig::push_fix(int32_t speed_mm_s) {
    product.bus().gnss.push(timed_fix({.utc_offset_s = utc_offset_s,
                                       .sentences = ++fix_updates,
                                       .altitude_msl_mm = kOwnAltitudeMm,
                                       .speed_mm_s = speed_mm_s}));
}

void BravoRig::blind_fix() {
    gnss::GnssSolution solution{};
    solution.fix_valid = false;
    solution.sentences = ++fix_updates;
    product.bus().gnss.push(solution);
}

void BravoRig::seconds_with_fix(uint32_t seconds, int32_t speed_mm_s) {
    for (uint32_t i = 0; i < seconds; i++) {
        push_fix(speed_mm_s);
        run_for(1000);
        utc_offset_s++;
    }
}

void BravoRig::seconds_blind(uint32_t seconds) {
    for (uint32_t i = 0; i < seconds; i++) {
        blind_fix();
        run_for(1000);
        utc_offset_s++;
    }
}

void BravoRig::hear(adsb::Squitter frame, int8_t rssi_dbm) {
    const AdsbAir air = adsb_air(frame);
    platform.radio().receive_air(air.chips, sizeof(air.chips), rssi_dbm);
    step();
}

void BravoRig::hear_mode_s(const adsb::Squitter& frame, int8_t rssi_dbm) {
    const AdsbAir air = mode_s_air(frame);
    platform.radio().receive_air(air.chips, sizeof(air.chips), rssi_dbm);
    step();
}

void BravoRig::hear_aircraft(uint32_t address, double north_m, int32_t altitude_ft) {
    const double latitude = kFixLatitude1e7 / 1e7 + north_m / 111320.0;
    const double longitude = kFixLongitude1e7 / 1e7;
    hear(adsb::airborne_position(address, 0, latitude, longitude, false, altitude_ft));
    hear(adsb::airborne_position(address, 0, latitude, longitude, true, altitude_ft));
}

void BravoRig::press() {
    platform.set_button_down(true);
    run_for(100);
    platform.set_button_down(false);
    run_for(100);
}

void BravoRig::hold_button(uint32_t held_ms) {
    platform.set_button_down(true);
    run_for(held_ms);
    platform.set_button_down(false);
}

void BravoRig::send(const char* json) {
    if (!platform.link().up()) raise_link();
    platform.link().push_rx(
        link_frame(events::Endpoint::Config, platform.link().session_id(), json));
}

std::string BravoRig::last_on(events::Endpoint endpoint) {
    const auto& sent = platform.link().sent;
    for (auto it = sent.rbegin(); it != sent.rend(); ++it)
        if (it->endpoint == endpoint) return link_text(it->bytes);
    return std::string();
}

std::vector<std::string> BravoRig::sentences() {
    std::string all;
    for (const auto& frame : platform.link().sent)
        if (frame.endpoint == events::Endpoint::Nmea) all += frame.bytes;
    std::vector<std::string> out;
    size_t at = 0;
    for (size_t end = all.find("\r\n"); end != std::string::npos;
         at = end + 2, end = all.find("\r\n", at))
        out.push_back(all.substr(at, end - at));
    return out;
}

int BravoRig::count_of(const char* kind) {
    int count = 0;
    for (const std::string& sentence : sentences())
        if (sentence.rfind(kind, 0) == 0) count++;
    return count;
}

std::string BravoRig::last_of(const char* kind) {
    std::string found;
    for (const std::string& sentence : sentences())
        if (sentence.rfind(kind, 0) == 0) found = sentence;
    return found;
}

}

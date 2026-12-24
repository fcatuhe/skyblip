#include "products/common/services/alarm.h"

#include <algorithm>

namespace skyblip::common {

void AlarmService::tick(uint32_t now_ms) {
    accrue_annunciator(now_ms);
    const Alarm alarm = alarm_in_force();
    const Announcement announcement = grader_.grade(alarm, now_ms);
    annunciation::Situation situation{};
    situation.level = announcement.level;
    situation.announced = announcement.announced;
    situation.first_fix = context_.state.own.fix_acquired;
    const bool bravo_lost = comms::lost(context_.state.bravo);
    situation.peer_lost = (bravo_lost && !bravo_lost_) || lost_go();
    bravo_lost_ = bravo_lost;
    situation.enabled = audible(alarm);
    situation.running = running_;
    if (sign_on_pending_) {
        sign_on_pending_ = false;
        sign_.begin(indication::kSignOn, now_ms);
    }
    const bool no_tx_owed = owes_no_tx_sign();
    const annunciation::Command command = annunciation_.update(situation, now_ms);
    if (annunciation_.calling()) {
        sign_.cancel();
    } else if (no_tx_owed) {
        sign_.begin(indication::kSignNoTx, now_ms);
        no_tx_owed_ = false;
    }
    const indication::Signal signal = sign_.update(now_ms);
    if (command.tone_changed) drive_buzzer(command);
    drive_motor(sign_.playing() ? signal.vibrating : command.vibrating);
    drive_lamp(now_ms, running_, signal);
}

uint32_t AlarmService::due_in_ms(uint32_t now_ms) const {
    if (annunciation_.voice() != annunciation::Voice::None || sign_.playing() || sign_on_pending_ ||
        motor_on_)
        return runtime::kServicePassCeilingMs;
    if (!ports::has(context_.roles.capabilities, ports::Capability::Indicator))
        return runtime::kServiceRestCeilingMs;
    return std::min(runtime::kServiceRestCeilingMs, indication_.until_change_ms(now_ms));
}

bool AlarmService::lost_go() {
    const bool following = context_.state.followed_call.has_value();
    const bool airborne = context_.state.flight.confirmed_state == flight::FlightState::Airborne;
    const bool lost = following_go_ && !following && settings_.paired && airborne;
    following_go_ = following;
    return lost;
}

bool AlarmService::owes_no_tx_sign() {
    const bool shown = context_.state.transmit.shown() != timing::NoTx::None;
    const bool airborne = context_.state.flight.confirmed_state == flight::FlightState::Airborne;
    const bool in_flight = shown && airborne;
    no_tx_owed_ = in_flight && (no_tx_owed_ || !no_tx_in_flight_);
    no_tx_in_flight_ = in_flight;
    return no_tx_owed_;
}

void AlarmService::sign_off(uint32_t now_ms) {
    accrue_annunciator(now_ms);
    running_ = false;
    annunciation::Situation situation{};
    situation.running = false;
    const annunciation::Command command = annunciation_.update(situation, now_ms);
    if (command.tone_changed) drive_buzzer(command);
    drive_motor(false);
    shown_ = indication::Colour::None;
    context_.roles.indicator.show(indication::Colour::None);
    sign_off_backlight_permille_ = context_.state.backlight_permille;
    sign_off_pending_ = true;
}

void AlarmService::advance_sign(uint32_t now_ms) {
    accrue_annunciator(now_ms);
    if (sign_off_pending_) {
        sign_off_pending_ = false;
        sign_.begin(indication::kSignOff, now_ms);
    }
    const indication::Signal signal = sign_.update(now_ms);
    drive_motor(signal.vibrating);
    show(signal.lamp, signal.tier, sign_off_backlight_permille_);
}

void AlarmService::accrue_annunciator(uint32_t now_ms) {
    sounding_.observe(annunciation_.sounding(), now_ms);
    vibrating_.observe(motor_on_, now_ms);
    context_.state.duty.annunciator_ms = sounding_.on_ms() + vibrating_.on_ms();
}

void AlarmService::park(uint32_t now_ms) {
    accrue_annunciator(now_ms);
    running_ = false;
    sign_.cancel();
    sign_off_pending_ = false;
    annunciation::Situation situation{};
    situation.running = false;
    const annunciation::Command command = annunciation_.update(situation, now_ms);
    if (command.tone_changed) drive_buzzer(command);
    drive_motor(false);
    drive_lamp(now_ms, false, indication::Signal{});
    context_.roles.indicator.park();
}

void AlarmService::drive_lamp(uint32_t now_ms, bool running, indication::Signal signal) {
    indication::Situation situation{};
    situation.running = running;
    situation.alarm_level = context_.state.alarm_undismissed;
    situation.power_level = context_.state.power.level;
    situation.fix_valid = context_.state.own.fix_valid;
    situation.prompting = lamp_shows_link_ && context_.state.link.prompt_standing;
    situation.pairing = lamp_shows_link_ && context_.state.link.pairing_standing;
    situation.off_soon = context_.state.power.cable_off_in_ms.has_value();
    situation.linked = lamp_shows_link_ && context_.state.link.phone_connected;
    situation.capturing = context_.state.capture.armed;

    const indication::Command command = indication_.update(situation, now_ms, context_.state.clock);
    const indication::Colour colour = sign_.playing() ? signal.lamp : command.lamp;
    const indication::Tier tier =
        sign_.playing() ? signal.tier : indication::tier_for(indication_.condition());
    show(colour, tier, context_.state.backlight_permille);
}

void AlarmService::show(indication::Colour colour, indication::Tier tier,
                        uint16_t front_light_permille) {
    const uint16_t duty = indication::lamp_duty_permille(front_light_permille, tier);
    if (colour == shown_ && (colour == indication::Colour::None || duty == duty_permille_)) return;
    shown_ = colour;
    if (colour != indication::Colour::None) duty_permille_ = duty;
    context_.roles.indicator.show(colour, duty);
}

void AlarmService::drive_buzzer(const annunciation::Command& command) {
    if (command.tone_on) {
        const ports::Loudness loudness =
            alarm_in_force() == Alarm::Soft ? ports::Loudness::Soft : ports::Loudness::Loud;
        context_.roles.annunciator.tone(command.tone_hz, loudness);
    } else {
        context_.roles.annunciator.silence();
    }
}

void AlarmService::drive_motor(bool vibrating) {
    if (vibrating == motor_on_) return;
    motor_on_ = vibrating;
    if (vibrating) {
        context_.roles.annunciator.vibrate();
    } else {
        context_.roles.annunciator.still();
    }
}

}

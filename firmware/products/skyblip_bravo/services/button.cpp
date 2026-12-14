#include "products/skyblip_bravo/services/button.h"

#include "core/events/input.h"
#include "core/indication/lamp.h"
#include "core/power/shutdown.h"

namespace skyblip::bravo {

void ButtonService::tick(uint32_t now_ms) {
    sync_prompt(now_ms);
    sync_pairing(now_ms);
    sync_receiving(now_ms);
    events::ContactEvent event{};
    while (context_.bus.input.pop(event)) {
        if (event.contact != events::Contact::Button) continue;
        const bool pressed = !event.down && answer_.pressing() &&
                             event.at_ms - answer_.pressed_ms() < power::kLongPressHoldMs;
        answer_.contact(event, now_ms);
        pairing_.contact(event, now_ms);
        if (pressed) press(now_ms);
    }
    if (requester_) pairing_.arm_once_quiet(pairing_readable(), now_ms);
    if (answering()) answer_.arm_once_quiet(prompt_readable(), now_ms);
}

uint32_t ButtonService::due_in_ms(uint32_t) const {
    return answering() || requester_ ? runtime::kServicePassCeilingMs
                                     : runtime::kServiceRestCeilingMs;
}

void ButtonService::sync_prompt(uint32_t now_ms) {
    const common::Pending pending = config_.prompt_allowed_in(context_.state.flight.confirmed_state)
                                        ? config_.pending()
                                        : common::Pending::None;
    const uint32_t staged = config_.prompts_staged();
    const bool shown = prompt_readable();
    if (pending == prompt_ && staged == prompts_staged_ && shown == prompt_shown_) return;
    prompt_ = pending;
    prompts_staged_ = staged;
    prompt_shown_ = shown;
    answer_.ask(now_ms);
}

void ButtonService::sync_pairing(uint32_t now_ms) {
    const std::optional<events::BluetoothAddress> requester = peer_.requester();
    const bool shown = pairing_readable();
    if (requester == requester_ && shown == pairing_shown_) return;
    requester_ = requester;
    pairing_shown_ = shown;
    pairing_.ask(now_ms);
}

bool ButtonService::prompt_readable() const {
    if (!ports::has(context_.roles.capabilities, ports::Capability::Indicator)) return true;
    return alarm_.indicator_condition() == indication::Condition::Prompt;
}

bool ButtonService::pairing_readable() const {
    if (!ports::has(context_.roles.capabilities, ports::Capability::Indicator)) return true;
    return alarm_.indicator_condition() == indication::Condition::Pairing;
}

void ButtonService::sync_receiving(uint32_t now_ms) {
    const bool receiving = config_.receiving_firmware();
    if (receiving == receiving_) return;
    receiving_ = receiving;
    receiving_since_ms_ = now_ms;
}

void ButtonService::press(uint32_t now_ms) {
    if (answer_.press()) {
        accept_prompt();
        return;
    }
    if (alarm_stands()) {
        alarm_.dismiss();
        return;
    }
    if (pairing_.armed()) {
        if (peer_.answer(now_ms)) pairing_.disarm();
        return;
    }
    if (answering()) return;
    if (receiving_ && common::PromptAnswer::settled_since(now_ms, receiving_since_ms_))
        config_.cancel();
}

void ButtonService::accept_prompt() {
    config_.confirm();
    prompt_ = common::Pending::None;
    answer_.disarm();
}

}

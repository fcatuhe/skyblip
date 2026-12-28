#include "products/skypost/services/screen.h"

namespace skyblip::skypost {

void ScreenService::begin(uint32_t now_ms) {
    pressed_ms_ = now_ms;
    turn(ScreenLight::Bright);
}

void ScreenService::wake(uint32_t now_ms) {
    pressed_ms_ = now_ms;
    drawn_ms_.reset();
    if (light_ != ScreenLight::Bright) turn(ScreenLight::Bright);
}

void ScreenService::apply(const events::ContactEvent& event, uint32_t now_ms) {
    if (event.contact != events::Contact::Button) return;
    const bool pressed = event.down && !down_;
    down_ = event.down;
    if (!pressed) return;
    pressed_ms_ = now_ms;
    drawn_ms_.reset();
    if (light_ == ScreenLight::Bright) {
        page_ = pages::next(page_);
    } else {
        turn(ScreenLight::Bright);
    }
}

void ScreenService::tick(uint32_t now_ms, const StationSnapshot& snapshot) {
    const uint32_t rested_ms = now_ms - pressed_ms_;
    if (light_ != ScreenLight::Asleep && rested_ms >= kScreenSleepSettleMs) {
        turn(ScreenLight::Asleep);
    } else if (light_ == ScreenLight::Bright && rested_ms >= kScreenDimSettleMs) {
        turn(ScreenLight::Dimmed);
    }
    if (light_ == ScreenLight::Asleep) return;
    if (drawn_ms_ && now_ms - *drawn_ms_ < kRedrawPeriodMs) return;
    draw(now_ms, snapshot);
}

void ScreenService::show_off(uint32_t now_ms, const StationSnapshot& snapshot) {
    page_ = pages::Page::Home;
    if (light_ != ScreenLight::Bright) turn(ScreenLight::Bright);
    draw(now_ms, snapshot);
}

void ScreenService::draw(uint32_t now_ms, const StationSnapshot& snapshot) {
    drawn_ms_ = now_ms;
    presented_ = true;
    drawn_prompt_ = snapshot.prompt;
    pages::render(canvas_, page_, snapshot);
    if (display_ != nullptr) display_->present(canvas_, ports::Refresh::Partial, now_ms);
}

void ScreenService::turn(ScreenLight light) {
    const bool was_asleep = light_ == ScreenLight::Asleep;
    light_ = light;
    if (display_ == nullptr) return;
    if (light == ScreenLight::Asleep) {
        display_->power_off();
        return;
    }
    if (was_asleep) display_->power_on();
    display_->set_backlight(light == ScreenLight::Bright ? ports::Backlight::High
                                                         : ports::Backlight::Low);
}

}

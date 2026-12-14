#include "products/skyblip_go/services/screen.h"

namespace skyblip::go {

bool ScreenService::run_screen_test(uint32_t now_ms) {
    if (!screen_test_.running()) {
        if (!screen_test_wanted()) return false;
        context_.state.screen_test = comms::ScreenTestStep::Electrical;
        if (!panel_ready(now_ms)) return true;
        screen_test_.start(now_ms);
    }
    if (const std::optional<diagnostics::ScreenTestOutcome> halt = screen_test_halt()) {
        if (!panel_ready(now_ms)) return true;
        screen_test_.end(*halt, now_ms);
    } else {
        screen_test_.tick(framebuffer_, now_ms);
    }
    context_.state.screen_test = screen_test_.step();
    if (screen_test_.running()) return true;
    retake_glass();
    return false;
}

bool ScreenService::screen_test_wanted() const {
    return screen_test_.fitted() && context_.diagnostics.armed() &&
           context_.diagnostics.profile() == diagnostics::Profile::Screen;
}

std::optional<diagnostics::ScreenTestOutcome> ScreenService::screen_test_halt() const {
    using Outcome = diagnostics::ScreenTestOutcome;
    if (!context_.diagnostics.armed()) return Outcome::Stopped;
    if (context_.state.flight.confirmed_state == flight::FlightState::Airborne)
        return Outcome::Airborne;
    if (alarm_stands()) return Outcome::Alarm;
    if (answering()) return Outcome::Prompt;
    if (!refresh_allowed()) return Outcome::RefreshHeld;
    return std::nullopt;
}

void ScreenService::retake_glass() {
    full_owed_ = true;
    dirty_ = true;
}

}

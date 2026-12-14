#include "products/skyblip_go/services/screen.h"

namespace skyblip::go {

FlarmDetected ScreenService::flarm_detected() const {
    FlarmDetected out;
    out.state = FlarmDetection::Airborne;
    if (context_.state.flight.confirmed_state == flight::FlightState::Airborne) return out;
    out.state = FlarmDetection::NoFix;
    if (context_.state.flight.confirmed_state != flight::FlightState::Ground) return out;
    out.state = FlarmDetection::Listening;
    const std::optional<traffic::AboardHeard>& aboard = context_.state.aboard;
    if (!aboard) return out;
    out.id = aboard->address;
    switch (aboard->address_mapping_table) {
        case adsl::kAddressTableFlarm: out.state = FlarmDetection::Heard; break;
        case adsl::kAddressTableIcao: out.state = FlarmDetection::Icao; break;
        default: out.state = FlarmDetection::Other; break;
    }
    return out;
}

FlarmDetected ScreenService::flarm_to_store(const FlarmDetected& shown) const {
    const FlarmDetected now = flarm_detected();
    if (shown.state == FlarmDetection::Heard && same_flarm(shown, now)) return shown;
    if (shown.state != FlarmDetection::Heard && now.state != FlarmDetection::Heard) return now;
    FlarmDetected unseen = now;
    unseen.state = FlarmDetection::Listening;
    return unseen;
}

std::optional<uint32_t> ScreenService::transponder_heard() const {
    const Detected heard = detected();
    if (heard.state != Detection::Heard) return std::nullopt;
    return heard.address;
}

bool ScreenService::new_flarm(const FlarmDetected& detected) const {
    return flarm_offer(settings_, detected, transponder_heard()).verb != NoticeVerb::None;
}

void ScreenService::use_noticed_flarm() {
    if (!same_flarm(flarm_detected(), noticed_flarm_)) return;
    const NoticeOffer offer = flarm_offer(settings_, noticed_flarm_, transponder_heard());
    if (!take_flarm_offer(settings_, offer, noticed_flarm_)) return;
    config_.note_settings_changed();
}

}

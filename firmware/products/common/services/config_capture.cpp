#include <algorithm>

#include "products/common/services/config_service.h"

namespace skyblip::common {

namespace {
constexpr uint32_t kStopCode = static_cast<uint32_t>(comms::CaptureProfile::Stop);
constexpr uint32_t kHighestProfileCode = static_cast<uint32_t>(comms::CaptureProfile::Screen);

bool asks_for(const Result<uint32_t>& code, comms::CaptureProfile profile) {
    return code.ok() && code.value() == static_cast<uint32_t>(profile);
}
}

void ConfigService::request_capture(const cbor::Reader& frame) {
    const Result<uint32_t> code = frame.read_unsigned(link::capture_key::kProfile);
    const bool stop = code.ok() && code.value() == kStopCode;
    const bool mode_s = asks_for(code, comms::CaptureProfile::ModeS);
    const bool screen = asks_for(code, comms::CaptureProfile::Screen);
    if (in_flight()) {
        refuse(link::Reason::InFlight);
    } else if (!code.ok()) {
        refuse(link::Reason::Invalid);
    } else if (code.value() > kHighestProfileCode || (mode_s && !receives_adsb()) ||
               (screen && !serves_screen_test_)) {
        refuse(link::Reason::OutOfRange);
    } else if (screen && alarm_standing_) {
        refuse(link::Reason::Alarm);
    } else if (!capture_available_) {
        refuse(link::Reason::NoStorage);
    } else if (capture_armed_ && !stop) {
        refuse(link::Reason::Capturing);
    } else if (!capture_armed_ && stop) {
        refuse(link::Reason::NotCapturing);
    } else {
        staged_capture_ = static_cast<comms::CaptureProfile>(code.value());
        stage(Pending::Capture, link::Reason::ConfirmCapture);
        (void)format_capture_detail(prompt_detail_, staged_capture_,
                                    diagnostics_.capture_evicts_flights);
    }
}

bool ConfigService::receives_adsb() const {
    return std::ranges::any_of(radio_protocols_, [](comms::RadioProtocol protocol) {
        return protocol == comms::RadioProtocol::Adsb;
    });
}

}

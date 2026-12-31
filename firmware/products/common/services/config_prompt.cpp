#include "core/dfu/update.h"
#include "core/util/format.h"
#include "products/common/services/config_service.h"

namespace skyblip::common {

const char* pending_title(Pending pending) {
    switch (pending) {
        case Pending::Set: return "SETTINGS";
        case Pending::Dfu: return "FIRMWARE";
        case Pending::Recovery: return "RECOVERY";
        case Pending::PowerOff: return "POWER OFF";
        case Pending::EraseLog: return "ERASE LOGS";
        case Pending::GnssColdStart: return "ERASE GNSS DATA";
        case Pending::Register: return "ACTIVATE";
        case Pending::Capture: return "CAPTURE";
        case Pending::Pair: return "PAIR BRAVO";
        case Pending::None: break;
    }
    return "";
}

const char* pending_detail(Pending pending) {
    switch (pending) {
        case Pending::Set: return "CHANGE TO THE SETTINGS THAT THE PHONE SENT";
        case Pending::Dfu: return "INSTALL THE FIRMWARE THAT THE PHONE SENDS";
        case Pending::Recovery: return "START THE USB BOOTLOADER";
        case Pending::PowerOff: return "STOP THE DEVICE";
        case Pending::EraseLog: return "ERASE ALL FLIGHT DATA ON THE DEVICE";
        case Pending::GnssColdStart: return "ERASE THE SATELLITE DATA IN THE RECEIVER";
        case Pending::Register: return "SEND THE KEY OF THIS UNIT TO SKYBLIP.EU";
        case Pending::Capture: return "START OR STOP THE DIAGNOSTIC CAPTURE";
        case Pending::Pair: return "PAIR WITH THE BRAVO THAT THE PHONE NAMES";
        case Pending::None: break;
    }
    return "";
}

int format_capture_detail(char* out, comms::CaptureProfile profile, uint32_t evicts_flights) {
    int written = 0;
    if (profile == comms::CaptureProfile::Stop) {
        written = format_string(out, "STOP THE CAPTURE");
    } else if (profile == comms::CaptureProfile::Screen) {
        written = format_string(out, "SCREEN FLASHES, PRESS AFTER EACH OF ");
        written += format_unsigned(out + written, static_cast<uint32_t>(comms::kScreenTestDrives));
        written += format_string(out + written, " WAYS");
    } else {
        written = format_string(out, "START A ");
        written += format_string(out + written, comms::capture_profile_word(profile));
        if (profile == comms::CaptureProfile::Full || profile == comms::CaptureProfile::ModeS)
            written += format_string(out + written, " CAPTURE");
        if (evicts_flights != 0) {
            written += format_string(out + written, ", ERASES ");
            written += format_unsigned(out + written, evicts_flights);
            written += format_string(out + written, evicts_flights == 1 ? " FLIGHT" : " FLIGHTS");
        }
    }
    out[written] = 0;
    return written;
}

int format_pair_detail(char* out, uint16_t tag) {
    int written = format_string(out, "PAIR WITH BRAVO ");
    written += format_hex(out + written, tag, 4);
    out[written] = 0;
    return written;
}

int format_dfu_detail(char* out, size_t capacity, const ports::ImageVersion& version) {
    int written = format_string(out, "INSTALL ");
    written += dfu::format_version(version, out + written, capacity - static_cast<size_t>(written));
    written += format_string(out + written, " FROM THE PHONE");
    out[written] = 0;
    return written;
}

bool ConfigService::prompt_allowed_in(flight::FlightState state) const {
    return state != flight::FlightState::Airborne || register_exempt();
}

cbor::Reader ConfigService::pending_set() const {
    return cbor::Reader(ConstByteSpan(pending_set_frame_, static_cast<size_t>(pending_set_bytes_)));
}

bool ConfigService::prompt_refused() {
    if (pending_ != Pending::None) {
        acknowledge(false, link::Reason::PromptPending);
        return true;
    }
    if (refused_on_device_) {
        acknowledge(false, link::Reason::RefusedOnDevice);
        return true;
    }
    return false;
}

const char* ConfigService::prompt_detail() const {
    return prompt_detail_[0] != 0 ? prompt_detail_ : pending_detail(pending_);
}

uint32_t ConfigService::prompt_seconds_left(uint32_t now_ms) const {
    const uint32_t standing_ms = now_ms - pending_since_ms_;
    if (pending_ == Pending::None || standing_ms >= kPromptCeilingMs) return 0;
    return (kPromptCeilingMs - standing_ms + 999u) / 1000u;
}

void ConfigService::answer_prompt_request(link::Command command, const cbor::Reader& frame) {
    if (in_flight()) {
        acknowledge(false, link::Reason::InFlight);
        return;
    }
    switch (command) {
        case link::Command::Dfu: request_firmware(frame); return;
        case link::Command::Recovery:
            stage(Pending::Recovery, link::Reason::ConfirmRecovery);
            return;
        case link::Command::PowerOff:
            stage(Pending::PowerOff, link::Reason::ConfirmPowerOff);
            return;
        case link::Command::GnssColdStart:
            stage(Pending::GnssColdStart, link::Reason::ConfirmGnssColdStart);
            return;
        default: return;
    }
}

void ConfigService::request_log_erase() {
    if (prompt_refused()) return;
    if (in_flight()) {
        acknowledge(false, link::Reason::InFlight);
        return;
    }
    stage(Pending::EraseLog, link::Reason::ConfirmEraseLog);
}

void ConfigService::confirm() {
    note_upload_finished();
    if (!prompt_allowed()) {
        if (pending_ == Pending::Dfu && !install_held_ && !install_committed_)
            close_upload_window();
        pending_ = Pending::None;
        pending_set_bytes_ = 0;
        acknowledge(false, link::Reason::InFlight);
        return;
    }
    if (pending_ == Pending::Register) {
        pending_ = Pending::None;
        remember_browser();
        send_registration();
        return;
    }
    if (pending_ == Pending::Pair) {
        pending_ = Pending::None;
        remember_browser();
        start_pairing(staged_pair_tag_);
        return;
    }
    if (pending_ == Pending::Set) {
        if (!settings_writable()) {
            pending_ = Pending::None;
            pending_set_bytes_ = 0;
            acknowledge(false, link::Reason::LowPower);
            return;
        }
        const cbor::Reader staged = pending_set();
        pending_ = Pending::None;
        pending_set_bytes_ = 0;
        apply_settings(staged);
    } else if (pending_ == Pending::Dfu && !swap_powered()) {
        pending_ = Pending::None;
        if (!install_held_ && !install_committed_) close_upload_window();
        acknowledge(false, link::Reason::LowPower);
    } else if (pending_ == Pending::Dfu) {
        pending_ = Pending::None;
        remember_browser();
        open_upload_window();
        acknowledge(true, link::Reason::Dfu);
    } else if (pending_ == Pending::Recovery) {
        pending_ = Pending::None;
        if (!install_held_ && !install_committed_) close_upload_window();
        confirmed_ = Action::Recovery;
        acknowledge(true, link::Reason::Recovery);
    } else if (pending_ == Pending::PowerOff) {
        pending_ = Pending::None;
        if (!install_held_ && !install_committed_) close_upload_window();
        confirmed_ = Action::PowerOff;
        acknowledge(true, link::Reason::PowerOff);
    } else if (pending_ == Pending::EraseLog) {
        pending_ = Pending::None;
        confirmed_ = Action::EraseLog;
        log_erase_peer_ = channel_.claim().peer();
        acknowledge(true, link::Reason::EraseLog);
    } else if (pending_ == Pending::GnssColdStart) {
        pending_ = Pending::None;
        confirmed_ = Action::GnssColdStart;
        acknowledge(true, link::Reason::GnssColdStart);
    } else if (pending_ == Pending::Capture) {
        pending_ = Pending::None;
        confirmed_ = Action::Capture;
        acknowledge(true, link::Reason::Capture);
    }
}

void ConfigService::cancel() {
    note_upload_finished();
    if (pending_ != Pending::None) {
        const Pending cancelled = pending_;
        refused_on_device_ = true;
        pending_ = Pending::None;
        pending_set_bytes_ = 0;
        if (policy_.cancel_closes_upload_window && !install_held_ && !install_committed_)
            close_upload_window();
        else if (cancelled == Pending::Dfu && !upload_window_open_ && !install_committed_)
            release_staging();
    } else {
        if (!install_held_ && !install_committed_) close_upload_window();
    }
    refuse_or_owe(link::Reason::Cancelled);
}

}

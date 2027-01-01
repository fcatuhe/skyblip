#include "core/comms/diagnostics.h"

namespace skyblip::comms {

namespace {

ReportSchema diagnostics_schema(link::Command command) {
    return ReportSchema{
        command, link::diagnostics_key::kPart,  link::diagnostics_key::kMore,
        true,    link::diagnostics_key::kGroup, DiagnosticsReport::kGroupCount - 1,
    };
}

}

int whole_celsius(int16_t temperature_dc) {
    const int16_t bias = temperature_dc >= 0 ? 5 : -5;
    return (temperature_dc + bias) / 10;
}

DiagnosticsReport::DiagnosticsReport(const Diagnostics& diagnostics, link::Command command)
    : pager_(diagnostics_schema(command)) {
    build(diagnostics, nullptr);
}

DiagnosticsReport::DiagnosticsReport(const Diagnostics& diagnostics, link::Command command,
                                     Group only)
    : pager_(diagnostics_schema(command)) {
    build(diagnostics, &only);
}

void DiagnosticsReport::build(const Diagnostics& diagnostics, const Group* only) {
    namespace key = link::diagnostics_key;
    const auto want = [only](Group group) { return only == nullptr || *only == group; };

    if (want(Group::System)) {
        pager_.set_group(Group::System);
        pager_.add_unsigned(key::kUptimeS, diagnostics.uptime_s);
        pager_.add_code(key::kReset, diagnostics.reset);
        pager_.add_unsigned(key::kLinkDrops, diagnostics.link_drops);
        pager_.add_unsigned(key::kLinkDropReason, diagnostics.link_drop_reason);
        pager_.add_unsigned(key::kFailedWrites, diagnostics.failed_writes);
    }

    if (want(Group::Radio)) {
        pager_.set_group(Group::Radio);
        pager_.add_integer(key::kNoiseDbm, diagnostics.noise_dbm);
        pager_.add_unsigned(key::kDutyPermille, diagnostics.duty_permille);
        pager_.add_unsigned(key::kRxOk, diagnostics.rx_ok);
        pager_.add_unsigned(key::kRxBad, diagnostics.rx_bad);
        pager_.add_unsigned(key::kRxWait, diagnostics.rx_wait);
        pager_.add_unsigned(key::kRxType, diagnostics.rx_type);
        pager_.add_unsigned(key::kRxUnframed, diagnostics.rx_unframed);
        pager_.add_unsigned(key::kRxMiskeyed, diagnostics.rx_miskeyed);
        pager_.add_unsigned(key::kRxNoise, diagnostics.rx_noise);
        pager_.add_unsigned(key::kRxNamed, diagnostics.rx_named);
        pager_.add_unsigned(key::kTxOk, diagnostics.tx_ok);
        pager_.add_unsigned(key::kTxLost, diagnostics.tx_lost);
        pager_.add_unsigned(key::kTxNamed, diagnostics.tx_named);
        pager_.add_unsigned(key::kTxKeyedUs, diagnostics.tx_keyed_us);
        pager_.add_unsigned(key::kTxSpanUs, diagnostics.tx_span_us);
        pager_.add_unsigned(key::kRangeRefused, diagnostics.range_refused);
        pager_.add_boolean(key::kDio1Armed, diagnostics.dio1_armed);
        pager_.add_unsigned(key::kDio1Edges, diagnostics.dio1_edges);
        pager_.add_unsigned(key::kDio1Missed, diagnostics.dio1_missed);
        pager_.add_unsigned(key::kTxHeldForB5, diagnostics.tx_held_for_b5);
        pager_.add_unsigned(key::kRxStatus, diagnostics.rx_status);
        pager_.add_unsigned(key::kUplinkStale, diagnostics.uplink_stale);
        pager_.add_unsigned(key::kTxGivenUp, diagnostics.tx_given_up);
        pager_.add_unsigned(key::kTxDeferred, diagnostics.tx_deferred);
        pager_.add_unsigned(key::kTxForced, diagnostics.tx_forced);
        pager_.add_unsigned(key::kTxBusyMissed, diagnostics.tx_busy_missed);
        pager_.add_unsigned(key::kTxHeldForFix, diagnostics.tx_held_for_fix);
        pager_.add_unsigned(key::kTxRedrawnForFix, diagnostics.tx_redrawn_for_fix);
        if (diagnostics.no_tx != timing::NoTx::None) pager_.add_code(key::kNoTx, diagnostics.no_tx);
    }

    if (want(Group::Traffic)) {
        pager_.set_group(Group::Traffic);
        pager_.add_unsigned(key::kTracked, diagnostics.tracked);
        pager_.add_unsigned(key::kAlarm, diagnostics.alarm);
        pager_.add_unsigned(key::kUplinkFrames, diagnostics.uplink_frames);
        pager_.add_unsigned(key::kUplinkBad, diagnostics.uplink_bad);
        pager_.add_unsigned(key::kUplinkTargets, diagnostics.uplink_targets);
    }

    if (want(Group::Gnss)) {
        pager_.set_group(Group::Gnss);
        pager_.add_unsigned(key::kFixes, diagnostics.gnss_fixes);
        pager_.add_boolean(key::kValid, diagnostics.fix_valid);
        pager_.add_unsigned(key::kBaud, diagnostics.gnss_baud);
        pager_.add_code(key::kConfig, diagnostics.gnss_config);
        pager_.add_unsigned(key::kRaises, diagnostics.gnss_raises);
        pager_.add_unsigned(key::kRaiseFallbacks, diagnostics.gnss_raise_fallbacks);
        if (diagnostics.gnss_solution_phase_valid)
            pager_.add_unsigned(key::kSolutionPhaseMs, diagnostics.gnss_solution_phase_ms);
        pager_.add_unsigned(key::kOverruns, diagnostics.gnss_overruns);
        pager_.add_boolean(key::kIdentified, diagnostics.gnss_identified);
        pager_.add_text(key::kFirmware, diagnostics.gnss_firmware);
        pager_.add_code(key::kReject, diagnostics.gnss_reject);
        pager_.add_unsigned(key::kRejected, diagnostics.gnss_rejected);
        if (diagnostics.residual_valid)
            pager_.add_unsigned(key::kResidualM, diagnostics.residual_m);
        if (diagnostics.gnss_recoveries_valid)
            pager_.add_unsigned(key::kReceiverRecoveries, diagnostics.gnss_recoveries);
        if (diagnostics.gnss_band_valid) pager_.add_code(key::kReceiverBand, diagnostics.gnss_band);
    }

    if (want(Group::Power)) {
        pager_.set_group(Group::Power);
        pager_.add_unsigned(key::kCellMv, diagnostics.battery.cell_mv);
        pager_.add_unsigned(key::kPercent, diagnostics.battery.percent);
        pager_.add_boolean(key::kBatteryValid, diagnostics.battery.valid);
        pager_.add_boolean(key::kCharging, diagnostics.battery.charging);
        pager_.add_code(key::kPowerLevel, diagnostics.power_level);
        pager_.add_unsigned(key::kSupplyWarnings, diagnostics.supply_warnings);
        pager_.add_unsigned(key::kImplausible, diagnostics.battery_implausible);
        if (diagnostics.die_valid)
            pager_.add_integer(key::kDieTemperatureC, whole_celsius(diagnostics.die_dc));
        if (diagnostics.charge != power::ChargeCondition::Unknown)
            pager_.add_code(key::kCharge, diagnostics.charge);
        pager_.add_unsigned(key::kChargeWarnings, diagnostics.charge_warnings);
    }

    if (want(Group::Adsb) && diagnostics.adsb_fitted) {
        const ports::AdsbReceiverStatistics& receiver = diagnostics.adsb;
        pager_.set_group(Group::Adsb);
        pager_.add_unsigned(key::kFrames, receiver.frames);
        pager_.add_unsigned(key::kFrameRateHz, receiver.frame_rate_hz);
        pager_.add_unsigned(key::kDropped, receiver.dropped);
        pager_.add_unsigned(key::kRearms, receiver.rearms);
        pager_.add_unsigned(key::kResets, receiver.resets);
        pager_.add_unsigned(key::kCommandErrors, receiver.command_errors);
        pager_.add_unsigned(key::kErrors, receiver.device_errors);
        pager_.add_array(key::kRssiDbm, receiver.rssi, kAdsbRssiCount);
        pager_.add_unsigned(key::kCrc, diagnostics.adsb_crc);
        pager_.add_unsigned(key::kUnsupported, diagnostics.adsb_unsupported);
        pager_.add_unsigned(key::kFolded, diagnostics.adsb_folded);
        pager_.add_unsigned(key::kAircraft, diagnostics.adsb_aircraft);
        pager_.add_array(key::kFormats, diagnostics.adsb_formats, adsb::kDownlinkFormats);
        pager_.add_unsigned(key::kTransponders, diagnostics.adsb_transponders);
        pager_.add_unsigned(key::kModeS, diagnostics.adsb_mode_s);
        pager_.add_unsigned(key::kModeSAltitude, diagnostics.adsb_mode_s_altitude);
        pager_.add_unsigned(key::kUnmatched, diagnostics.adsb_unmatched);
        pager_.add_boolean(key::kIrqArmed, receiver.irq_armed);
    }

    if (want(Group::Capture) && diagnostics.capture_available) add_capture(diagnostics);
}

void DiagnosticsReport::add_capture(const Diagnostics& diagnostics) {
    namespace key = link::diagnostics_key;
    pager_.set_group(Group::Capture);
    pager_.add_boolean(key::kArmed, diagnostics.capture_armed);
    if (diagnostics.capture_armed) pager_.add_code(key::kProfile, diagnostics.capture_profile);
    pager_.add_unsigned(key::kSession, diagnostics.capture_session);
    pager_.add_unsigned(key::kRecords, diagnostics.capture_records);
    pager_.add_unsigned(key::kRecordsDropped, diagnostics.capture_dropped);
    pager_.add_unsigned(key::kSectors, diagnostics.capture_sectors);
    pager_.add_unsigned(key::kKeepsS, diagnostics.capture_keeps_s);
    pager_.add_unsigned(key::kTakesSectors, diagnostics.capture_takes_sectors);
    pager_.add_unsigned(key::kEvictsFlights, diagnostics.capture_evicts_flights);
    pager_.add_unsigned(key::kKeepsFullS, diagnostics.capture_keeps_full_s);
    pager_.add_unsigned(key::kKeepsPowerRunS, diagnostics.capture_keeps_power_run_s);
    pager_.add_unsigned(key::kKeepsModeSS, diagnostics.capture_keeps_mode_s_s);
}

const char* capture_profile_word(CaptureProfile profile) {
    switch (profile) {
        case CaptureProfile::Full: return "FULL";
        case CaptureProfile::PowerRun: return "POWER RUN";
        case CaptureProfile::FlightRun: return "FLIGHT RUN";
        case CaptureProfile::ModeS: return "MODE S";
        case CaptureProfile::Screen: return "SCREEN TEST";
        case CaptureProfile::Stop: break;
    }
    return "STOP";
}

}

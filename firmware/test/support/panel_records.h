#ifndef SKYBLIP_TEST_SUPPORT_PANEL_RECORDS_H
#define SKYBLIP_TEST_SUPPORT_PANEL_RECORDS_H

#include <vector>

#include "core/diagnostics/payload.h"
#include "core/diagnostics/recorder.h"
#include "protocols/common/little_endian.h"

namespace skyblip::diagnostics {

inline bool read(const Record& record, PanelRegister& out) {
    if (record.type != Type::PanelRegister) return false;
    out = PanelRegister{};
    out.which = record.payload[panel_register_at::kRegister];
    out.length = record.payload[panel_register_at::kLength];
    for (int i = 0; i < kPanelRegisterBytes; i++)
        out.bytes[i] = record.payload[panel_register_at::kByteA + i];
    out.answered = record.flagged(kPanelRegisterFlagAnswered);
    return true;
}

inline bool read(const Record& record, PanelLoad& out) {
    if (record.type != Type::PanelLoad) return false;
    out = PanelLoad{};
    out.temperature_dc = wire::get_int16(record.payload + panel_load_at::kTemperatureDc);
    out.lut_mode = record.payload[panel_load_at::kLutMode];
    out.vcom = record.payload[panel_load_at::kVcom];
    out.lut_crc = wire::get_uint16(record.payload + panel_load_at::kLutCrc);
    out.busy_us = wire::get_uint32(record.payload + panel_load_at::kBusyUs);
    out.refresh_ms = wire::get_uint16(record.payload + panel_load_at::kRefreshMs);
    out.sensed = record.flagged(kPanelLoadFlagSensed);
    out.settled = record.flagged(kPanelLoadFlagSettled);
    out.answered = record.flagged(kPanelLoadFlagAnswered);
    out.refreshed = record.flagged(kPanelLoadFlagRefreshed);
    out.timed_out = record.flagged(kPanelLoadFlagTimedOut);
    return true;
}

inline bool read(const Record& record, PanelCrc& out) {
    if (record.type != Type::PanelCrc) return false;
    out = PanelCrc{};
    out.crc_before = wire::get_uint16(record.payload + panel_crc_at::kCrcBefore);
    out.crc_after = wire::get_uint16(record.payload + panel_crc_at::kCrcAfter);
    out.answered = record.flagged(kPanelCrcFlagAnswered);
    return true;
}

inline bool read(const Record& record, PanelVariant& out) {
    if (record.type != Type::PanelVariant) return false;
    out = PanelVariant{};
    out.variant = static_cast<comms::ScreenTestStep>(record.payload[panel_variant_at::kVariant]);
    out.partials = record.payload[panel_variant_at::kPartials];
    out.full_busy_ms = wire::get_uint16(record.payload + panel_variant_at::kFullBusyMs);
    out.quickest_partial_ms =
        wire::get_uint16(record.payload + panel_variant_at::kQuickestPartialMs);
    out.slowest_partial_ms = wire::get_uint16(record.payload + panel_variant_at::kSlowestPartialMs);
    out.partials_busy_ms = wire::get_uint24(record.payload + panel_variant_at::kPartialsBusyMs);
    out.reink_every = record.payload[panel_variant_at::kReinkEvery];
    out.span_ms = wire::get_uint32(record.payload + panel_variant_at::kSpanMs);
    out.completed = record.flagged(kPanelVariantFlagCompleted);
    out.timed_out = record.flagged(kPanelVariantFlagTimedOut);
    return true;
}

inline bool read(const Record& record, ScreenTest& out) {
    if (record.type != Type::ScreenTest) return false;
    out = ScreenTest{};
    out.outcome = static_cast<ScreenTestOutcome>(record.payload[screen_test_at::kOutcome]);
    out.step = static_cast<comms::ScreenTestStep>(record.payload[screen_test_at::kStep]);
    out.variants = record.payload[screen_test_at::kVariants];
    out.span_ms = wire::get_uint32(record.payload + screen_test_at::kSpanMs);
    return true;
}

template <class Value>
std::vector<Value> queued_as(Recorder& recorder) {
    Record queued[Recorder::kMaxRecords]{};
    const int count = recorder.peek(queued, Recorder::kMaxRecords);
    std::vector<Value> found;
    for (int i = 0; i < count; i++) {
        Value value{};
        if (read(queued[i], value)) found.push_back(value);
    }
    return found;
}

}

#endif

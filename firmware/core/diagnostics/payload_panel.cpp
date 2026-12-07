#include "core/diagnostics/payload.h"
#include "protocols/common/little_endian.h"

namespace skyblip::diagnostics {

static_assert(panel_register_at::kByteK - panel_register_at::kByteA + 1 == kPanelRegisterBytes,
              "a panel register record carries the longest register the SSD1681 reads, 0x2D");

Record record_of(const PanelRegister& value, const Instant& at) {
    Record record = framed(Type::PanelRegister, at);
    record.payload[panel_register_at::kRegister] = value.which;
    const uint8_t length = value.length < kPanelRegisterBytes ? value.length : kPanelRegisterBytes;
    record.payload[panel_register_at::kLength] = length;
    for (uint8_t i = 0; i < length; i++)
        record.payload[panel_register_at::kByteA + i] = value.bytes[i];
    set_flag(record.flags, kPanelRegisterFlagAnswered, value.answered);
    return record;
}

Record record_of(const PanelLoad& value, const Instant& at) {
    Record record = framed(Type::PanelLoad, at);
    wire::put_int16(record.payload + panel_load_at::kTemperatureDc, value.temperature_dc);
    record.payload[panel_load_at::kLutMode] = value.lut_mode;
    record.payload[panel_load_at::kVcom] = value.vcom;
    wire::put_uint16(record.payload + panel_load_at::kLutCrc, value.lut_crc);
    wire::put_uint32(record.payload + panel_load_at::kBusyUs, value.busy_us);
    wire::put_uint16(record.payload + panel_load_at::kRefreshMs, clamp_uint16(value.refresh_ms));
    set_flag(record.flags, kPanelLoadFlagSensed, value.sensed);
    set_flag(record.flags, kPanelLoadFlagSettled, value.settled);
    set_flag(record.flags, kPanelLoadFlagAnswered, value.answered);
    set_flag(record.flags, kPanelLoadFlagRefreshed, value.refreshed);
    set_flag(record.flags, kPanelLoadFlagTimedOut, value.timed_out);
    return record;
}

Record record_of(const PanelCrc& value, const Instant& at) {
    Record record = framed(Type::PanelCrc, at);
    wire::put_uint16(record.payload + panel_crc_at::kCrcBefore, value.crc_before);
    wire::put_uint16(record.payload + panel_crc_at::kCrcAfter, value.crc_after);
    set_flag(record.flags, kPanelCrcFlagAnswered, value.answered);
    return record;
}

Record record_of(const PanelVariant& value, const Instant& at) {
    Record record = framed(Type::PanelVariant, at);
    record.payload[panel_variant_at::kVariant] = static_cast<uint8_t>(value.variant);
    record.payload[panel_variant_at::kPartials] = value.partials;
    wire::put_uint16(record.payload + panel_variant_at::kFullBusyMs,
                     clamp_uint16(value.full_busy_ms));
    wire::put_uint16(record.payload + panel_variant_at::kQuickestPartialMs,
                     clamp_uint16(value.quickest_partial_ms));
    wire::put_uint16(record.payload + panel_variant_at::kSlowestPartialMs,
                     clamp_uint16(value.slowest_partial_ms));
    wire::put_uint24(record.payload + panel_variant_at::kPartialsBusyMs,
                     clamp_uint24(value.partials_busy_ms));
    record.payload[panel_variant_at::kReinkEvery] = value.reink_every;
    wire::put_uint32(record.payload + panel_variant_at::kSpanMs, value.span_ms);
    set_flag(record.flags, kPanelVariantFlagCompleted, value.completed);
    set_flag(record.flags, kPanelVariantFlagTimedOut, value.timed_out);
    return record;
}

Record record_of(const ScreenTest& value, const Instant& at) {
    Record record = framed(Type::ScreenTest, at);
    record.payload[screen_test_at::kOutcome] = static_cast<uint8_t>(value.outcome);
    record.payload[screen_test_at::kStep] = static_cast<uint8_t>(value.step);
    record.payload[screen_test_at::kVariants] = value.variants;
    wire::put_uint32(record.payload + screen_test_at::kSpanMs, value.span_ms);
    return record;
}

}

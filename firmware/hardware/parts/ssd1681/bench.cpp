#include <algorithm>
#include <array>

#include "hardware/parts/ssd1681/opcodes.h"
#include "hardware/parts/ssd1681/ssd1681.h"

namespace skyblip::parts {

namespace {
using namespace ssd1681;

constexpr uint8_t kLilygoLut[] = {
    0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x80, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x00, 0x00, 0x00,
};
static_assert(sizeof(kLilygoLut) == 153, "0x32 takes the 153 bytes of section 6.7, voltages apart");

constexpr size_t kLilygoTp0aByte = 60;
constexpr uint8_t kLilygoFastTp0a = 0x07;

constexpr std::array<uint8_t, sizeof(kLilygoLut)> lilygo_fast_lut() {
    std::array<uint8_t, sizeof(kLilygoLut)> lut{};
    for (size_t i = 0; i < sizeof(kLilygoLut); i++) lut[i] = kLilygoLut[i];
    lut[kLilygoTp0aByte] = kLilygoFastTp0a;
    return lut;
}

constexpr std::array<uint8_t, sizeof(kLilygoLut)> kLilygoFastLut = lilygo_fast_lut();
static_assert(kLilygoLut[kLilygoTp0aByte] == 0x0F);
static_assert(kLilygoFastLut[kLilygoTp0aByte] == kLilygoFastTp0a);

constexpr uint8_t kLilygoEndOption = 0x02;
constexpr uint8_t kLilygoGateVoltage = 0x17;
constexpr uint8_t kLilygoSourceVoltage[] = {0x41, 0xB0, 0x32};
constexpr uint8_t kLilygoVcom = 0x28;

constexpr int kTemperatureFractionBits = 4;
constexpr int kTemperatureSignBit = 0x800;
constexpr int kTemperatureSpan = 0x1000;
constexpr int kDeciPerDegree = 10;

int16_t deci_celsius(const uint8_t* bytes) {
    int raw = (bytes[0] << kTemperatureFractionBits) | (bytes[1] >> kTemperatureFractionBits);
    if (raw & kTemperatureSignBit) raw -= kTemperatureSpan;
    return static_cast<int16_t>(raw * kDeciPerDegree / (1 << kTemperatureFractionBits));
}

uint8_t load_sequence(LutMode mode, bool sensed) {
    if (mode == LutMode::Mode2) return sensed ? kSequenceSenseLoadMode2 : kSequenceLoadMode2;
    return sensed ? kSequenceSenseLoadMode1 : kSequenceLoadMode1;
}

uint8_t partial_sequence_of(BenchDrive drive) {
    switch (drive) {
        case BenchDrive::Held:
        case BenchDrive::Rested: return kSequencePartialHeld;
        case BenchDrive::Split: return kSequencePartialRailsUp;
        case BenchDrive::Vcom:
        case BenchDrive::Lilygo:
        case BenchDrive::LilygoFast: return kSequencePartialLoadedLut;
        case BenchDrive::Stock:
        case BenchDrive::Reink:
        case BenchDrive::Reink5: break;
    }
    return kSequencePartial;
}

uint32_t saturated_us(uint64_t span_us) {
    return span_us > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(span_us);
}
}

bool Ssd1681::read_register(PanelRegister which, uint8_t* out) {
    ensure_awake();
    if (transfer_failed_) return false;
    const auto opcode = static_cast<uint8_t>(which);
    gpio_.set(dc_pin_, false);
    spi_.select(true);
    const bool sent = spi_.transfer(&opcode, nullptr, 1);
    const bool released = sent && read_back_.release();
    gpio_.set(dc_pin_, true);
    const bool read = released && read_back_.read(out, register_bytes(which));
    spi_.select(false);
    if (!sent) transfer_failed_ = true;
    return read;
}

WaveformLoad Ssd1681::load_waveform(std::optional<int8_t> celsius, LutMode mode,
                                    const ports::Clock& clock) {
    WaveformLoad out{};
    out.sensed = !celsius.has_value();
    if (celsius) {
        const uint8_t written[] = {static_cast<uint8_t>(*celsius), 0};
        command_with(kWriteTemperature, written, sizeof(written));
    }
    const uint8_t sequence = load_sequence(mode, out.sensed);
    command_with(kDisplayUpdateControl2, &sequence, 1);
    command(kMasterActivation);
    const uint64_t began_us = clock.microseconds();
    out.settled = wait_busy();
    out.busy_us = saturated_us(clock.microseconds() - began_us);

    uint8_t temperature[register_bytes(PanelRegister::Temperature)]{};
    uint8_t option[register_bytes(PanelRegister::DisplayOption)]{};
    out.answered = read_register(PanelRegister::Temperature, temperature) &&
                   read_register(PanelRegister::DisplayOption, option) && calculate_crc(out.crc);
    out.temperature_dc = deci_celsius(temperature);
    out.vcom = option[1];
    return out;
}

void Ssd1681::run_loaded_table(LutMode mode, uint32_t now_ms) {
    if (refreshing_) abort_refresh();
    set_window(0, 0, kGlassWidth - 1, kGlassHeight - 1);
    command_with(kBorderWaveform, &kBorderVcom, 1);
    write_bank(kWriteRamPrevious);
    write_bank(kWriteRam);
    const bool full = mode == LutMode::Mode1;
    activate(full ? kSequenceFullLoadedLut : kSequencePartialLoadedLut, full, now_ms, 0);
}

CrcCheck Ssd1681::check_crc_covers_lut() {
    CrcCheck out{};
    const bool before = calculate_crc(out.before);
    command_with(kWriteLut, kLilygoLut, sizeof(kLilygoLut));
    out.answered = calculate_crc(out.after) && before;
    return out;
}

void Ssd1681::restore_stock_table() {
    command_with(kTemperatureSensorControl, &kInternalTemperatureSensor, 1);
    (void)run_sequence(kSequenceSenseLoadMode2);
}

void Ssd1681::reset_bench() {
    if (refreshing_) abort_refresh();
    initialise_panel();
    asleep_ = false;
    glass_known_ = false;
}

void Ssd1681::prepare_drive(BenchDrive drive, BottomLeftCorner undriven, uint32_t now_ms) {
    scan_gates(first_gate_under(undriven));
    if (drive == BenchDrive::Split) {
        activate(kSequenceRailsOn, false, now_ms, 0);
        return;
    }
    if (drive != BenchDrive::Lilygo && drive != BenchDrive::LilygoFast) return;
    const uint8_t* lut = drive == BenchDrive::LilygoFast ? kLilygoFastLut.data() : kLilygoLut;
    command_with(kWriteLut, lut, sizeof(kLilygoLut));
    command_with(kEndOption, &kLilygoEndOption, 1);
    command_with(kGateVoltage, &kLilygoGateVoltage, 1);
    command_with(kSourceVoltage, kLilygoSourceVoltage, sizeof(kLilygoSourceVoltage));
    command_with(kWriteVcom, &kLilygoVcom, 1);
    command_with(kBorderWaveform, &kBorderVcom, 1);
}

void Ssd1681::present_drive(const ui::Canvas& canvas, BenchDrive drive, bool reink,
                            uint32_t now_ms) {
    if (!drives(canvas)) return;
    if (refreshing_) abort_refresh();
    set_window(0, 0, kGlassWidth - 1, kGlassHeight - 1);
    command_with(kBorderWaveform, &kBorderVcom, 1);
    if (reink) {
        write_reink_previous(canvas.data());
    } else {
        write_bank(kWriteRamPrevious);
        stage(canvas.data());
    }
    write_bank(kWriteRam);
    if (drive == BenchDrive::Vcom) {
        (void)run_sequence(kSequenceSenseLoadMode2);
        command_with(kWriteVcom, &kLilygoVcom, 1);
    }
    activate(partial_sequence_of(drive), false, now_ms, 0);
}

void Ssd1681::rest_drive(uint32_t now_ms) {
    if (refreshing_) abort_refresh();
    activate(kSequenceRailsOff, false, now_ms, 0);
}

void Ssd1681::finish_drive(BenchDrive drive, uint32_t now_ms) {
    if (refreshing_) abort_refresh();
    scan_gates(kGlassHeight);
    if (drive != BenchDrive::Held && drive != BenchDrive::Split && drive != BenchDrive::Rested)
        return;
    activate(kSequenceRailsOff, false, now_ms, 0);
}

int Ssd1681::first_gate_under(BottomLeftCorner corner) const {
    const int gate =
        rotation_ == GlassRotation::Degrees270 ? kGlassWidth - 1 - corner.right_x : corner.top_y;
    return std::clamp(gate, 1, kGlassHeight);
}

bool Ssd1681::run_sequence(uint8_t sequence) {
    command_with(kDisplayUpdateControl2, &sequence, 1);
    command(kMasterActivation);
    return wait_busy();
}

bool Ssd1681::calculate_crc(uint16_t& out) {
    command(kCalculateCrc);
    if (!wait_busy()) return false;
    uint8_t crc[register_bytes(PanelRegister::Crc)]{};
    if (!read_register(PanelRegister::Crc, crc)) return false;
    out = static_cast<uint16_t>(crc[0] << 8 | crc[1]);
    return true;
}

void Ssd1681::command_with(uint8_t opcode, const uint8_t* bytes, size_t count) {
    command(opcode);
    gpio_.set(dc_pin_, true);
    send(bytes, count);
}

}

#include "hardware/parts/ssd1681/ssd1681.h"

#include <cstring>

#include "hardware/parts/ssd1681/opcodes.h"

namespace skyblip::parts {

namespace {
using namespace ssd1681;

void turn_block(const uint8_t* rows, uint8_t* gates) {
    uint32_t upper = 0;
    uint32_t lower = 0;
    for (size_t i = 0; i < 4; i++) {
        upper = (upper << 8) | rows[i * Ssd1681::kGlassStride];
        lower = (lower << 8) | rows[(i + 4) * Ssd1681::kGlassStride];
    }
    uint32_t swapped = (upper ^ (upper >> 7)) & 0x00AA00AAu;
    upper ^= swapped ^ (swapped << 7);
    swapped = (lower ^ (lower >> 7)) & 0x00AA00AAu;
    lower ^= swapped ^ (swapped << 7);
    swapped = (upper ^ (upper >> 14)) & 0x0000CCCCu;
    upper ^= swapped ^ (swapped << 14);
    swapped = (lower ^ (lower >> 14)) & 0x0000CCCCu;
    lower ^= swapped ^ (swapped << 14);
    swapped = (upper & 0xF0F0F0F0u) | ((lower >> 4) & 0x0F0F0F0Fu);
    lower = ((upper << 4) & 0xF0F0F0F0u) | (lower & 0x0F0F0F0Fu);
    upper = swapped;
    for (size_t k = 0; k < 4; k++) {
        gates[(7 - k) * Ssd1681::kGlassStride] = static_cast<uint8_t>(~(upper >> (24 - 8 * k)));
        gates[(3 - k) * Ssd1681::kGlassStride] = static_cast<uint8_t>(~(lower >> (24 - 8 * k)));
    }
}
}

void Ssd1681::begin() {
    gpio_.mode_output(dc_pin_);
    gpio_.mode_output(reset_pin_);
    gpio_.mode_input(busy_pin_, false);
    initialise_panel();
    glass_known_ = false;
    refreshing_ = false;
    asleep_ = false;
}

void Ssd1681::present(const ui::Canvas& canvas, ports::Refresh mode, uint32_t now_ms) {
    if (!drives(canvas)) return;
    ensure_awake();

    const bool full = mode == ports::Refresh::Full || !glass_known_;

    set_window(0, 0, kGlassWidth - 1, kGlassHeight - 1);
    command(kBorderWaveform);
    data(full ? kBorderFollowLut1 : kBorderVcom);
    const bool reink = !full && (mode == ports::Refresh::Redrive ||
                                 ++partials_since_reink_ >= kReinkPeriodPartials ||
                                 (fades_unpowered(panel_) && !rails_up_));
    if (full) {
        stage(canvas.data());
        write_bank(kWriteRamPrevious);
        partials_since_reink_ = 0;
    } else if (reink) {
        write_reink_previous(canvas.data());
        partials_since_reink_ = 0;
    } else {
        write_bank(kWriteRamPrevious);
        stage(canvas.data());
    }
    write_bank(kWriteRam);

    activate(full ? kSequenceFull : partial_sequence(), full, now_ms,
             full ? kReadyAfterFullMs : kReadyAfterPartialMs);
}

uint8_t Ssd1681::partial_sequence() const {
    return drive_ == ports::PanelDrive::Held ? kSequencePartialHeld : kSequencePartial;
}

void Ssd1681::paint_black(uint32_t now_ms) {
    ensure_awake();

    set_window(0, 0, kGlassWidth - 1, kGlassHeight - 1);
    command(kBorderWaveform);
    data(kBorderVcom);
    std::memset(shadow_, kRamWhite, sizeof(shadow_));
    write_bank(kWriteRamPrevious);
    std::memset(shadow_, kRamBlack, sizeof(shadow_));
    write_bank(kWriteRam);
    partials_since_reink_ = 0;

    activate(kSequenceWipe, false, now_ms, kReadyAfterPartialMs);
}

void Ssd1681::ensure_awake() {
    if (refreshing_) abort_refresh();
    if (!asleep_ && !transfer_failed_) return;
    initialise_panel();
    asleep_ = false;
}

void Ssd1681::activate(uint8_t sequence, bool full, uint32_t now_ms, uint32_t ready_floor_ms) {
    command(kDisplayUpdateControl2);
    data(sequence);
    command(kMasterActivation);
    if (transfer_failed_) {
        glass_known_ = false;
        rails_up_ = false;
        return;
    }
    rails_up_ =
        !(sequence & kSequenceDisablesAnalog) && (rails_up_ || (sequence & kSequenceEnablesAnalog));

    glass_known_ = true;
    refreshing_ = true;
    partial_refresh_ = !full;
    ready_at_ms_ = now_ms + ready_floor_ms;
    timeout_at_ms_ = now_ms + kBusyTimeoutMs;
}

bool Ssd1681::ready(uint32_t now_ms) {
    if (!refreshing_) return true;
    if (static_cast<int32_t>(now_ms - ready_at_ms_) < 0) return false;
    if (gpio_.get(busy_pin_)) {
        if (static_cast<int32_t>(now_ms - timeout_at_ms_) < 0) return false;
        initialise_panel();
        glass_known_ = false;
        refreshing_ = false;
        asleep_ = false;
        return true;
    }
    finish_refresh();
    return true;
}

uint32_t Ssd1681::ready_in_ms(uint32_t now_ms) const {
    const int32_t until_ms = static_cast<int32_t>(ready_at_ms_ - now_ms);
    return refreshing_ && until_ms > 0 ? static_cast<uint32_t>(until_ms) : 0;
}

bool Ssd1681::rest(uint32_t now_ms) {
    if (refreshing_ || asleep_ || !rails_up_) return false;
    activate(kSequenceRailsOff, false, now_ms, 0);
    return true;
}

void Ssd1681::power_off() {
    if (refreshing_) abort_refresh();
    if (!wait_busy()) glass_known_ = false;
    if (!asleep_) enter_sleep();
}

void Ssd1681::abort_refresh() {
    refreshing_ = false;
    if (wait_busy()) return;
    initialise_panel();
    asleep_ = false;
    glass_known_ = false;
}

void Ssd1681::set_backlight(ports::Backlight level) {
    if (backlight_ == nullptr) return;
    backlight_->set_duty_permille(backlight_duty_permille(level));
}

void Ssd1681::initialise_panel() {
    transfer_failed_ = false;
    rails_up_ = false;
    gpio_.set(reset_pin_, true);
    gpio_.set(reset_pin_, false);
    delay_.wait_at_least_us(epd::kResetHoldUs);
    gpio_.set(reset_pin_, true);
    delay_.wait_at_least_us(epd::kResetHoldUs);
    wait_busy();

    command(kSoftwareReset);
    wait_busy();

    scan_gates(kGlassHeight);

    command(kDataEntryMode);
    data(0x03);

    set_window(0, 0, kGlassWidth - 1, kGlassHeight - 1);

    command(kBorderWaveform);
    data(kBorderFollowLut1);

    command(kTemperatureSensorControl);
    data(kInternalTemperatureSensor);

    set_cursor(0, 0);
    wait_busy();
}

void Ssd1681::finish_refresh() { refreshing_ = false; }

void Ssd1681::enter_sleep() {
    command(kDeepSleep);
    data(kDeepSleepRetainRam);
    asleep_ = true;
    rails_up_ = false;
}

void Ssd1681::command(uint8_t opcode) {
    gpio_.set(dc_pin_, false);
    send(&opcode, 1);
}

void Ssd1681::data(uint8_t byte) {
    gpio_.set(dc_pin_, true);
    send(&byte, 1);
}

void Ssd1681::write_bank(uint8_t opcode) {
    set_cursor(0, 0);
    command(opcode);
    gpio_.set(dc_pin_, true);
    send(shadow_, kGlassBytes);
}

void Ssd1681::send(const uint8_t* bytes, size_t count) {
    if (transfer_failed_) return;
    spi_.select(true);
    if (!spi_.transfer(bytes, nullptr, count)) transfer_failed_ = true;
    spi_.select(false);
}

void Ssd1681::stage(const uint8_t* canvas_bytes) {
    if (rotation_ == GlassRotation::Degrees0) {
        for (size_t i = 0; i < kGlassBytes; i++)
            shadow_[i] = static_cast<uint8_t>(~canvas_bytes[i]);
    } else {
        for (size_t band = 0; band < kGlassStride; band++)
            for (size_t column = 0; column < kGlassStride; column++)
                turn_block(canvas_bytes + band * 8 * kGlassStride + column,
                           shadow_ + (kGlassHeight - 8 - column * 8) * kGlassStride + band);
    }
}

void Ssd1681::write_reink_previous(const uint8_t* canvas_bytes) {
    stage(canvas_bytes);
    invert_shadow();
    write_bank(kWriteRamPrevious);
    invert_shadow();
}

void Ssd1681::invert_shadow() {
    for (uint8_t& byte : shadow_) byte = static_cast<uint8_t>(~byte);
}

void Ssd1681::set_window(int x0, int y0, int x1, int y1) {
    command(kSetRamXRange);
    data(static_cast<uint8_t>(x0 / 8));
    data(static_cast<uint8_t>(x1 / 8));
    command(kSetRamYRange);
    data(static_cast<uint8_t>(y0));
    data(static_cast<uint8_t>(y0 >> 8));
    data(static_cast<uint8_t>(y1));
    data(static_cast<uint8_t>(y1 >> 8));
}

void Ssd1681::scan_gates(int gates) {
    const int last = gates - 1;
    command(kDriverOutputControl);
    data(static_cast<uint8_t>(last));
    data(static_cast<uint8_t>(last >> 8));
    data(0x00);
}

void Ssd1681::set_cursor(int x, int y) {
    command(kSetRamXCounter);
    data(static_cast<uint8_t>(x / 8));
    command(kSetRamYCounter);
    data(static_cast<uint8_t>(y));
    data(static_cast<uint8_t>(y >> 8));
}

bool Ssd1681::wait_busy(uint32_t max_spins) {
    for (uint32_t i = 0; i < max_spins; i++) {
        if (!gpio_.get(busy_pin_)) return true;
    }
    return false;
}

}

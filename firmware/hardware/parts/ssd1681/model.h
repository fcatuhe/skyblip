#ifndef SKYBLIP_HARDWARE_MODEL_SSD1681_H
#define SKYBLIP_HARDWARE_MODEL_SSD1681_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "hardware/io/io.h"
#include "hardware/parts/ssd1681/panel.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "ports/clock.h"
#include "ui/canvas.h"

namespace skyblip::models {

class Ssd1681 : public io::Spi,
                public io::HalfDuplexSpi,
                public io::Gpio,
                public io::Delay,
                public io::Pwm {
   public:
    int dc_pin{0}, reset_pin{1}, busy_pin{2};

    static constexpr uint32_t kPartialBusyMs = 500;
    static constexpr uint32_t kFullBusyMs = 2600;
    static constexpr uint32_t kPowerDownMs = 140;
    static constexpr size_t kLutBytes = 153;
    static constexpr int kWarmestTableCelsius = 50;

    static constexpr uint32_t kResetLowFloorUs = 10000;
    static constexpr int kGates = parts::Ssd1681::kGlassHeight;

    void attach_clock(const ports::Clock& clock) { clock_ = &clock; }

    bool refreshing() const {
        if (clock_ == nullptr || refresh_span_ms_ == 0) return false;
        return clock_->milliseconds() - refresh_since_ms_ < refresh_span_ms_;
    }

    void set(int pin, bool level) override {
        if (pin == dc_pin) {
            if (level && !dc_high_ && selected_ && !released_) data_line_contentions++;
            dc_high_ = level;
        }
        if (pin == reset_pin) {
            if (!level && reset_level_) reset_low_since_us_ = elapsed_us;
            if (level && !reset_level_) release_reset();
            reset_level_ = level;
        }
    }
    bool get(int pin) override {
        if (pin != busy_pin) return false;
        return busy_stuck || refreshing();
    }
    void mode_output(int) override {}
    void mode_input(int, bool) override {}
    void wait_at_least_us(uint32_t hold_us) override { elapsed_us += hold_us; }
    void set_duty_permille(uint16_t permille) override {
        backlight_permille = permille > 1000 ? 1000 : permille;
        backlight = backlight_permille > 0;
    }

    void select(bool on) override { selected_ = on; }
    bool transfer(const uint8_t* tx, uint8_t* rx, size_t bytes) override {
        if (transfers_before_failure == 0 && failures_before_recovery != 0) {
            if (failures_before_recovery > 0) failures_before_recovery--;
            if (rx) std::fill_n(rx, bytes, uint8_t{0xFF});
            return false;
        }
        if (transfers_before_failure > 0) transfers_before_failure--;
        transfers++;
        for (size_t i = 0; i < bytes; i++) {
            uint8_t byte = tx ? tx[i] : 0;
            if (rx) rx[i] = 0;
            if (!dc_high_) {
                if (refreshing()) commands_while_busy++;
                commands.push_back(byte);
                if (programs_otp(byte)) otp_commands++;
                data_index_ = 0;
                if (byte == kSoftwareReset) scanned_gates = kGates;
                if (byte == kWriteRam) ram.clear();
                if (byte == kWriteRamPrevious) ram_previous.clear();
                if (byte == kDeepSleep) {
                    powered = false;
                    rails_on = false;
                    deep_sleeps++;
                }
                if (byte == kCalculateCrc) crc_ = lut_crc();
                if (byte == kMasterActivation) {
                    load(sequence_);
                    rails_on =
                        powered && (sequence_ & kEnableAnalog) && !(sequence_ & kDisableAnalog);
                    if (sequence_ & kDisplay) {
                        present_count++;
                        if (clock_ != nullptr) {
                            refresh_since_ms_ = clock_->milliseconds();
                            refresh_span_ms_ =
                                (last_full ? kFullBusyMs : partial_busy_ms()) + cold_table_ms();
                        }
                        if (powered) rasterise();
                        inverted_displays.push_back(banks_inverted());
                    }
                }
                pending_opcode_ = byte;
            } else {
                if (pending_opcode_ == kWriteRam) ram.push_back(byte);
                if (pending_opcode_ == kWriteRamPrevious) ram_previous.push_back(byte);
                if (pending_opcode_ == kDisplayUpdateControl2) {
                    sequence_ = byte;
                    sequences.push_back(byte);
                    if (byte & kDisplay) last_full = !(byte & kLoadLutMode2);
                }
                if (pending_opcode_ == kDriverOutputControl) scan(byte);
                if (pending_opcode_ == kBorderWaveform) border = byte;
                if (pending_opcode_ == kWriteVcom) vcom = byte;
                if (pending_opcode_ == kWriteTemperature && data_index_ < 2)
                    temperature_[data_index_] = byte;
                if (pending_opcode_ == kWriteLut && data_index_ < lut.size())
                    lut[data_index_] = byte;
                data_index_++;
            }
        }
        return true;
    }

    bool release() override {
        released_ = true;
        return true;
    }

    bool read(uint8_t* out, size_t bytes) override {
        const bool turned = released_;
        released_ = false;
        if (!turned || !dc_high_ || !selected_) return false;
        register_reads++;
        for (size_t i = 0; i < bytes; i++) out[i] = register_byte(i);
        return true;
    }

    bool saw_command(uint8_t opcode) const {
        return std::any_of(commands.begin(), commands.end(),
                           [opcode](uint8_t seen) { return seen == opcode; });
    }

    const parts::Ssd1681Glass& framebuffer() const { return panel_; }

    bool save_pgm(const char* path) const {
        FILE* file = std::fopen(path, "wb");
        if (!file) return false;
        std::fprintf(file, "P5\n%d %d\n255\n", parts::Ssd1681::kGlassWidth,
                     parts::Ssd1681::kGlassHeight);
        for (int y = 0; y < parts::Ssd1681::kGlassHeight; y++)
            for (int x = 0; x < parts::Ssd1681::kGlassWidth; x++) {
                uint8_t shade = panel_.get_pixel(x, y) ? 0 : 255;
                std::fwrite(&shade, 1, 1, file);
            }
        std::fclose(file);
        return true;
    }

    parts::PanelId panel_id{};
    uint8_t otp_vcom_mode1{0x50};
    uint8_t otp_vcom_mode2{0x3C};
    int8_t sensed_celsius{22};
    uint32_t cold_table_ms_per_celsius{0};
    uint8_t vcom{0};
    std::array<uint8_t, kLutBytes> lut{};
    int register_reads{0};
    int data_line_contentions{0};
    int otp_commands{0};
    int lut_loads{0};

    std::vector<uint8_t> commands;
    std::vector<uint8_t> sequences;
    std::vector<uint8_t> ram;
    std::vector<uint8_t> ram_previous;
    std::vector<bool> inverted_displays;
    int reset_pulses{0};
    int short_resets{0};
    uint64_t reset_low_us{0};
    uint64_t elapsed_us{0};
    int present_count{0};
    int transfers{0};
    int transfers_before_failure{-1};
    int failures_before_recovery{-1};
    int deep_sleeps{0};
    int commands_while_busy{0};
    bool busy_stuck{false};
    bool powered{true};
    bool rails_on{false};
    uint8_t border{0};
    int scanned_gates{kGates};
    std::array<int, kGates> gate_drives{};
    uint16_t backlight_permille{0};
    bool backlight{false};
    bool last_full{true};

   private:
    static constexpr uint8_t kDriverOutputControl = 0x01;
    static constexpr uint8_t kSoftwareReset = 0x12;
    static constexpr uint8_t kWriteTemperature = 0x1A;
    static constexpr uint8_t kReadTemperature = 0x1B;
    static constexpr uint8_t kWriteVcom = 0x2C;
    static constexpr uint8_t kReadDisplayOption = 0x2D;
    static constexpr uint8_t kReadUserId = 0x2E;
    static constexpr uint8_t kReadStatus = 0x2F;
    static constexpr uint8_t kWriteLut = 0x32;
    static constexpr uint8_t kCalculateCrc = 0x34;
    static constexpr uint8_t kReadCrc = 0x35;
    static constexpr uint8_t kStatusChipId = 0x01;
    static constexpr uint8_t kSenseTemperature = 0x20;
    static constexpr uint8_t kLoadLut = 0x10;
    static constexpr uint8_t kWriteRam = 0x24;
    static constexpr uint8_t kWriteRamPrevious = 0x26;
    static constexpr uint8_t kMasterActivation = 0x20;
    static constexpr uint8_t kDisplayUpdateControl2 = 0x22;
    static constexpr uint8_t kBorderWaveform = 0x3C;
    static constexpr uint8_t kDeepSleep = 0x10;
    static constexpr uint8_t kEnableAnalog = 0x40;
    static constexpr uint8_t kLoadLutMode2 = 0x08;
    static constexpr uint8_t kDisplay = 0x04;
    static constexpr uint8_t kDisableAnalog = 0x02;

    static constexpr bool programs_otp(uint8_t opcode) {
        return opcode == 0x08 || opcode == 0x2A || opcode == 0x30 || opcode == 0x36 ||
               opcode == 0x37 || opcode == 0x38 || opcode == 0x39;
    }

    void scan(uint8_t byte) {
        if (data_index_ == 0) mux_low_ = byte;
        if (data_index_ == 1) scanned_gates = ((byte & 0x01) << 8 | mux_low_) + 1;
    }

    void load(uint8_t sequence) {
        if (sequence & kSenseTemperature) {
            temperature_[0] = static_cast<uint8_t>(sensed_celsius);
            temperature_[1] = 0;
        }
        if (!(sequence & kLoadLut)) return;
        lut_loads++;
        lut_celsius_ = static_cast<int8_t>(temperature_[0]);
        const bool mode2 = (sequence & kLoadLutMode2) != 0;
        vcom = mode2 ? otp_vcom_mode2 : otp_vcom_mode1;
        lut.fill(static_cast<uint8_t>((mode2 ? 0x20 : 0x10) + temperature_[0]));
    }

    uint16_t lut_crc() const {
        uint16_t crc = 0xFFFF;
        for (const uint8_t byte : lut) crc = static_cast<uint16_t>((crc << 5) ^ (crc >> 11) ^ byte);
        return crc;
    }

    uint8_t register_byte(size_t at) const {
        switch (pending_opcode_) {
            case kReadDisplayOption:
                if (at == 1) return vcom;
                return at < parts::kPanelIdBytes2d ? panel_id.register_2d[at] : 0;
            case kReadUserId: return at < parts::kPanelIdBytes2e ? panel_id.register_2e[at] : 0;
            case kReadStatus: return kStatusChipId;
            case kReadTemperature: return at < 2 ? temperature_[at] : 0;
            case kReadCrc: return static_cast<uint8_t>(at == 0 ? crc_ >> 8 : crc_);
            default: return 0xFF;
        }
    }

    void release_reset() {
        reset_low_us = elapsed_us - reset_low_since_us_;
        if (reset_low_us < kResetLowFloorUs) {
            short_resets++;
            return;
        }
        reset_pulses++;
        powered = true;
        rails_on = false;
        refresh_span_ms_ = 0;
        scanned_gates = kGates;
        vcom = 0;
        temperature_ = {0x7F, 0xF0};
    }

    uint32_t partial_busy_ms() const {
        return (sequence_ & kDisableAnalog) ? kPartialBusyMs : kPartialBusyMs - kPowerDownMs;
    }

    uint32_t cold_table_ms() const {
        return cold_table_ms_per_celsius *
               static_cast<uint32_t>(std::max(0, kWarmestTableCelsius - lut_celsius_));
    }

    bool banks_inverted() const {
        if (ram.size() != ram_previous.size() || ram.empty()) return false;
        for (size_t i = 0; i < ram.size(); i++)
            if (ram_previous[i] != static_cast<uint8_t>(~ram[i])) return false;
        return true;
    }

    void rasterise() {
        if (ram.size() < parts::Ssd1681::kGlassBytes) return;
        const int gates = std::min(scanned_gates, kGates);
        uint8_t* out = panel_.data();
        for (size_t i = 0; i < static_cast<size_t>(gates) * parts::Ssd1681::kGlassStride; i++)
            out[i] = static_cast<uint8_t>(~ram[i]);
        for (int gate = 0; gate < gates; gate++) gate_drives[static_cast<size_t>(gate)]++;
    }

    const ports::Clock* clock_{nullptr};
    uint32_t refresh_since_ms_{0};
    uint32_t refresh_span_ms_{0};
    parts::Ssd1681Glass panel_{};
    uint8_t sequence_{0};
    bool dc_high_{false};
    bool selected_{false};
    bool released_{false};
    bool reset_level_{true};
    uint64_t reset_low_since_us_{0};
    uint8_t pending_opcode_{0};
    uint8_t mux_low_{0};
    size_t data_index_{0};
    std::array<uint8_t, 2> temperature_{0x7F, 0xF0};
    int8_t lut_celsius_{kWarmestTableCelsius};
    uint16_t crc_{0};
};

}

#endif

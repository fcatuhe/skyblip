#ifndef SKYBLIP_HARDWARE_MODEL_SH1106_H
#define SKYBLIP_HARDWARE_MODEL_SH1106_H

#include <cstddef>
#include <cstdint>

#include "hardware/io/io.h"

namespace skyblip::models {

class Sh1106 : public io::I2c {
   public:
    static constexpr uint8_t kAddress = 0x3C;
    static constexpr int kRamColumns = 132;
    static constexpr int kPages = 8;
    static constexpr int kGlassColumns = 128;
    static constexpr int kGlassRows = 64;
    static constexpr int kGlassFirstColumn = 2;
    static constexpr int kNever = -1;

    Sh1106() { power_on_reset(); }

    void power_on_reset() {
        uint8_t noise = 0xA5;
        for (auto& page_columns : ram)
            for (uint8_t& column_byte : page_columns) {
                column_byte = noise;
                noise = static_cast<uint8_t>(noise * 5 + 1);
            }
        contrast = 0x80;
        multiplex = 63;
        display_offset = 0;
        start_line = 0;
        clock = 0x50;
        page = 0;
        column = 0;
        display_on = false;
        dc_dc_on = true;
        segment_reversed = false;
        com_reversed = false;
        inverted = false;
        all_points_on = false;
        unknown_commands = 0;
        pending_ = 0;
    }

    bool write(uint8_t address, const uint8_t* data, size_t bytes) override {
        if (address != bus_address || !answers || refuses_this_write()) return false;
        writes++;
        if (bytes == 0) return true;
        if (data[0] == kControlData) {
            if (bytes - 1 > largest_data_bytes) largest_data_bytes = bytes - 1;
            for (size_t i = 1; i < bytes; i++) store(data[i]);
        } else if (data[0] == kControlCommands) {
            for (size_t i = 1; i < bytes; i++) execute(data[i]);
        } else {
            unknown_commands++;
        }
        return true;
    }

    bool read(uint8_t address, uint8_t* out, size_t bytes) override {
        if (address != bus_address || !answers) return false;
        for (size_t i = 0; i < bytes; i++)
            out[i] = static_cast<uint8_t>((display_on ? 0 : 1 << 6) | status_low_bits);
        return true;
    }

    bool lit(int x, int y) const {
        if (!display_on || !dc_dc_on) return false;
        if (all_points_on) return true;
        return ram_pixel(x, y) != inverted;
    }

    bool ram_pixel(int x, int y) const {
        const int ram_column = kGlassFirstColumn + x;
        return ((ram[y / 8][ram_column] >> (y % 8)) & 1) != 0;
    }

    int lit_pixels() const {
        int count = 0;
        for (int y = 0; y < kGlassRows; y++)
            for (int x = 0; x < kGlassColumns; x++) count += lit(x, y) ? 1 : 0;
        return count;
    }

    uint8_t ram[kPages][kRamColumns]{};
    uint8_t bus_address{kAddress};
    uint8_t status_low_bits{0x08};
    uint8_t contrast{0};
    uint8_t multiplex{0};
    uint8_t display_offset{0};
    uint8_t start_line{0};
    uint8_t clock{0};
    int page{0};
    int column{0};
    bool display_on{false};
    bool dc_dc_on{false};
    bool segment_reversed{false};
    bool com_reversed{false};
    bool inverted{false};
    bool all_points_on{false};
    bool answers{true};
    int writes_until_refusal{kNever};
    int most_pixels_lit_at_switch_on{0};
    int unknown_commands{0};
    int writes{0};
    size_t largest_data_bytes{0};

   private:
    static constexpr uint8_t kControlCommands = 0x00;
    static constexpr uint8_t kControlData = 0x40;

    bool refuses_this_write() {
        if (writes_until_refusal == kNever) return false;
        if (writes_until_refusal > 0) {
            writes_until_refusal--;
            return false;
        }
        writes_until_refusal = kNever;
        return true;
    }

    void store(uint8_t value) {
        if (column >= kRamColumns) return;
        ram[page][column++] = value;
    }

    void execute(uint8_t byte) {
        if (pending_ != 0) {
            const uint8_t command = pending_;
            pending_ = 0;
            set_operand(command, byte);
            return;
        }
        if (byte <= 0x0F) {
            column = (column & 0xF0) | byte;
        } else if (byte <= 0x1F) {
            column = (column & 0x0F) | (byte & 0x0F) << 4;
        } else if (byte >= 0x40 && byte <= 0x7F) {
            start_line = byte & 0x3F;
        } else if (byte >= 0xB0 && byte <= 0xB7) {
            page = byte & 0x07;
        } else {
            execute_single(byte);
        }
    }

    void execute_single(uint8_t byte) {
        switch (byte) {
            case 0xA0:
            case 0xA1: segment_reversed = byte == 0xA1; break;
            case 0xA4:
            case 0xA5: all_points_on = byte == 0xA5; break;
            case 0xA6:
            case 0xA7: inverted = byte == 0xA7; break;
            case 0xAE: display_on = false; break;
            case 0xAF: switch_on(); break;
            case 0xC0:
            case 0xC8: com_reversed = byte == 0xC8; break;
            case 0xE3: break;
            case 0x81:
            case 0xA8:
            case 0xAD:
            case 0xD3:
            case 0xD5:
            case 0xD9:
            case 0xDA:
            case 0xDB: pending_ = byte; break;
            default: unknown_commands++; break;
        }
    }

    void set_operand(uint8_t command, uint8_t operand) {
        switch (command) {
            case 0x81: contrast = operand; break;
            case 0xA8: multiplex = operand; break;
            case 0xAD: dc_dc_on = operand == 0x8B; break;
            case 0xD3: display_offset = operand; break;
            case 0xD5: clock = operand; break;
            default: break;
        }
    }

    void switch_on() {
        display_on = true;
        const int pixels = lit_pixels();
        if (pixels > most_pixels_lit_at_switch_on) most_pixels_lit_at_switch_on = pixels;
    }

    uint8_t pending_{0};
};

}

#endif

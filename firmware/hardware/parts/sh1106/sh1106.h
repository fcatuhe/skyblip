#ifndef SKYBLIP_HARDWARE_PARTS_SH1106_SH1106_H
#define SKYBLIP_HARDWARE_PARTS_SH1106_SH1106_H

#include <cstddef>
#include <cstdint>

#include "core/util/result.h"
#include "hardware/io/io.h"

namespace skyblip::parts {

class Sh1106 {
   public:
    static constexpr uint8_t kAddressPrimary = 0x3C;
    static constexpr uint8_t kAddressAlternate = 0x3D;

    static constexpr int kColumns = 128;
    static constexpr int kRows = 64;
    static constexpr int kPages = kRows / 8;
    static constexpr size_t kFramebufferBytes = size_t{kColumns} * kPages;

    static constexpr uint8_t kContrastNormal = 0x80;
    static constexpr uint8_t kContrastDimmed = 0x08;

    explicit Sh1106(io::I2c& bus) : bus_(bus) {}

    Status begin();
    bool present(const uint8_t* framebuffer_1024b);
    [[nodiscard]] bool set_contrast(uint8_t contrast);
    [[nodiscard]] bool sleep();
    [[nodiscard]] bool wake();

    uint8_t address() const { return address_; }
    bool awake() const { return awake_; }

   private:
    static constexpr uint8_t kControlCommands = 0x00;
    static constexpr uint8_t kControlData = 0x40;

    static constexpr uint8_t kCommandColumnLow = 0x00;
    static constexpr uint8_t kCommandColumnHigh = 0x10;
    static constexpr uint8_t kCommandStartLine0 = 0x40;
    static constexpr uint8_t kCommandContrast = 0x81;
    static constexpr uint8_t kCommandSegmentRemapReversed = 0xA1;
    static constexpr uint8_t kCommandShowRam = 0xA4;
    static constexpr uint8_t kCommandNotInverted = 0xA6;
    static constexpr uint8_t kCommandMultiplex = 0xA8;
    static constexpr uint8_t kCommandDcDc = 0xAD;
    static constexpr uint8_t kCommandDisplayOff = 0xAE;
    static constexpr uint8_t kCommandDisplayOn = 0xAF;
    static constexpr uint8_t kCommandPage = 0xB0;
    static constexpr uint8_t kCommandComScanReversed = 0xC8;
    static constexpr uint8_t kCommandDisplayOffset = 0xD3;
    static constexpr uint8_t kCommandClockDivide = 0xD5;
    static constexpr uint8_t kCommandPrecharge = 0xD9;
    static constexpr uint8_t kCommandComPins = 0xDA;
    static constexpr uint8_t kCommandVcomDeselect = 0xDB;

    static constexpr uint8_t kClockDefault = 0x50;
    static constexpr uint8_t kDcDcOn = 0x8B;
    static constexpr uint8_t kPrechargeDefault = 0x22;
    static constexpr uint8_t kComPinsAlternating = 0x12;
    static constexpr uint8_t kVcomDefault = 0x35;

    static constexpr uint8_t kFirstVisibleColumn = 2;
    static constexpr size_t kDataChunkBytes = 32;
    static constexpr uint8_t kQmc6310ChipId = 0x80;

    bool is_display(uint8_t address) const;
    bool bring_up();
    bool ensure_ready() { return ready_ || bring_up(); }
    bool push(const uint8_t* framebuffer);
    bool push_page(size_t page, const uint8_t* columns);
    bool command(uint8_t code);
    bool sent(bool acknowledged);

    io::I2c& bus_;
    uint8_t address_{0};
    uint8_t contrast_{kContrastNormal};
    bool ready_{false};
    bool awake_{true};
};

}

#endif

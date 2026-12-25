#include "hardware/parts/sh1106/sh1106.h"

#include <algorithm>

namespace skyblip::parts {

Status Sh1106::begin() {
    contrast_ = kContrastNormal;
    awake_ = true;
    return bring_up() ? Status::Ok : Status::Down;
}

bool Sh1106::bring_up() {
    ready_ = false;
    address_ = is_display(kAddressPrimary)     ? kAddressPrimary
               : is_display(kAddressAlternate) ? kAddressAlternate
                                               : 0;
    if (address_ == 0) return false;

    const uint8_t setup[] = {
        kControlCommands,
        kCommandDisplayOff,
        kCommandClockDivide,
        kClockDefault,
        kCommandMultiplex,
        kRows - 1,
        kCommandDisplayOffset,
        0,
        kCommandStartLine0,
        kCommandDcDc,
        kDcDcOn,
        kCommandSegmentRemapReversed,
        kCommandComScanReversed,
        kCommandComPins,
        kComPinsAlternating,
        kCommandPrecharge,
        kPrechargeDefault,
        kCommandVcomDeselect,
        kVcomDefault,
        kCommandContrast,
        contrast_,
        kCommandShowRam,
        kCommandNotInverted,
    };
    if (!bus_.write(address_, setup, sizeof(setup))) return false;
    if (!push(nullptr)) return false;
    if (awake_ && !command(kCommandDisplayOn)) return false;
    ready_ = true;
    return true;
}

bool Sh1106::present(const uint8_t* framebuffer_1024b) {
    if (framebuffer_1024b == nullptr || !ensure_ready()) return false;
    return sent(push(framebuffer_1024b));
}

bool Sh1106::set_contrast(uint8_t contrast) {
    contrast_ = contrast;
    if (!ready_) return bring_up();
    const uint8_t bytes[] = {kControlCommands, kCommandContrast, contrast};
    return sent(bus_.write(address_, bytes, sizeof(bytes)));
}

bool Sh1106::sleep() {
    awake_ = false;
    return ready_ ? sent(command(kCommandDisplayOff)) : bring_up();
}

bool Sh1106::wake() {
    awake_ = true;
    return ready_ ? sent(command(kCommandDisplayOn)) : bring_up();
}

bool Sh1106::is_display(uint8_t address) const {
    const uint8_t pointer = 0;
    uint8_t answer = 0;
    return bus_.write(address, &pointer, 1) && bus_.read(address, &answer, 1) &&
           answer != kQmc6310ChipId;
}

bool Sh1106::push(const uint8_t* framebuffer) {
    for (size_t page = 0; page < kPages; page++) {
        const uint8_t* columns = framebuffer == nullptr ? nullptr : framebuffer + page * kColumns;
        if (!push_page(page, columns)) return false;
    }
    return true;
}

bool Sh1106::push_page(size_t page, const uint8_t* columns) {
    const uint8_t position[] = {
        kControlCommands,
        static_cast<uint8_t>(kCommandPage | page),
        kCommandColumnLow | kFirstVisibleColumn,
        kCommandColumnHigh,
    };
    if (!bus_.write(address_, position, sizeof(position))) return false;

    for (size_t column = 0; column < kColumns; column += kDataChunkBytes) {
        uint8_t chunk[1 + kDataChunkBytes] = {kControlData};
        if (columns != nullptr) std::copy_n(columns + column, kDataChunkBytes, chunk + 1);
        if (!bus_.write(address_, chunk, sizeof(chunk))) return false;
    }
    return true;
}

bool Sh1106::command(uint8_t code) {
    const uint8_t bytes[] = {kControlCommands, code};
    return bus_.write(address_, bytes, sizeof(bytes));
}

bool Sh1106::sent(bool acknowledged) {
    ready_ = acknowledged;
    return acknowledged;
}

}

#include "core/power/retained.h"

namespace skyblip::power {

namespace {

// INFO: fc 28nov26 a power-on clears GPREGRET2, and the magic reads anything else as nothing
constexpr uint8_t kMagic = 0xc0;
constexpr uint8_t kMagicMask = 0xe0;
constexpr uint8_t kFlatOnGlassBit = 0x01;
constexpr uint8_t kWentDarkFlatBit = 0x02;
constexpr uint8_t kLowOnGlassBit = 0x04;
constexpr uint8_t kUnderwayShift = 3;
constexpr uint8_t kUnderwayMask = 0x18;

static_assert((kMagicMask &
               (kFlatOnGlassBit | kWentDarkFlatBit | kLowOnGlassBit | kUnderwayMask)) == 0,
              "no payload bit overlaps the magic");
static_assert((0xa8 & kMagicMask) != kMagic,
              "the byte of the images before Underway, magic 0xa8, reads as nothing");

}  // namespace

uint8_t encode(const Retained& retained) {
    uint8_t bits = 0;
    if (retained.cell_on_glass == CellOnGlass::Flat) bits |= kFlatOnGlassBit;
    if (retained.cell_on_glass == CellOnGlass::Low) bits |= kLowOnGlassBit;
    if (retained.went_dark_flat) bits |= kWentDarkFlatBit;
    bits |= static_cast<uint8_t>(static_cast<uint8_t>(retained.underway) << kUnderwayShift);
    return bits == 0 ? 0 : static_cast<uint8_t>(kMagic | bits);
}

Retained decode(uint8_t byte) {
    Retained retained{};
    if ((byte & kMagicMask) != kMagic) return retained;
    if (byte & kFlatOnGlassBit)
        retained.cell_on_glass = CellOnGlass::Flat;
    else if (byte & kLowOnGlassBit)
        retained.cell_on_glass = CellOnGlass::Low;
    retained.went_dark_flat = (byte & kWentDarkFlatBit) != 0;
    const uint8_t underway = static_cast<uint8_t>((byte & kUnderwayMask) >> kUnderwayShift);
    if (underway <= static_cast<uint8_t>(Underway::Charging))
        retained.underway = static_cast<Underway>(underway);
    return retained;
}

}  // namespace skyblip::power

#ifndef SKYBLIP_CORE_STORE_SECTOR_H
#define SKYBLIP_CORE_STORE_SECTOR_H

#include <cstdint>

#include "core/util/result.h"

namespace skyblip::store {

constexpr uint16_t kSectorMagic = 0x5342;
constexpr uint8_t kSectorVersion = 2;

constexpr uint32_t kSectorHeaderBytes = 16;

constexpr uint32_t kSectorEraseCostMs = 42;
constexpr uint32_t kSlotWriteCostMs = 2;
constexpr uint32_t kPageWriteCostMs = kSlotWriteCostMs + 1;
constexpr uint32_t kPageBytes = 256;

constexpr uint8_t kSectorFlagSessionStart = 1u << 0;

enum class SectorOwner : uint8_t { None = 0, Flights = 1, Diagnostics = 2 };

struct SectorHeader {
    uint32_t sequence{0};
    uint32_t session_id{0};
    SectorOwner owner{SectorOwner::None};
    uint8_t version{kSectorVersion};
    uint8_t record_bytes{0};
    bool session_start{false};
};

void encode_sector_header(const SectorHeader& header, uint8_t* out);

Status decode_sector_header(const uint8_t* raw, SectorHeader& out);

bool erased(const uint8_t* raw, uint32_t bytes);

}

#endif

#ifndef SKYBLIP_PORTS_FLASH_REGION_H
#define SKYBLIP_PORTS_FLASH_REGION_H

#include <cstdint>

#include "core/util/result.h"

namespace skyblip::ports {

class FlashRegion {
   public:
    virtual ~FlashRegion() = default;

    virtual bool ready() const = 0;

    virtual uint32_t sector_bytes() const = 0;
    virtual uint32_t sector_count() const = 0;

    virtual Status read(uint32_t offset, uint8_t* out, uint32_t bytes) = 0;
    virtual Status write(uint32_t offset, const uint8_t* data, uint32_t bytes) = 0;
    virtual Status erase_sector(uint32_t index) = 0;
};

}

#endif

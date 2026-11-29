#ifndef SKYBLIP_CORE_DFU_BOOTLOADER_KEYS_H
#define SKYBLIP_CORE_DFU_BOOTLOADER_KEYS_H

#include "core/dfu/image.h"
#include "ports/dfu.h"

namespace skyblip::dfu {

bool find_bootloader_keys(ImageReader& bootloader, ports::BootloaderKeys& out);

}

#endif

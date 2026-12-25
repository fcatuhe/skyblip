#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_BLUETOOTH_TAG_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_BLUETOOTH_TAG_H
#if defined(__ZEPHYR__)

#if defined(CONFIG_SOC_FAMILY_ESPRESSIF_ESP32)
#include "hardware/platform/zephyr/device_id.h"
#else
#include <hal/nrf_ficr.h>
#endif

#include <cstdint>

namespace skyblip::platform::zephyr {

inline uint16_t bluetooth_tag() {
#if defined(CONFIG_SOC_FAMILY_ESPRESSIF_ESP32)
    const identity::DeviceId id = device_id();
    return static_cast<uint16_t>(id[id.size() - 2] << 8 | id[id.size() - 1]);
#else
    return static_cast<uint16_t>(nrf_ficr_deviceaddr_get(NRF_FICR, 0) & 0xFFFFu);
#endif
}

}
#endif
#endif

#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_DEVICE_ID_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_DEVICE_ID_H
#if defined(__ZEPHYR__)

#if defined(CONFIG_SOC_FAMILY_ESPRESSIF_ESP32)
#include <zephyr/drivers/hwinfo.h>
#else
#include <hal/nrf_ficr.h>
#endif

#include <cstddef>
#include <cstdint>

#include "core/identity/messages.h"

namespace skyblip::platform::zephyr {

#if defined(CONFIG_SOC_FAMILY_ESPRESSIF_ESP32)
inline constexpr size_t kHardwareIdBytes = 6;

inline identity::DeviceId device_id() {
    identity::DeviceId id{};
    (void)hwinfo_get_device_id(id.data() + id.size() - kHardwareIdBytes, kHardwareIdBytes);
    return id;
}
#else
inline constexpr size_t kHardwareIdBytes = identity::kDeviceIdBytes;

inline identity::DeviceId device_id() {
    identity::DeviceId id{};
    const uint32_t words[] = {nrf_ficr_deviceid_get(NRF_FICR, 1),
                              nrf_ficr_deviceid_get(NRF_FICR, 0)};
    for (int word = 0; word < 2; word++)
        for (int byte = 0; byte < 4; byte++)
            id[word * 4 + byte] = static_cast<uint8_t>(words[word] >> (24 - 8 * byte));
    return id;
}
#endif

}
#endif
#endif

#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_CENTRAL_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_CENTRAL_H
#if defined(__ZEPHYR__)

#include <cstdint>

#include "core/bus/bus.h"
#include "core/events/central.h"
#include "core/events/link.h"
#include "ports/central.h"

namespace skyblip::platform::zephyr {

class Central : public ports::Central {
   public:
    Status scan(const ports::ScanDuty& duty, const char* name_prefix) override;
    void stop_scan() override;
    Status connect(const events::BluetoothAddress& address, const ports::ScanDuty& duty) override;
    void disconnect() override;
    Status write(ConstByteSpan bytes) override;

    void deliver_to(bus::GoBus& bus);
};

Central& central();

}
#endif
#endif

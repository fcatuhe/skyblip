#ifndef SKYBLIP_PORTS_CENTRAL_H
#define SKYBLIP_PORTS_CENTRAL_H

#include <cstdint>

#include "core/events/central.h"
#include "core/util/result.h"
#include "core/util/span.h"

namespace skyblip::ports {

struct ScanDuty {
    uint32_t window_us;
    uint32_t period_us;
};

class Central {
   public:
    virtual ~Central() = default;

    virtual Status scan(const ScanDuty& duty, const char* name_prefix) = 0;
    virtual void stop_scan() = 0;

    virtual Status connect(const events::BluetoothAddress& address, const ScanDuty& duty) = 0;
    virtual void disconnect() = 0;

    virtual Status write(ConstByteSpan bytes) = 0;
};

}

#endif

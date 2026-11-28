#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_SUPPLY_MONITOR_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_SUPPLY_MONITOR_H
#if defined(__ZEPHYR__)

#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include "hardware/platform/zephyr/loop_wake.h"

#if defined(CONFIG_NRFX_POWER)
#include <hal/nrf_power.h>
#include <nrfx_power.h>
#endif

namespace skyblip::platform::zephyr {

class SupplyMonitor {
   public:
#if defined(CONFIG_NRFX_POWER)
    static constexpr nrf_power_pof_thr_t kThreshold = NRF_POWER_POFTHR_V28;
#endif

    void arm() {
#if defined(CONFIG_NRFX_POWER)
        nrfx_power_pofwarn_config_t config = {};
        config.handler = on_warning;
        config.thr = kThreshold;
#if NRFX_POWER_SUPPORTS_POFCON_VDDH
        config.thrvddh = NRF_POWER_POFTHRVDDH_V27;
#endif
        nrfx_power_pof_init(&config);
        nrfx_power_pof_enable(&config);
#endif
    }

    bool take_warning() { return atomic_clear(&warnings_) != 0; }

   private:
    static void on_warning() {
        atomic_inc(&warnings_);
        g_loop_wake.wake();
    }

    static inline atomic_t warnings_ = 0;
};

}
#endif
#endif

#include <zephyr/kernel.h>

#include "boards/lilygo/t_beam_supreme/profile.h"
#include "hardware/platform/zephyr/t_beam_supreme.h"
#include "products/skypost/product.h"
#include "runtime/tasks.h"

using namespace skyblip;

namespace {

using Deck = skypost::Product<boards::t_beam_supreme::BoardProfile>;

constexpr uint32_t kPassPeriodMs = 5;
constexpr uint32_t kPassFloorMs = 1;

static_assert(platform::zephyr::Watchdog::kChannelPeriodMs > runtime::kServiceSilenceCeilingMs,
              "the loop refuses to feed before the watchdog bites, so a reset names the stall");

skypost::StationBus g_bus;
platform::zephyr::TBeamSupreme g_platform{g_bus, g_bus.rf};

Z_GENERIC_SECTION(.ext_ram.bss.skypost)
Deck g_product{skypost::StationPorts{
                   g_platform.clock(),
                   g_platform.random(),
                   g_platform.rf(),
                   g_platform.link(),
                   g_platform.power_manager(),
                   g_platform.network().wifi(),
                   g_platform.network().ogn(),
                   &g_platform.network().adsbfi(),
                   g_platform.network().server(),
                   g_platform.dfu(),
                   g_platform.staging(),
                   g_platform.key_value(),
                   &g_platform.glass(),
                   g_platform.identity(),
               },
               g_bus};

skypost::PpsReading read_pps() {
    platform::zephyr::Pps& pps = g_platform.pps();
    return {pps.locked(), pps.last_edge_us()};
}

void use_antenna(const skypost::Settings& settings) {
    platform::zephyr::Rf::use_antenna(settings.antenna_gain_centi_dbd,
                                      settings.cable_loss_centi_db);
}

}

int main(void) {
    (void)g_platform.watchdog().arm();
    (void)g_platform.begin();
    (void)g_product.apply(skypost::Settings{});
    g_product.begin(g_platform.clock().milliseconds(), g_platform.reset_reason());

    for (;;) {
        const int64_t began_ticks = k_uptime_ticks();
        const uint32_t now_ms = static_cast<uint32_t>(k_ticks_to_ms_floor64(began_ticks));
        g_platform.pump(now_ms);
        use_antenna(g_product.settings());
        g_product.run_pass(now_ms, read_pps());
        if (g_product.may_feed_watchdog()) g_platform.watchdog().feed();
        platform::zephyr::g_loop_wake.rest_after(began_ticks, kPassPeriodMs, kPassFloorMs);
    }
}

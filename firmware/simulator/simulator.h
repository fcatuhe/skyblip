#ifndef SKYBLIP_SIMULATOR_SIMULATOR_H
#define SKYBLIP_SIMULATOR_SIMULATOR_H

#include <cstring>
#include <string>

#include "core/events/link.h"
#include "hardware/platform/host/platform.h"
#include "products/skyblip_go/product.h"
#include "simulator/unit_simulator.h"

#ifdef SKYBLIP_HOST_TEST_EXTERN_TEMPLATES
extern template class skyblip::boards::TEchoPlus<skyblip::platform::host::Platform>;
extern template class skyblip::go::Product<skyblip::platform::host::Platform>;
#endif

namespace skyblip::simulator {

class Simulator : public UnitSimulator<Simulator, platform::host::Platform,
                                       go::Product<platform::host::Platform>> {
   public:
    using Product = go::Product<platform::host::Platform>;

    Status setup() {
        platform_.retune_gnss_port(true);
        return UnitSimulator::setup();
    }

    bool companion_connected() { return product_.config_link().config().link_up(); }
    int companion_frames(events::Endpoint endpoint) { return platform_.link().count_on(endpoint); }

    const parts::Ssd1681Glass& panel() { return platform_.chips().epd.framebuffer(); }
    bool panel_powered() { return product_.screen().powered(); }
    bool backlight() { return platform_.chips().epd.backlight_permille > 0; }
    uint16_t backlight_permille() { return platform_.chips().epd.backlight_permille; }
    int present_count() { return platform_.chips().epd.present_count; }
    bool panel_refreshing() { return panel_driver().refreshing(); }
    bool panel_refresh_is_full() { return panel_driver().refresh_mode() == ports::Refresh::Full; }
    uint8_t buzzer_level() {
        return platform_.annunciator().sounding() ? traffic::to_number(announcing_level()) : 0;
    }
    traffic::Level announcing_level() { return product_.alarm().announcing_level(); }

   private:
    friend UnitSimulator;

    void after_pass() {
        world_.air().take_own_transmission(platform_.clock().microseconds(),
                                           platform_.chips().radio);
    }

    void after_load() { name_device(scenario_.callsign); }

    void name_device(const std::string& callsign) {
        char* out = product_.settings().flown().callsign;
        const size_t bytes =
            callsign.size() < go::kCallsignBytes - 1 ? callsign.size() : go::kCallsignBytes - 1;
        std::memset(out, 0, go::kCallsignBytes);
        std::memcpy(out, callsign.c_str(), bytes);
    }

    parts::Ssd1681& panel_driver() { return product_.board().display(); }
};

#ifdef SKYBLIP_HOST_TEST_EXTERN_TEMPLATES
extern template class UnitSimulator<Simulator, platform::host::Platform,
                                    go::Product<platform::host::Platform>>;
#endif

}

#endif

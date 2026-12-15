#ifndef SKYBLIP_SIMULATOR_PAIRED_SIMULATOR_H
#define SKYBLIP_SIMULATOR_PAIRED_SIMULATOR_H

#include <cstdint>
#include <vector>

#include "hardware/platform/host/meshtracker_x1.h"
#include "products/common/services/config_link.h"
#include "products/skyblip_bravo/product.h"
#include "products/skyblip_bravo/settings.h"
#include "products/skyblip_go/settings.h"
#include "runtime/tasks.h"
#include "simulator/lamp_look.h"
#include "simulator/phone_stream.h"
#include "simulator/simulator.h"
#include "simulator/world/bravo_aboard.h"

namespace skyblip::simulator {

class PairedSimulator {
   public:
    using Bravo = bravo::Product<platform::host::MeshtrackerX1>;

    static constexpr uint32_t kStepMs = Simulator::kStepMs;
    static constexpr uint32_t kAircraftAddress = 0x3C6586;

    Status setup();

    void step(uint32_t now_ms);

    bool park_refusal(uint32_t now_ms) { return go_.park_refusal(now_ms); }

    void run(uint32_t until_ms, uint32_t step_ms = kStepMs);

    void load(const Scenario& scenario);

    bool load_file(const char* path);

    Mode mode() const { return go_.mode(); }
    const Scenario& scenario() const { return go_.scenario(); }

    Simulator& go() { return go_; }
    Simulator::Product& product() { return go_.product(); }
    World<platform::host::Platform>& world() { return go_.world(); }
    indication::Colour lamp_since_last_look() { return go_.lamp_since_last_look(); }

    Bravo& bravo() { return bravo_; }
    platform::host::MeshtrackerX1& bravo_platform() { return bravo_platform_; }
    BravoAboard& aboard() { return aboard_; }
    const PhoneStream& phone() const { return phone_; }
    indication::Colour bravo_lamp_since_last_look() { return bravo_lamp_.since_last_look(); }

   private:
    Status pin();

    Simulator go_{};
    platform::host::MeshtrackerX1 bravo_platform_{};
    Bravo bravo_{bravo_platform_};
    BravoAboard aboard_{go_.world(), bravo_platform_};
    PhoneStream phone_{};
    LampLook bravo_lamp_{bravo_platform_.indicator()};
};

}

#endif

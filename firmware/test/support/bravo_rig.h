#ifndef SKYBLIP_TEST_SUPPORT_BRAVO_RIG_H
#define SKYBLIP_TEST_SUPPORT_BRAVO_RIG_H

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "core/events/link.h"
#include "core/gnss/nmea.h"
#include "hardware/platform/host/meshtracker_x1.h"
#include "products/common/prompt_answer.h"
#include "products/skyblip_bravo/product.h"
#include "test/support/adsb_frames.h"
#include "test/support/config_frame.h"
#include "test/support/lr2021_rig.h"
#include "test/support/timed_fix.h"

#ifdef SKYBLIP_HOST_TEST_EXTERN_TEMPLATES
extern template class skyblip::boards::MeshtrackerX1<skyblip::platform::host::MeshtrackerX1>;
extern template class skyblip::bravo::Product<skyblip::platform::host::MeshtrackerX1>;
#endif

namespace skyblip {

using Bravo = bravo::Product<platform::host::MeshtrackerX1>;

struct BravoRig {

    platform::host::MeshtrackerX1 platform;
    bool prepared{true};
    Bravo product{platform};
    uint32_t now_ms{0};
    uint32_t utc_offset_s{0};
    uint32_t fix_updates{0};
    bool gnss_on_air{false};

    static constexpr int32_t kOwnAltitudeMm = 500000;
    static constexpr int32_t kAltitudeFt = 1800;

    explicit BravoRig(ports::Capabilities fitted = platform::host::MeshtrackerX1::kFullyFitted)
        : platform(fitted) {
        platform.barometer().set_altitude_mm(kOwnAltitudeMm);
    }

    template <class Prepare>
    explicit BravoRig(Prepare prepare)
        : platform(platform::host::MeshtrackerX1::kFullyFitted),
          prepared((prepare(platform), true)) {
        platform.barometer().set_altitude_mm(kOwnAltitudeMm);
    }

    Status setup() { return product.setup(); }

    void step();

    void run_for(uint32_t span_ms, uint32_t step_ms = runtime::kServicePassCeilingMs);

    void push_fix(int32_t speed_mm_s = 0);

    void blind_fix();

    void seconds_with_fix(uint32_t seconds, int32_t speed_mm_s = 0);

    void seconds_blind(uint32_t seconds);

    void hear(adsb::Squitter frame, int8_t rssi_dbm = -70);

    void hear_mode_s(const adsb::Squitter& frame, int8_t rssi_dbm = -70);

    void hear_aircraft(uint32_t address, double north_m, int32_t altitude_ft = kAltitudeFt);

    void settle_prompt() { run_for(common::PromptAnswer::kAnswerSettleMs + 400); }

    void press();

    void hold_button(uint32_t held_ms);

    void raise_link(uint16_t session_id = 1) { platform.link().raise_link(session_id); }
    bool link_up() { return product.config_link().config().link_up(); }

    void send(const char* json);

    std::string last_on(events::Endpoint endpoint);

    std::vector<std::string> sentences();

    int count_of(const char* kind);

    std::string last_of(const char* kind);

    bus::State& state() { return product.state(); }
    indication::Condition lamp() { return product.alarm().indicator_condition(); }
};

inline std::string say(BravoRig& rig, const std::string& json) {
    rig.send(json.c_str());
    rig.run_for(200);
    return rig.last_on(events::Endpoint::Config);
}

inline void run_until_off(BravoRig& rig) {
    for (int i = 0; i < 2000 && !rig.product.ready_to_power_off(); i++) rig.run_for(10);
}

}

#endif

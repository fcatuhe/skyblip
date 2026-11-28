#ifndef SKYBLIP_TEST_SUPPORT_HOUSEKEEPING_RIG_H
#define SKYBLIP_TEST_SUPPORT_HOUSEKEEPING_RIG_H

#include <cstdint>
#include <cstring>

#include "core/events/link.h"
#include "hardware/platform/host/platform.h"
#include "products/skyblip_go/product.h"
#include "test/support/config_frame.h"

using namespace skyblip;

namespace {

struct HousekeepingRig {
    platform::host::Platform platform;
    go::Product<platform::host::Platform> product{platform};

    explicit HousekeepingRig(ports::Capabilities fitted = platform::host::Platform::kFullyFitted)
        : platform(fitted) {}

    Status setup() { return product.setup(); }

    void run(uint32_t from_ms, uint32_t to_ms, uint32_t step_ms = 50) {
        for (uint32_t at_ms = from_ms; at_ms <= to_ms; at_ms += step_ms) {
            platform.clock().set_milliseconds(at_ms);
            product.run_pass(at_ms);
        }
    }

    uint32_t now_ms{0};

    void run_for(uint32_t span_ms) {
        run(now_ms, now_ms + span_ms);
        now_ms += span_ms;
    }

    void hold_button(uint32_t held_ms, bool down = true) {
        platform.board_gpio().button_down = down;
        const uint32_t until = now_ms + held_ms;
        for (; now_ms <= until; now_ms += 50) {
            platform.clock().set_milliseconds(now_ms);
            product.run_pass(now_ms);
        }
    }

    void press() {
        hold_button(80, true);
        hold_button(80, false);
    }

    void tap() {
        platform.board_gpio().pad_down = true;
        run_for(200);
        platform.board_gpio().pad_down = false;
        run_for(100);
    }

    void push_fix(int32_t speed_mm_s, int32_t altitude_msl_m) {
        gnss::GnssSolution solution{};
        solution.fix_valid = true;
        solution.speed_mm_s = speed_mm_s;
        solution.speed_valid = true;
        solution.track_valid = true;
        solution.altitude_msl_mm = altitude_msl_m * 1000;
        solution.sentences = 1;
        product.bus().gnss.push(solution);
    }

    void on_ground() {
        push_fix(0, 0);
        run_for(200);
    }

    void airborne() {
        for (int i = 0; i < 14; i++) {
            push_fix(50000, 1200);
            run_for(500);
        }
    }

    bus::State& state() { return product.state(); }

    void send(const char* json) {
        if (!platform.link().up()) platform.link().raise_link();
        platform.link().push_rx(
            link_frame(events::Endpoint::Config, platform.link().session_id(), json));
    }

    common::ConfigService& config() { return product.config_link().config(); }
};

}

#endif

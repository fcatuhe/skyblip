#ifndef SKYBLIP_TEST_SUPPORT_PRODUCT_RIG_H
#define SKYBLIP_TEST_SUPPORT_PRODUCT_RIG_H

#include <cstring>
#include <functional>
#include <string>

#include "core/events/link.h"
#include "core/events/sensor.h"
#include "core/flight/atmosphere.h"
#include "hardware/platform/host/platform.h"
#include "products/skyblip_go/input/controls.h"
#include "products/skyblip_go/product.h"
#include "test/support/config_frame.h"
#include "test/support/timed_fix.h"

#ifdef SKYBLIP_HOST_TEST_EXTERN_TEMPLATES
extern template class skyblip::boards::TEchoPlus<skyblip::platform::host::Platform>;
extern template class skyblip::go::Product<skyblip::platform::host::Platform>;
#endif

namespace skyblip {

using Go = go::Product<platform::host::Platform>;

struct BarometerByHand {};
constexpr BarometerByHand kBarometerByHand{};

struct Rig {
    platform::host::Platform platform;
    Go product{platform};

    explicit Rig(BarometerByHand) : Rig() { barometer_by_hand_ = true; }

    explicit Rig(ports::Capabilities fitted = platform::host::Platform::kFullyFitted,
                 std::optional<uint16_t> serial = platform::host::Identity::kSerial)
        : platform(fitted, serial) {}

    go::Glass self_test_page() const;

    Status setup();

    bool barometer_by_hand_{false};

    go::Settings& settings() { return product.settings(); }

    void pass(uint32_t at_ms);

    [[nodiscard]] bool bring_receiver_up();

    bool receiver_live_{false};

    void run(uint32_t from_ms, uint32_t to_ms, uint32_t step_ms = 50);

    uint32_t now_ms{0};

    void run_for(uint32_t span_ms, uint32_t step_ms = 50);

    std::function<void(uint32_t)> world{};

    void sleep_again(uint32_t step_ms = 50);

    void push_fix(int32_t altitude_m, uint32_t updates);

    void push_2d_fix(int32_t altitude_m, uint32_t updates);

    void push_timed_fix(int32_t speed_mm_s, int32_t altitude_msl_m);

    int32_t flown_latitude_1e7() const;

    void fly_receiver(int32_t speed_mm_s, int32_t altitude_msl_m);

    void second(uint32_t& clock_ms, int32_t speed_mm_s, int32_t altitude_msl_m);

    void blind_second();

    void blind_seconds(uint32_t count);

    void seconds(uint32_t& clock_ms, uint32_t count, int32_t speed_mm_s, int32_t altitude_msl_m);

    void run_span(uint32_t span_ms, uint32_t step_ms = 50);

    void run_span_from_us(uint64_t& now_us, uint32_t span_ms, uint32_t step_ms = 50);

    void second_across(int32_t speed_mm_s, int32_t altitude_msl_m);

    void push_barometer(int32_t altitude_cm, uint32_t at_ms);

    void press(uint32_t& clock_ms);

    void settle(uint32_t& clock_ms);

    void tap(uint32_t& clock_ms) { touch_pad(clock_ms, 200); }

    void long_touch() { touch_pad(now_ms, go::Controls::kLongTouchHoldMs + 200); }

    void show(uint32_t& clock_ms, go::Page page);

    void walk_to(uint32_t& clock_ms, go::MenuRow row);

    static go::MenuRow row_for(go::Page page);

    void touch_pad(uint32_t& clock_ms, uint32_t held_ms);

    void second(int32_t speed_mm_s, int32_t altitude_msl_m) {
        second(now_ms, speed_mm_s, altitude_msl_m);
    }
    void seconds(uint32_t count, int32_t speed_mm_s, int32_t altitude_msl_m) {
        seconds(now_ms, count, speed_mm_s, altitude_msl_m);
    }
    void press() { press(now_ms); }
    void tap() { tap(now_ms); }
    void show(go::Page page) { show(now_ms, page); }

    bus::State& state() { return product.state(); }

    void raise_link(uint16_t session_id = 1) { platform.link().raise_link(session_id); }
    void drop_link() { platform.link().drop_link(); }
    void drop_link(uint16_t session_id, uint8_t reason = 0) {
        platform.link().drop_link(session_id, reason);
    }
    bool link_up() { return product.config_link().config().link_up(); }

    std::string last_on(events::Endpoint endpoint);

    void send(const char* json);

    void send_from(uint16_t session_id, const char* json);

    void send_log(const char* json);

    void send_log_from(uint16_t session_id, const char* json);

    uint32_t utc_offset_s{0};
    uint32_t fix_updates{0};
};

}

#endif

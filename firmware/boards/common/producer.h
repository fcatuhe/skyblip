#ifndef SKYBLIP_BOARDS_COMMON_PRODUCER_H
#define SKYBLIP_BOARDS_COMMON_PRODUCER_H

#include <cstdint>

#include "core/bus/bus.h"
#include "core/bus/state.h"
#include "core/events/input.h"
#include "core/events/sensor.h"
#include "core/input/contact.h"
#include "core/power/battery.h"
#include "core/timing/slot.h"
#include "ports/capabilities.h"
#include "ports/null.h"
#include "ports/roles.h"
#include "runtime/service.h"
#include "runtime/tasks.h"

namespace skyblip::boards {

constexpr uint32_t kBarometerPublishPeriodMs = 1000;
constexpr uint32_t kBarometerPpsWindowMs = 2 * runtime::kServicePassCeilingMs;
constexpr uint32_t kBarometerConversionCeilingMs = 150;

inline bool barometer_due(const timing::ClockState& clock, uint32_t since_published_ms) {
    if (since_published_ms < kBarometerPublishPeriodMs / 2) return false;
    if (!clock.pps_locked) return since_published_ms >= kBarometerPublishPeriodMs;
    return clock.since_edge_ms < kBarometerPpsWindowMs ||
           since_published_ms >= 2 * kBarometerPublishPeriodMs;
}

inline uint32_t barometer_due_in_ms(const timing::ClockState& clock, uint32_t since_published_ms) {
    return runtime::remaining_ms(since_published_ms, clock.pps_locked
                                                         ? 2 * kBarometerPublishPeriodMs
                                                         : kBarometerPublishPeriodMs);
}

template <class Platform>
class Producer {
   public:
    Producer(Platform& platform, bus::Bus& bus) : platform_(platform), bus_(bus) {}

    void poll_battery(ports::Capabilities capabilities, uint32_t now_ms) {
        if (!ports::has(capabilities, ports::Capability::Battery)) return;
        if (now_ms - last_battery_ms_ < power::kBatteryPeriodMs) return;
        last_battery_ms_ = now_ms;
        uint16_t divider_mv = 0;
        platform_.read_divider_mv(divider_mv);
        bus_.battery.push(events::BatterySample{divider_mv, platform_.external_power(),
                                                platform_.charger_line()});
    }

    uint32_t battery_due_in_ms(ports::Capabilities capabilities, uint32_t now_ms) const {
        if (!ports::has(capabilities, ports::Capability::Battery))
            return runtime::kServiceRestCeilingMs;
        return runtime::remaining_ms(now_ms - last_battery_ms_, power::kBatteryPeriodMs);
    }

    bool publish_contact(events::Contact which, input::Contact& contact, bool level,
                         uint32_t now_ms) {
        const input::Contact::Edge edge = contact.update(level, now_ms);
        if (edge != input::Contact::Edge::None)
            bus_.input.push(
                events::ContactEvent{which, edge == input::Contact::Edge::Down, contact.edge_ms()});
        return level || contact.down();
    }

    void publish_clock(bus::State& state) {
        const uint64_t now_us = platform_.clock().microseconds();
        state.clock.pps_locked = platform_.pps().locked();
        timing::take_edge(state.clock, platform_.pps().last_edge_us(), now_us);
        state.rf.timing_statistics.record_edge(state.clock.pps_edge_us, state.clock.pps_locked);
    }

    ports::Roles roles(ports::Capabilities capabilities, ports::NullRoles& null, ports::Rf& rf,
                       ports::Display& display, ports::Annunciator& annunciator,
                       ports::Gnss& gnss) {
        return ports::Roles{
            platform_.clock(),
            rf,
            ports::has(capabilities, ports::Capability::Link)
                ? static_cast<ports::Link&>(platform_.link())
                : null.link,
            display,
            ports::has(capabilities, ports::Capability::Storage)
                ? static_cast<ports::KeyValueStore&>(platform_.key_value())
                : null.key_value,
            ports::has(capabilities, ports::Capability::Storage)
                ? static_cast<ports::FlashRegion&>(platform_.log_flash())
                : null.log_flash,
            annunciator,
            ports::has(capabilities, ports::Capability::Dfu)
                ? static_cast<ports::Dfu&>(platform_.dfu())
                : null.dfu,
            ports::has(capabilities, ports::Capability::DieTemperature)
                ? static_cast<ports::DieTemperature&>(platform_.die_temperature())
                : null.die_temperature,
            ports::has(capabilities, ports::Capability::Indicator)
                ? static_cast<ports::Indicator&>(platform_.indicator())
                : null.indicator,
            ports::has(capabilities, ports::Capability::Gnss) ? gnss : null.gnss,
            platform_.identity(),
            platform_.random(),
            capabilities,
        };
    }

   private:
    Platform& platform_;
    bus::Bus& bus_;
    uint32_t last_battery_ms_{0};
};

}

#endif

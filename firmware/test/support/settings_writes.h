#ifndef SKYBLIP_TEST_SUPPORT_SETTINGS_WRITES_H
#define SKYBLIP_TEST_SUPPORT_SETTINGS_WRITES_H

#include "core/timing/durable_write.h"
#include "test/support/product_rig.h"

namespace skyblip::settings_writes {

inline void step_one(Rig& rig, uint32_t by_ms = 10) {
    rig.platform.clock().set_milliseconds(rig.now_ms);
    rig.product.run_pass(rig.now_ms);
    rig.now_ms += by_ms;
}

inline void step_until(Rig& rig, uint32_t until_ms) {
    while (rig.now_ms < until_ms) step_one(rig);
}

inline void stand_on_the_ground(Rig& rig) { rig.seconds(3, 0, 0); }

inline void fly(Rig& rig) { rig.seconds(16, 50000, 1200); }

inline void change_alarm(Rig& rig, go::Alarm to) {
    rig.settings().alarm = to;
    rig.product.config_link().config().note_settings_changed();
}

inline uint32_t writes(Rig& rig) {
    return rig.platform.key_value().writes_of(common::ConfigLinkService::kSettingsKey);
}

inline int published_phase(Rig& rig) { return rig.state().rf.dwell.phase_ms; }

inline void publish_dwell(Rig& rig, uint32_t pass_ms, int phase_ms) {
    timing::ClockState anchored{};
    anchored.utc_valid = true;
    anchored.pps_locked = true;
    rig.state().rf.plan = timing::Scheduler::plan(phase_ms, anchored);
    rig.state().rf.dwell = timing::DwellPhase{pass_ms, phase_ms, true, false};
}

inline uint32_t wait_for_write(Rig& rig, uint32_t give_up_after_ms) {
    const uint32_t before = writes(rig);
    const uint32_t deadline = rig.now_ms + give_up_after_ms;
    while (rig.now_ms < deadline) {
        step_one(rig);
        if (writes(rig) != before) return rig.now_ms;
    }
    return 0;
}

}

#endif

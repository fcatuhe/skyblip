#include <cstdio>
#include <string>
#include <vector>

#include "core/flight/state.h"
#include "core/traffic/alarm.h"
#include "core/units/units.h"
#include "driver.h"

using namespace skyblip;
using namespace skyblip::spock_driver;
using namespace skyblip::traffic;

namespace {

constexpr uint32_t kBaseMs = 10000;
constexpr uint32_t kTickMs = 1000;
constexpr uint32_t kAddresses[] = {0x3C6586u, 0x271828u};

int target_index(const std::string& name) {
    if (name == "a1") return 0;
    if (name == "a2") return 1;
    return -1;
}

model::Ownship airborne_ownship(uint32_t now_ms) {
    model::Ownship own{};
    own.fix_valid = true;
    own.fix_at_ms = now_ms;
    own.latitude_1e7 = 450000000;
    own.longitude_1e7 = 50000000;
    own.altitude_hae_valid = true;
    own.altitude_hae_mm = 1000000;
    own.speed_valid = true;
    own.speed_mm_s = 30000;
    own.track_valid = true;
    own.track_cdeg = 0;
    own.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    return own;
}

model::AircraftObservation target_observation(int index, bool near, uint32_t now_ms,
                                              uint32_t sequence) {
    model::AircraftObservation obs{};
    obs.address = kAddresses[index];
    obs.address_mapping_table = 0;
    obs.at_ms = now_ms;
    obs.received.at_s = sequence;
    obs.received.into_ms = 0;
    obs.position_valid = true;
    obs.latitude_1e7 = 450000000 + (near ? 90000 : 450000);
    obs.longitude_1e7 = 50000000;
    obs.altitude_valid = true;
    obs.altitude_m = 1000;
    obs.speed_valid = true;
    obs.speed_q = 80;
    obs.track_c9 = 0;
    obs.flight_state = static_cast<uint8_t>(flight::FlightState::Airborne);
    return obs;
}

}

int main() {
    AlarmTracker tracker;
    int now_ticks = 0;
    uint32_t sequence = 1;
    bool last_notify = false;
    bool last_dismissed = false;

    return run(
        [&] {
            tracker = AlarmTracker{};
            now_ticks = 0;
            sequence = 1;
            last_notify = false;
            last_dismissed = false;
        },
        [&](const std::string& action, const std::vector<std::string>& args) {
            last_notify = false;
            last_dismissed = false;
            const uint32_t now_ms = kBaseMs + static_cast<uint32_t>(now_ticks) * kTickMs;
            if (action == "tick") {
                now_ticks++;
            } else if (action == "update_near" || action == "update_far") {
                const int idx = args.empty() ? -1 : target_index(args[0]);
                if (idx >= 0) {
                    const AlarmTracker::Decision decision = tracker.update(
                        airborne_ownship(now_ms),
                        target_observation(idx, action == "update_near", now_ms, sequence++),
                        now_ms);
                    last_notify = decision.notify;
                    last_dismissed = decision.dismissed;
                }
            } else if (action == "dismiss") {
                tracker.dismiss();
            } else if (action == "withdraw") {
                const int idx = args.empty() ? -1 : target_index(args[0]);
                if (idx >= 0) tracker.withdraw(0, kAddresses[idx]);
            }
        },
        [&] {
            const uint32_t now_ms = kBaseMs + static_cast<uint32_t>(now_ticks) * kTickMs;
            const bool announced = tracker.announced_level(now_ms) == Level::Advisory;
            std::printf(
                "{\"now\":%d,\"last_notify\":%s,\"last_dismissed\":%s,"
                "\"announced_advisory\":%s,\"all_dismissed\":%s}",
                now_ticks, last_notify ? "true" : "false", last_dismissed ? "true" : "false",
                announced ? "true" : "false", tracker.dismissed() ? "true" : "false");
        });
}

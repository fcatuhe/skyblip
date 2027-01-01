#ifndef SKYBLIP_CORE_TIMING_SLOT_H
#define SKYBLIP_CORE_TIMING_SLOT_H

#include <cstdint>
#include <optional>

#include "core/model/band.h"
#include "protocols/adsl/physical.h"
#include "protocols/adsl/transmit.h"

namespace skyblip::timing {

struct Window {
    int start_ms;
    int end_ms;

    constexpr int width_ms() const { return end_ms - start_ms; }
};

constexpr Window kUplinkWindowMs = {210, 440};
constexpr Window kWindowAMs = {450, 820};
constexpr Window kWindowBMs = {830, 1200};

constexpr int kSwitchMarginMs = 2;
// TODO: fc 17nov26 no band change measured, until a unit's timing command reads its worst one
constexpr int kSwitchRetuneMs = 5;
constexpr int kSwitchLeadMs = 3;
constexpr int kCompletionAllowanceMs = 5;
constexpr int kKeyToDoneMs = static_cast<int>(adsl::kAirTimeMs) + 1;

constexpr Window dwell_of(Window window) {
    return {window.start_ms - kSwitchLeadMs, window.end_ms + kSwitchMarginMs};
}

constexpr int last_instant_ms(Window window, uint32_t air_us) {
    return static_cast<int>((int64_t{window.end_ms} * 1000 - air_us) / 1000) -
           kCompletionAllowanceMs;
}

constexpr int last_key_ms(int end_ms) { return end_ms - kKeyToDoneMs; }
static_assert(kKeyToDoneMs < static_cast<int>(adsl::kAirTimeMs) + kCompletionAllowanceMs,
              "a burst planned on its window's last instant may still key late");

constexpr int kGroundEmitStartMs = kUplinkWindowMs.start_ms;
constexpr int kGroundEmitEndMs = kUplinkWindowMs.end_ms - kCompletionAllowanceMs;
constexpr int kWindowBSpillMs = dwell_of(kWindowBMs).end_ms - 1000;

constexpr bool switched(Window before, Window after) {
    return (after.start_ms - before.end_ms + 1000) % 1000 ==
           kSwitchMarginMs + kSwitchRetuneMs + kSwitchLeadMs;
}
static_assert(switched(kUplinkWindowMs, kWindowAMs) && switched(kWindowAMs, kWindowBMs) &&
                  switched(kWindowBMs, kUplinkWindowMs),
              "every switch between two windows is the same one");

constexpr uint32_t kPpsHoldoverMs = 60000;
constexpr uint32_t kUtcReferenceMaxAgeMs = 2000000;
constexpr uint32_t kPpsLockTailMs = 3000;
constexpr uint32_t kPpsEdgeMaxAgeMs = static_cast<uint32_t>(dwell_of(kWindowBMs).end_ms);

using model::Band;

enum class SlotState : uint8_t {
    UplinkRxOBand = 0,
    SwitchOBandToMBand = 1,
    Slot0 = 2,
    Hop = 3,
    Slot1 = 4,
    SwitchMBandToOBand = 5,
};

struct ClockState {
    bool utc_valid{false};
    bool pps_locked{false};
    uint32_t since_edge_ms{0};
    uint64_t pps_edge_us{0};
    uint32_t utc_s{0};
    uint64_t utc_edge_us{0};
    bool utc_anchor_fixed{false};
    uint32_t solution_utc_s{0};
    uint32_t solution_opened_ms{0};
    uint32_t claimed_utc_s{0};
    uint32_t claimed_opened_ms{0};
};

struct UtcReference {
    uint32_t utc_s{0};
    uint32_t opened_ms{0};
};

std::optional<UtcReference> utc_reference(const ClockState& clock, uint32_t now_ms);

uint32_t reference_age_ms(const UtcReference& reference, uint32_t now_ms);

std::optional<UtcReference> claimed_reference(const ClockState& clock, uint32_t now_ms);

uint32_t carried_utc_s(const UtcReference& reference, uint32_t now_ms);

void carry_utc_to_edge(ClockState& clock, uint64_t edge_us);

void take_edge(ClockState& clock, uint64_t edge_us, uint64_t now_us);

constexpr uint64_t since_edge_us(uint64_t edge_us, uint64_t now_us) {
    return now_us > edge_us ? now_us - edge_us : 0;
}

bool in_pps_holdover(const ClockState& clock);

bool pps_anchored(const ClockState& clock);

bool pps_fresh(const ClockState& clock);

std::optional<uint64_t> utc_ms(const ClockState& clock, uint32_t now_ms);

struct SlotPlan {
    SlotState state{SlotState::UplinkRxOBand};
    Band band{Band::O};
    uint32_t frequency_hz{adsl::kOBandHz};
    int start_ms{0};
    int end_ms{0};
    bool tx_allowed{false};
    bool listen_only{true};
};

class Scheduler {
   public:
    static SlotPlan plan(int phase_ms, const ClockState& clock);
    static SlotPlan ground_plan(int phase_ms, const ClockState& clock);

    static SlotState state_at(int phase_ms);
    static bool in_direct_slot(int phase_ms) {
        return phase_ms >= adsl::kDirectStartMs && phase_ms < adsl::kDirectEndMs;
    }
    static int slot_of(int phase_ms);
    static uint32_t slot_frequency_hz(int slot) { return adsl::channel_hz(slot); }
    static constexpr Window window(int slot) { return slot == 1 ? kWindowBMs : kWindowAMs; }
    static int direct_heard_permille();
};

}

#endif

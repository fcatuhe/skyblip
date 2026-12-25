#include "core/gnss/utc_anchor.h"

#include <algorithm>
#include <optional>

namespace skyblip::gnss {

DatedSolution UtcAnchor::date(const GnssSolution& solution, uint32_t now_ms,
                              timing::ClockState& clock) {
    if (clock.utc_s != 0 && (clock.utc_anchor_fixed || !solution.fix_valid)) {
        const std::optional<uint32_t> anchored = anchored_instant_ms(
            solution, now_ms, static_cast<uint32_t>(clock.utc_edge_us / 1000), clock.utc_s);
        if (anchored) return DatedSolution{*anchored, clock.utc_anchor_fixed};
        if (solution.utc_valid) {
            clock.utc_s = 0;
            clock.utc_anchor_fixed = false;
        }
    }
    return DatedSolution{
        solution_instant_ms(solution, now_ms, static_cast<uint32_t>(clock.pps_edge_us / 1000),
                            clock.pps_locked),
        false};
}

uint32_t UtcAnchor::latency_ceiling_ms(const GnssSolution& solution, uint32_t pass_ceiling_ms) {
    return std::max(kSolutionLatencyCeilingMs, solution.delivery_ms + pass_ceiling_ms);
}

bool UtcAnchor::dates_the_edge(const GnssSolution& solution, const timing::ClockState& clock) {
    if (!solution.utc_valid || !clock.pps_locked) return false;
    return solution.fix_valid || clock.utc_s == 0;
}

void UtcAnchor::observe(const GnssSolution& solution, uint32_t fix_at_ms, uint32_t now_ms,
                        uint32_t pass_ceiling_ms, timing::ClockState& clock) {
    relabeled_ = relabeled_ || solution.relabeled;
    if (!dates_the_edge(solution, clock) || solution.backlogged) return;
    if (named_quarter_ms(solution.utc_ms) != 0) return;
    const uint32_t edge_ms = static_cast<uint32_t>(clock.pps_edge_us / 1000);
    const bool fixed =
        solution.fix_valid && now_ms - edge_ms < latency_ceiling_ms(solution, pass_ceiling_ms);
    const int32_t off_ms = static_cast<int32_t>(fix_at_ms - edge_ms - solution.utc_ms);
    if (!relabels(off_ms, fixed)) return;
    if (clock.utc_anchor_fixed && !fixed) return;
    clock.utc_s = solution.utc_s;
    clock.utc_edge_us = clock.pps_edge_us;
    clock.utc_anchor_fixed = fixed;
}

bool UtcAnchor::relabels(int32_t off_ms, bool fixed) {
    if (off_ms == 0) {
        label_step_ms_ = 0;
        relabeled_ = false;
        off_unmarked_ = false;
        return true;
    }
    off_unmarked_ = off_unmarked_ || (fixed && !relabeled_);
    const bool stepped = fixed && relabeled_ && !off_unmarked_ && off_ms % 1000 == 0;
    const bool confirmed = stepped && label_step_ms_ == off_ms;
    label_step_ms_ = stepped && !confirmed ? off_ms : 0;
    return confirmed;
}

}

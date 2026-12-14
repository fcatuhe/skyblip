#include <cassert>
#include <cstdint>

#include "core/traffic/lease.h"

extern "C" uint32_t __VERIFIER_nondet_uint();

int main() {
    const uint32_t now_s = __VERIFIER_nondet_uint();
    const uint32_t delta = __VERIFIER_nondet_uint();

    assert(skyblip::traffic::age_s(now_s, now_s) == 0u);

    if (delta <= 1000000u) {
        const uint32_t past = now_s - delta;
        assert(skyblip::traffic::age_s(past, now_s) == delta);
    }

    if (delta >= 1u && delta <= static_cast<uint32_t>(skyblip::traffic::kReceptionAheadCeilingS)) {
        const uint32_t slightly_ahead = now_s + delta;
        assert(skyblip::traffic::age_s(slightly_ahead, now_s) == 0u);
    }

    const uint32_t too_far_ahead =
        now_s + static_cast<uint32_t>(skyblip::traffic::kReceptionAheadCeilingS) + 1u;
    assert(skyblip::traffic::age_s(too_far_ahead, now_s) == UINT32_MAX);

#ifdef CANARY_BUG
    assert(skyblip::traffic::age_s(too_far_ahead, now_s) == 0u);
#endif
    return 0;
}

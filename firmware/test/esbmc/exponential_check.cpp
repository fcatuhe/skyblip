#include <cassert>
#include <cstdint>

#include "protocols/common/exponential.h"

extern "C" int32_t __VERIFIER_nondet_int();
extern "C" uint32_t __VERIFIER_nondet_uint();

int main() {
    constexpr skyblip::wire::Exponential kSpeed{6, 2, false};
    constexpr skyblip::wire::Exponential kClimb{6, 2, true};

    const int32_t raw = __VERIFIER_nondet_int();
    const uint32_t speed_code = kSpeed.encode(raw);
    assert(speed_code <= kSpeed.largest_magnitude_code());
    assert(kSpeed.decode(speed_code) >= 0);
    if (raw < 0) assert(speed_code == 0);

    const uint32_t climb_code = kClimb.encode(raw);
    assert(climb_code < (kClimb.sign_bit() << 1));
    const int32_t climb_decoded = kClimb.decode(climb_code);
    if (raw < 0) assert(climb_decoded <= 0);
    if (raw >= 0) assert(climb_decoded >= 0);

    const uint32_t any_code = __VERIFIER_nondet_uint() & kSpeed.largest_magnitude_code();
    const int32_t lo = kSpeed.decode(any_code);
    const int32_t mid = kSpeed.decode_middle(any_code);
    assert(mid >= lo);

#ifdef CANARY_BUG
    assert(speed_code < kSpeed.largest_magnitude_code());
#endif
    return 0;
}

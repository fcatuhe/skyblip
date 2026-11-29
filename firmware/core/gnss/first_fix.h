#ifndef SKYBLIP_CORE_GNSS_FIRST_FIX_H
#define SKYBLIP_CORE_GNSS_FIRST_FIX_H

#include <cstdint>

#include "core/flight/state.h"

namespace skyblip::gnss {

constexpr uint32_t kFirstFixSettleMs = 20000;
constexpr uint32_t kRefixSettleMs = 5000;

constexpr uint16_t kSettleResidualM = flight::kFlightSpeedMmS / 1000;
constexpr uint8_t kConvergedFixes = 3;

struct Convergence {
    bool fix_valid{false};
    bool residual_valid{false};
    bool height_solved{false};
    uint16_t residual_m{0};
};

class FirstFix {
   public:
    void observe(const Convergence& convergence, uint32_t now_ms);

    bool take_acquired();

    bool ever_fixed() const { return ever_fixed_; }
    uint32_t fix_since_ms() const { return fix_since_ms_; }

    bool settled(uint32_t now_ms) const;

    uint8_t converged_fixes() const { return converged_fixes_; }

   private:
    static bool converged(const Convergence& convergence);

    uint32_t fix_since_ms_{0};
    uint32_t settle_ms_{kFirstFixSettleMs};
    uint8_t converged_fixes_{0};
    bool fix_valid_{false};
    bool ever_fixed_{false};
    bool acquired_pending_{false};
};

}

#endif

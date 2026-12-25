#ifndef SKYBLIP_CORE_GNSS_UTC_ANCHOR_H
#define SKYBLIP_CORE_GNSS_UTC_ANCHOR_H

#include <cstdint>

#include "core/gnss/nmea.h"
#include "core/timing/slot.h"

namespace skyblip::gnss {

struct DatedSolution {
    uint32_t at_ms{0};
    bool trusted{false};
};

class UtcAnchor {
   public:
    static DatedSolution date(const GnssSolution& solution, uint32_t now_ms,
                              timing::ClockState& clock);
    static uint32_t latency_ceiling_ms(const GnssSolution& solution, uint32_t pass_ceiling_ms);
    static bool dates_the_edge(const GnssSolution& solution, const timing::ClockState& clock);

    void observe(const GnssSolution& solution, uint32_t fix_at_ms, uint32_t now_ms,
                 uint32_t pass_ceiling_ms, timing::ClockState& clock);

   private:
    bool relabels(int32_t off_ms, bool fixed);

    int32_t label_step_ms_{0};
    bool relabeled_{false};
    bool off_unmarked_{false};
};

}

#endif

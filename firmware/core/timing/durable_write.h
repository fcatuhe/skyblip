#ifndef SKYBLIP_CORE_TIMING_DURABLE_WRITE_H
#define SKYBLIP_CORE_TIMING_DURABLE_WRITE_H

#include <cstdint>

#include "core/timing/slot.h"

namespace skyblip::timing {

struct DwellPhase {
    uint32_t at_ms{0};
    int phase_ms{0};
    bool armed{false};
    bool burst_armed{false};
};

enum class DurableWriteVerdict : uint8_t { Idle = 0, Hold = 1, Place = 2, Forced = 3 };

class DurableWriteWindow {
   public:
    static constexpr uint32_t kWordWriteUs = 41;
    static constexpr uint32_t kPageEraseMs = 85;

    static constexpr uint32_t kSettingsBlobBytes = 64;
    static constexpr uint32_t kListBlobBytes = 180;
    static constexpr uint32_t kChannelBlobBytes = 11;
    static constexpr uint32_t kBlobWords =
        (kSettingsBlobBytes + kListBlobBytes + kChannelBlobBytes + 462 + 3) / 4;
    static constexpr uint32_t kWorstWriteMs =
        kPageEraseMs + (kBlobWords * kWordWriteUs + 999) / 1000;

    static constexpr uint32_t kPartialEraseMs = 4;

    static constexpr uint32_t kSettleMs = 750;

    static constexpr uint32_t kDeferCeilingMs = 3000;

    static constexpr uint32_t kViewStaleMs = 100;

    static_assert(kWorstWriteMs + static_cast<uint32_t>(kSwitchRetuneMs) <
                      static_cast<uint32_t>(dwell_of(kUplinkWindowMs).width_ms()),
                  "one settings write no longer fits inside the uplink dwell");
    static_assert(kPartialEraseMs < static_cast<uint32_t>(kSwitchRetuneMs),
                  "a forced write could move a dwell edge past the retune a switch keeps");
    static_assert(kDeferCeilingMs > kSettleMs + 1000,
                  "the settle and one whole second could spend the bound between them");

    void request(uint32_t now_ms);

    DurableWriteVerdict decide(const SlotPlan& plan, const DwellPhase& dwell,
                               uint32_t now_ms) const;

    void placed(uint32_t now_ms, bool forced);
    void refused(uint32_t now_ms, bool forced);

    bool pending() const { return pending_; }

    uint32_t waited_ms(uint32_t now_ms) const { return pending_ ? now_ms - first_request_ms_ : 0; }

    uint32_t requests() const { return requests_; }
    uint32_t writes() const { return writes_; }
    uint32_t forced() const { return forced_; }
    uint32_t worst_wait_ms() const { return worst_wait_ms_; }

    static bool free_at(const SlotPlan& plan, int phase_ms, uint32_t cost_ms);

    static bool free_now(const SlotPlan& plan, const DwellPhase& dwell, uint32_t now_ms,
                         uint32_t cost_ms);

   private:
    static bool placeable(const SlotPlan& plan, const DwellPhase& dwell, uint32_t now_ms);

    uint32_t requests_{0};
    uint32_t writes_{0};
    uint32_t forced_{0};
    uint32_t worst_wait_ms_{0};
    uint32_t first_request_ms_{0};
    uint32_t last_request_ms_{0};
    bool pending_{false};
};

}

#endif

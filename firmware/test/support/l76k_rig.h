#ifndef SKYBLIP_TEST_SUPPORT_L76K_RIG_H
#define SKYBLIP_TEST_SUPPORT_L76K_RIG_H

#include <cstdint>

#include "hardware/parts/l76k/l76k.h"
#include "hardware/parts/l76k/model.h"

namespace skyblip {

inline void run(parts::L76k& driver, models::L76k& chip, uint32_t from_ms, uint32_t to_ms) {
    for (uint32_t now_ms = from_ms; now_ms <= to_ms; now_ms += 10) {
        chip.tick(now_ms);
        driver.service(now_ms);
        driver.poll();
    }
}

constexpr uint32_t kBringUpLeadMs = parts::L76k::kWakeDelayMs + parts::L76k::kIdentifyWindowMs;

constexpr uint32_t kConfiguredMs =
    kBringUpLeadMs + (parts::L76k::kCommandCount - 1) * parts::L76k::kCommandGapMs +
    parts::L76k::kVerifyWindowMs + parts::L76k::kFactorySolutionPeriodMs +
    (parts::L76k::kRateCommandCount - 1) * parts::L76k::kCommandGapMs +
    parts::L76k::kRateVerifyWindowMs + 100;

}

#endif

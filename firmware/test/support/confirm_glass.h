#ifndef SKYBLIP_TEST_SUPPORT_CONFIRM_GLASS_H
#define SKYBLIP_TEST_SUPPORT_CONFIRM_GLASS_H

#include <cstdint>
#include <string>

#include "products/common/services/config_service.h"
#include "products/skyblip_go/pages/confirm.h"
#include "test/support/glass_text.h"

namespace skyblip {

inline uint32_t seconds_left_on(const ui::Canvas& canvas) {
    for (uint32_t seconds = common::kPromptCeilingMs / 1000u; seconds > 0; seconds--) {
        const std::string text = std::to_string(seconds) + " S";
        if (reads_in(canvas, text.c_str(), 0, go::kInterruptRuleY, go::kGlassWidth, go::kKeyTop,
                     go::kFrameScale))
            return seconds;
    }
    return 0;
}

}

#endif

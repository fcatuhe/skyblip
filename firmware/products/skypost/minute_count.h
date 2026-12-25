#ifndef SKYBLIP_PRODUCTS_SKYPOST_MINUTE_COUNT_H
#define SKYBLIP_PRODUCTS_SKYPOST_MINUTE_COUNT_H

#include <array>
#include <cstdint>
#include <numeric>

namespace skyblip::skypost {

class MinuteCount {
   public:
    void add(uint32_t now_ms, uint32_t count = 1) {
        advance(now_ms);
        seconds_[at_] += count;
    }

    uint32_t per_min(uint32_t now_ms) {
        advance(now_ms);
        return std::accumulate(seconds_.begin(), seconds_.end(), uint32_t{0});
    }

   private:
    static constexpr uint32_t kSeconds = 60;
    static constexpr uint32_t kSecondMs = 1000;

    void advance(uint32_t now_ms) {
        const uint32_t elapsed = (now_ms - opened_ms_) / kSecondMs;
        for (uint32_t i = 0; i < elapsed && i < kSeconds; i++) {
            at_ = (at_ + 1) % kSeconds;
            seconds_[at_] = 0;
        }
        opened_ms_ += elapsed * kSecondMs;
    }

    std::array<uint32_t, kSeconds> seconds_{};
    uint32_t at_{0};
    uint32_t opened_ms_{0};
};

}

#endif

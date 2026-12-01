#ifndef SKYBLIP_CORE_ANNUNCIATION_CALL_H
#define SKYBLIP_CORE_ANNUNCIATION_CALL_H

#include <cstdint>
#include <optional>

#include "core/traffic/alarm.h"

namespace skyblip::annunciation {

struct Call {
    traffic::Level announcing{traffic::Level::None};
    traffic::Level undismissed{traffic::Level::None};
    uint32_t announcement{0};
};

constexpr bool operator==(const Call& a, const Call& b) {
    return a.announcing == b.announcing && a.undismissed == b.undismissed &&
           a.announcement == b.announcement;
}

constexpr bool operator!=(const Call& a, const Call& b) { return !(a == b); }

struct FollowedCall {
    Call call{};
    uint32_t leader{0};
};

class Follower {
   public:
    struct Heard {
        traffic::Level level{traffic::Level::None};
        traffic::Level undismissed{traffic::Level::None};
        bool announced{false};
    };

    Heard follow(const FollowedCall& followed);
    void dismiss();
    void lose();

    std::optional<uint32_t> dismissed(uint32_t leader) const {
        return leader_ == leader ? dismissed_ : std::nullopt;
    }

   private:
    std::optional<uint32_t> leader_{};
    std::optional<uint32_t> heard_{};
    std::optional<uint32_t> dismissed_{};
};

}

#endif

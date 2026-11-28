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

class Follower {
   public:
    struct Heard {
        traffic::Level level{traffic::Level::None};
        traffic::Level undismissed{traffic::Level::None};
        bool announced{false};
    };

    Heard follow(const Call& call);
    void dismiss();
    void lose();

    std::optional<uint32_t> dismissed() const { return dismissed_; }

   private:
    std::optional<uint32_t> heard_{};
    std::optional<uint32_t> dismissed_{};
};

}

#endif

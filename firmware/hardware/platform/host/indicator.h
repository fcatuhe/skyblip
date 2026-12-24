#ifndef SKYBLIP_HARDWARE_PLATFORM_HOST_INDICATOR_H
#define SKYBLIP_HARDWARE_PLATFORM_HOST_INDICATOR_H

#include <cstdint>

#include "ports/indicator.h"

namespace skyblip::platform::host {

class Indicator : public ports::Indicator {
   public:
    void show(indication::Colour colour) override {
        lamp_ = colour;
        shows_++;
        if (colour != indication::Colour::None) lightings_++;
        parked_ = false;
    }

    void set_duty_permille(uint16_t permille) override {
        duty_permille_ = permille > kFullPermille ? kFullPermille : permille;
    }

    void park() override {
        lamp_ = indication::Colour::None;
        parked_ = true;
    }

    indication::Colour lamp() const { return lamp_; }
    uint16_t duty_permille() const { return duty_permille_; }
    bool lit() const { return lamp_ != indication::Colour::None; }
    bool parked() const { return parked_; }
    uint32_t shows() const { return shows_; }
    uint32_t lightings() const { return lightings_; }

   private:
    indication::Colour lamp_{indication::Colour::None};
    uint16_t duty_permille_{kFullPermille};
    uint32_t shows_{0};
    uint32_t lightings_{0};
    bool parked_{false};
};

}

#endif

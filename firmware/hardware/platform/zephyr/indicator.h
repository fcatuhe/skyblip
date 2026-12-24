#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_INDICATOR_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_INDICATOR_H
#if defined(__ZEPHYR__)

#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>

#include <cstdint>

#include "hardware/platform/zephyr/pwm.h"
#include "ports/indicator.h"

namespace skyblip::platform::zephyr {

class Indicator : public ports::Indicator {
   public:
    bool ready() const {
        return pwm_is_ready_dt(&green_pwm_) && pwm_is_ready_dt(&red_pwm_) &&
               pwm_is_ready_dt(&blue_pwm_);
    }

    void begin() {
        if (ready()) show(indication::Colour::None);
    }

    void show(indication::Colour colour, uint16_t duty_permille = kFullPermille) override {
        if (parked_) return;
        if (shown_ != indication::Colour::None && shown_ != colour) drive_colour(shown_, 0);
        shown_ = colour;
        if (shown_ != indication::Colour::None) drive_colour(shown_, duty_permille);
    }

    void park() override {
        if (shown_ != indication::Colour::None) {
            drive_colour(shown_, 0);
            shown_ = indication::Colour::None;
        }
        parked_ = true;
        disable_pwm(DT_REG_ADDR(DT_PWMS_CTLR(DT_ALIAS(led_green_pwm))),
                    DT_IRQN(DT_PWMS_CTLR(DT_ALIAS(led_green_pwm))));
    }

   private:
    static_assert(DT_REG_ADDR(DT_PWMS_CTLR(DT_ALIAS(led_green_pwm))) ==
                      DT_REG_ADDR(DT_PWMS_CTLR(DT_ALIAS(led_red_pwm))) &&
                  DT_REG_ADDR(DT_PWMS_CTLR(DT_ALIAS(led_green_pwm))) ==
                      DT_REG_ADDR(DT_PWMS_CTLR(DT_ALIAS(led_blue_pwm))));

    void drive_colour(indication::Colour colour, uint16_t permille) {
        switch (colour) {
            case indication::Colour::Green: set_pwm_permille(green_pwm_, permille); return;
            case indication::Colour::Red: set_pwm_permille(red_pwm_, permille); return;
            case indication::Colour::Blue: set_pwm_permille(blue_pwm_, permille); return;
            case indication::Colour::None: return;
        }
    }

    struct pwm_dt_spec green_pwm_ = PWM_DT_SPEC_GET(DT_ALIAS(led_green_pwm));
    struct pwm_dt_spec red_pwm_ = PWM_DT_SPEC_GET(DT_ALIAS(led_red_pwm));
    struct pwm_dt_spec blue_pwm_ = PWM_DT_SPEC_GET(DT_ALIAS(led_blue_pwm));
    indication::Colour shown_{indication::Colour::None};
    bool parked_{false};
};

}
#endif
#endif

#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_INDICATOR_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_INDICATOR_H
#if defined(__ZEPHYR__)

#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>

#include <cstdint>

#include "hardware/platform/zephyr/pwm.h"
#include "ports/indicator.h"

namespace skyblip::platform::zephyr {

class Indicator : public ports::Indicator {
   public:
    bool ready() const {
        return pwm_is_ready_dt(&green_pwm_) && pwm_is_ready_dt(&red_pwm_) &&
               pwm_is_ready_dt(&blue_pwm_) && gpio_is_ready_dt(&green_pin_) &&
               gpio_is_ready_dt(&red_pin_) && gpio_is_ready_dt(&blue_pin_);
    }

    void begin() {
        if (!ready()) return;
        parked_ = false;
        shown_ = indication::Colour::None;
        set_pwm_permille(green_pwm_, 0);
        set_pwm_permille(red_pwm_, 0);
        set_pwm_permille(blue_pwm_, 0);
    }

    void show(indication::Colour colour) override {
        if (parked_) return;
        if (shown_ != indication::Colour::None && shown_ != colour) drive_colour(shown_, 0);
        shown_ = colour;
        if (shown_ != indication::Colour::None) drive_colour(shown_, duty_permille_);
    }

    void set_duty_permille(uint16_t permille) override {
        duty_permille_ = permille > kFullPermille ? kFullPermille : permille;
        if (!parked_ && shown_ != indication::Colour::None) drive_colour(shown_, duty_permille_);
    }

    void park() override {
        if (shown_ != indication::Colour::None) {
            drive_colour(shown_, 0);
            shown_ = indication::Colour::None;
        }
        parked_ = true;
        disable_pwm(DT_REG_ADDR(DT_PWMS_CTLR(DT_ALIAS(led_green_pwm))),
                    DT_IRQN(DT_PWMS_CTLR(DT_ALIAS(led_green_pwm))));
        release(green_pin_);
        release(red_pin_);
        release(blue_pin_);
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

    static void release(const struct gpio_dt_spec& pin) {
        if (pin.port == nullptr) return;
        gpio_pin_configure_dt(&pin, GPIO_DISCONNECTED);
    }

    struct pwm_dt_spec green_pwm_ = PWM_DT_SPEC_GET(DT_ALIAS(led_green_pwm));
    struct pwm_dt_spec red_pwm_ = PWM_DT_SPEC_GET(DT_ALIAS(led_red_pwm));
    struct pwm_dt_spec blue_pwm_ = PWM_DT_SPEC_GET(DT_ALIAS(led_blue_pwm));
    struct gpio_dt_spec green_pin_ = GPIO_DT_SPEC_GET(DT_ALIAS(led_green), gpios);
    struct gpio_dt_spec red_pin_ = GPIO_DT_SPEC_GET(DT_ALIAS(led_red), gpios);
    struct gpio_dt_spec blue_pin_ = GPIO_DT_SPEC_GET(DT_ALIAS(led_blue), gpios);
    indication::Colour shown_{indication::Colour::None};
    uint16_t duty_permille_{kFullPermille};
    bool parked_{false};
};

}
#endif
#endif

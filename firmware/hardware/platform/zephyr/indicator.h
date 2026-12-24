#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_INDICATOR_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_INDICATOR_H
#if defined(__ZEPHYR__)

#include <hal/nrf_pwm.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>

#include <cstdint>

#include "ports/indicator.h"

namespace skyblip::platform::zephyr {

class Indicator : public ports::Indicator {
   public:
    Indicator(const struct gpio_dt_spec& green, const struct gpio_dt_spec& red,
              const struct gpio_dt_spec& blue)
        : green_(green), red_(red), blue_(blue) {}

    bool ready() const {
        return gpio_is_ready_dt(&green_) && gpio_is_ready_dt(&red_) && gpio_is_ready_dt(&blue_);
    }

    void begin() {
        if (ready()) show(indication::Colour::None);
    }

    void show(indication::Colour colour) override {
        drive(green_, colour == indication::Colour::Green);
        drive(red_, colour == indication::Colour::Red);
        drive(blue_, colour == indication::Colour::Blue);
    }

    void park() override {
        show(indication::Colour::None);
        release(green_);
        release(red_);
        release(blue_);
    }

   private:
    static void drive(const struct gpio_dt_spec& pin, bool on) {
        if (pin.port == nullptr) return;
        gpio_pin_configure_dt(&pin, on ? GPIO_OUTPUT_ACTIVE : GPIO_OUTPUT_INACTIVE);
    }

    static void release(const struct gpio_dt_spec& pin) {
        if (pin.port == nullptr) return;
        gpio_pin_configure_dt(&pin, GPIO_DISCONNECTED);
    }

    struct gpio_dt_spec green_;
    struct gpio_dt_spec red_;
    struct gpio_dt_spec blue_;
};

class PwmIndicator : public ports::Indicator {
   public:
    PwmIndicator(const struct pwm_dt_spec& green_pwm, const struct pwm_dt_spec& red_pwm,
                 const struct pwm_dt_spec& blue_pwm, const struct gpio_dt_spec& green_pin,
                 const struct gpio_dt_spec& red_pin, const struct gpio_dt_spec& blue_pin,
                 uintptr_t pwm_reg, unsigned int pwm_irq)
        : green_pwm_(green_pwm),
          red_pwm_(red_pwm),
          blue_pwm_(blue_pwm),
          green_pin_(green_pin),
          red_pin_(red_pin),
          blue_pin_(blue_pin),
          pwm_reg_(pwm_reg),
          pwm_irq_(pwm_irq) {}

    bool ready() const {
        return pwm_is_ready_dt(&green_pwm_) && pwm_is_ready_dt(&red_pwm_) &&
               pwm_is_ready_dt(&blue_pwm_) && gpio_is_ready_dt(&green_pin_) &&
               gpio_is_ready_dt(&red_pin_) && gpio_is_ready_dt(&blue_pin_);
    }

    void begin() {
        if (!ready()) return;
        parked_ = false;
        shown_ = indication::Colour::None;
        drive(green_pwm_, 0);
        drive(red_pwm_, 0);
        drive(blue_pwm_, 0);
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
        disable_pwm();
        release(green_pin_);
        release(red_pin_);
        release(blue_pin_);
    }

   private:
    static constexpr uint32_t kStopCeilingUs = 500;

    void drive_colour(indication::Colour colour, uint16_t permille) {
        switch (colour) {
            case indication::Colour::Green: drive(green_pwm_, permille); return;
            case indication::Colour::Red: drive(red_pwm_, permille); return;
            case indication::Colour::Blue: drive(blue_pwm_, permille); return;
            case indication::Colour::None: return;
        }
    }

    static void drive(const struct pwm_dt_spec& spec, uint16_t permille) {
        if (!pwm_is_ready_dt(&spec)) return;
        const uint16_t clamped = permille > kFullPermille ? kFullPermille : permille;
        const uint32_t pulse =
            static_cast<uint32_t>((uint64_t{spec.period} * clamped) / kFullPermille);
        pwm_set_pulse_dt(&spec, pulse);
    }

    void disable_pwm() {
        NRF_PWM_Type* pwm = reinterpret_cast<NRF_PWM_Type*>(pwm_reg_);
        irq_disable(pwm_irq_);
        nrf_pwm_int_disable(pwm, ~0u);
        if (nrf_pwm_enable_check(pwm)) {
            nrf_pwm_event_clear(pwm, NRF_PWM_EVENT_STOPPED);
            nrf_pwm_task_trigger(pwm, NRF_PWM_TASK_STOP);
            for (uint32_t waited_us = 0;
                 waited_us < kStopCeilingUs && !nrf_pwm_event_check(pwm, NRF_PWM_EVENT_STOPPED);
                 waited_us++)
                k_busy_wait(1);
        }
        nrf_pwm_disable(pwm);
    }

    static void release(const struct gpio_dt_spec& pin) {
        if (pin.port == nullptr) return;
        gpio_pin_configure_dt(&pin, GPIO_DISCONNECTED);
    }

    struct pwm_dt_spec green_pwm_;
    struct pwm_dt_spec red_pwm_;
    struct pwm_dt_spec blue_pwm_;
    struct gpio_dt_spec green_pin_;
    struct gpio_dt_spec red_pin_;
    struct gpio_dt_spec blue_pin_;
    uintptr_t pwm_reg_;
    unsigned int pwm_irq_;
    indication::Colour shown_{indication::Colour::None};
    uint16_t duty_permille_{kFullPermille};
    bool parked_{false};
};

}
#endif
#endif

#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_PWM_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_PWM_H
#if defined(__ZEPHYR__)

#include <hal/nrf_gpio.h>
#include <hal/nrf_pwm.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/irq.h>
#include <zephyr/kernel.h>

#include <cstdint>

#include "hardware/io/io.h"

namespace skyblip::platform::zephyr {

constexpr uint16_t kPwmFullPermille = 1000;
constexpr uint32_t kPwmStopCeilingUs = 500;

inline void set_pwm_permille(const struct pwm_dt_spec& spec, uint16_t permille) {
    if (!pwm_is_ready_dt(&spec)) return;
    const uint16_t clamped = permille > kPwmFullPermille ? kPwmFullPermille : permille;
    const uint32_t pulse =
        static_cast<uint32_t>((uint64_t{spec.period} * clamped) / kPwmFullPermille);
    pwm_set_pulse_dt(&spec, pulse);
}

inline void disable_pwm(uintptr_t address, unsigned int irq) {
    NRF_PWM_Type* pwm = reinterpret_cast<NRF_PWM_Type*>(address);
    uint32_t pins[NRF_PWM_CHANNEL_COUNT] = {};
    for (uint8_t channel = 0; channel < NRF_PWM_CHANNEL_COUNT; channel++)
        pins[channel] = nrf_pwm_pin_get(pwm, channel);
    irq_disable(irq);
    nrf_pwm_int_disable(pwm, ~0u);
    if (nrf_pwm_enable_check(pwm)) {
        nrf_pwm_event_clear(pwm, NRF_PWM_EVENT_STOPPED);
        nrf_pwm_task_trigger(pwm, NRF_PWM_TASK_STOP);
        for (uint32_t waited_us = 0;
             waited_us < kPwmStopCeilingUs && !nrf_pwm_event_check(pwm, NRF_PWM_EVENT_STOPPED);
             waited_us++)
            k_busy_wait(1);
    }
    nrf_pwm_disable(pwm);
    for (uint32_t pin : pins)
        if ((pin & PWM_PSEL_OUT_CONNECT_Msk) ==
            (PWM_PSEL_OUT_CONNECT_Connected << PWM_PSEL_OUT_CONNECT_Pos))
            nrf_gpio_cfg_default(pin);
}

class Pwm : public io::Pwm {
   public:
    explicit Pwm(const struct pwm_dt_spec& spec) : spec_(spec) {}

    void set_duty_permille(uint16_t permille) override { set_pwm_permille(spec_, permille); }

   private:
    struct pwm_dt_spec spec_;
};

}
#endif
#endif

#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_PWM_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_PWM_H
#if defined(__ZEPHYR__)

#include <zephyr/drivers/pwm.h>

#include "hardware/io/io.h"

namespace skyblip::platform::zephyr {

class Pwm : public io::Pwm {
   public:
    explicit Pwm(const struct pwm_dt_spec& spec) : spec_(spec) {}

    void set_duty_permille(uint16_t permille) override {
        if (!pwm_is_ready_dt(&spec_)) return;
        const uint16_t clamped = permille > 1000 ? 1000 : permille;
        const uint32_t pulse = static_cast<uint32_t>((uint64_t{spec_.period} * clamped) / 1000);
        pwm_set_pulse_dt(&spec_, pulse);
    }

   private:
    struct pwm_dt_spec spec_;
};

}
#endif
#endif

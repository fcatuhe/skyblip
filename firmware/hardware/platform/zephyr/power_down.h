#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_POWER_DOWN_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_POWER_DOWN_H
#if defined(__ZEPHYR__)

#include <hal/nrf_gpio.h>
#include <hal/nrf_twim.h>
#include <hal/nrf_uarte.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/dt-bindings/pinctrl/nrf-pinctrl.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/sys/reboot.h>

#include "core/power/reset_reason.h"
#include "core/power/shutdown.h"
#include "core/power/wake.h"
#include "hardware/platform/zephyr/dfu.h"
#include "hardware/platform/zephyr/reset_causes.h"
#include "hardware/platform/zephyr/supply_monitor.h"

namespace skyblip::platform::zephyr {

#define SKYBLIP_PSEL(node, group, index) \
    DT_PROP_BY_IDX(DT_CHILD(DT_PINCTRL_BY_NAME(node, default, 0), group), psels, index)

constexpr uint32_t pin_of(uint32_t psel) { return (psel >> NRF_PIN_POS) & NRF_PIN_MSK; }
constexpr uint32_t function_of(uint32_t psel) { return (psel >> NRF_FUN_POS) & NRF_FUN_MSK; }

constexpr uint32_t kUarteStopTimeoutUs = 21000;
constexpr uint32_t kUarteStopPollUs = 10;

class PowerDown : protected power::PowerDownSink {
   public:
    explicit PowerDown(power::DfuButton factory_dfu_button)
        : factory_dfu_button_(factory_dfu_button) {}

    void read_causes() {
        if (causes_read_) return;
        causes_read_ = true;
        causes_ = read_reset_causes();
        hwinfo_clear_reset_cause();
    }

    void arm_supply_monitor() { supply_monitor_.arm(); }

    power::ResetCause reset_causes() const { return causes_; }
    bool take_supply_warning() { return supply_monitor_.take_warning(); }

    void system_off(power::Switch power_switch) {
        power_switch_ = power_switch;
        (void)write_boot_magic(Dfu::boot_magic_for_system_off(factory_dfu_button_, power_switch));
        power::power_down(*this);
        clear_stale_latches();
        sys_poweroff();
    }

    [[noreturn]] void restart() {
        (void)write_boot_magic(power::kNoBootloaderMagic);
        sys_reboot(SYS_REBOOT_COLD);
    }

   protected:
    bool button_wakes() const { return power::button_wakes(factory_dfu_button_, power_switch_); }

    static void lower(const struct gpio_dt_spec& pin) {
        (void)gpio_pin_configure_dt(&pin, GPIO_OUTPUT_INACTIVE);
    }

    static void release(const struct gpio_dt_spec& pin) {
        (void)gpio_pin_configure_dt(&pin, GPIO_INPUT);
        (void)gpio_pin_configure_dt(&pin, GPIO_DISCONNECTED);
    }

    static void disable_twim(uintptr_t address, unsigned int irq) {
        irq_disable(irq);
        nrf_twim_disable(reinterpret_cast<NRF_TWIM_Type*>(address));
    }

    static void stop_uarte(uintptr_t address, unsigned int irq) {
        NRF_UARTE_Type* uarte = reinterpret_cast<NRF_UARTE_Type*>(address);
        irq_disable(irq);
        nrf_uarte_shorts_disable(uarte,
                                 NRF_UARTE_SHORT_ENDRX_STARTRX | NRF_UARTE_SHORT_ENDRX_STOPRX);
        nrf_uarte_event_clear(uarte, NRF_UARTE_EVENT_RXTO);
        nrf_uarte_event_clear(uarte, NRF_UARTE_EVENT_TXSTOPPED);
        nrf_uarte_task_trigger(uarte, NRF_UARTE_TASK_STOPRX);
        nrf_uarte_task_trigger(uarte, NRF_UARTE_TASK_STOPTX);
        for (uint32_t waited_us = 0; waited_us < kUarteStopTimeoutUs;
             waited_us += kUarteStopPollUs) {
            if (nrf_uarte_event_check(uarte, NRF_UARTE_EVENT_RXTO) &&
                nrf_uarte_event_check(uarte, NRF_UARTE_EVENT_TXSTOPPED))
                break;
            k_busy_wait(kUarteStopPollUs);
        }
        nrf_uarte_disable(uarte);
    }

    static void arm_wake(const struct gpio_dt_spec& button) {
        (void)gpio_pin_configure_dt(&button, GPIO_INPUT);
        (void)gpio_pin_interrupt_configure_dt(&button, GPIO_INT_LEVEL_ACTIVE);
    }

   private:
    SupplyMonitor supply_monitor_{};
    power::DfuButton factory_dfu_button_;
    power::Switch power_switch_{power::Switch::Button};
    power::ResetCause causes_{power::ResetCause::None};
    bool causes_read_{false};
};

}
#endif
#endif

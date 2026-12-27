#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_POWER_DOWN_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_POWER_DOWN_H
#if defined(__ZEPHYR__)

#include <hal/nrf_gpio.h>
#include <hal/nrf_power.h>
#include <hal/nrf_twim.h>
#include <hal/nrf_uarte.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/dt-bindings/pinctrl/nrf-pinctrl.h>
#include <zephyr/kernel.h>
#include <zephyr/retention/retention.h>
#include <zephyr/sys/poweroff.h>
#include <zephyr/sys/reboot.h>

#include <optional>

#include "core/power/charge_path.h"
#include "core/power/reset_reason.h"
#include "core/power/retained.h"
#include "core/power/shutdown.h"
#include "core/power/wake.h"
#include "hardware/platform/zephyr/dfu.h"
#include "hardware/platform/zephyr/reset_causes.h"
#include "hardware/platform/zephyr/supply_monitor.h"
#if defined(CONFIG_USB_DEVICE_STACK_NEXT)
#include "hardware/platform/zephyr/usb_link.h"
#endif

namespace skyblip::platform::zephyr {

#define SKYBLIP_PSEL(node, group, index) \
    DT_PROP_BY_IDX(DT_CHILD(DT_PINCTRL_BY_NAME(node, default, 0), group), psels, index)

constexpr uint32_t pin_of(uint32_t psel) { return (psel >> NRF_PIN_POS) & NRF_PIN_MSK; }
constexpr uint32_t function_of(uint32_t psel) { return (psel >> NRF_FUN_POS) & NRF_FUN_MSK; }

constexpr uint32_t kUarteStopTimeoutUs = 21000;
constexpr uint32_t kUarteStopPollUs = 10;

class PowerDown : protected power::PowerDownSink {
   public:
    explicit PowerDown(power::DfuButton factory_dfu_button, bool charges_while_off = false)
        : factory_dfu_button_(factory_dfu_button), charges_while_off_(charges_while_off) {}

    void read_causes() {
        if (causes_read_) return;
        causes_read_ = true;
        causes_ = read_reset_causes();
        hwinfo_clear_reset_cause();
    }

    void arm_supply_monitor() { supply_monitor_.arm(); }

    power::ResetCause reset_causes() const { return causes_; }
    bool take_supply_warning() { return supply_monitor_.take_warning(); }

    power::CellOnGlass cell_on_glass() const { return retained().cell_on_glass; }
    void set_cell_on_glass(power::CellOnGlass word) {
        power::Retained kept = retained();
        kept.cell_on_glass = word;
        retain(kept);
    }
    bool went_dark_flat() const { return retained().went_dark_flat; }
    void set_went_dark_flat(bool flat) {
        power::Retained kept = retained();
        kept.went_dark_flat = flat;
        retain(kept);
    }
    power::Underway underway() const { return retained().underway; }
    void set_underway(power::Underway underway) {
        power::Retained kept = retained();
        kept.underway = underway;
        retain(kept);
    }

    static bool take_external_power_rose() {
        const bool hardware = nrf_power_event_check(NRF_POWER, NRF_POWER_EVENT_USBDETECTED);
        nrf_power_event_clear(NRF_POWER, NRF_POWER_EVENT_USBDETECTED);
#if defined(CONFIG_USB_DEVICE_STACK_NEXT)
        return usb_link::take_vbus_rose() || hardware;
#else
        return hardware;
#endif
    }

    void system_off(power::Switch power_switch) {
        power_switch_ = power_switch;
        (void)write_boot_magic(Dfu::boot_magic_for_system_off(factory_dfu_button_, power_switch));
        const bool vbus_before = nrf_power_usbregstatus_vbusdet_get(NRF_POWER);
#if defined(CONFIG_USB_DEVICE_STACK_NEXT)
        usb_link::shutdown();
#endif
        power::power_down(*this);
        clear_stale_latches();
        const bool vbus_now = nrf_power_usbregstatus_vbusdet_get(NRF_POWER);
        const bool vbus_rose = take_external_power_rose() || (!vbus_before && vbus_now);
        if (const std::optional<power::Underway> underway = power::restart_on_system_off(
                charges_while_off_, Dfu::recovery_armed(), power_switch, vbus_now, vbus_rose))
            restart(*underway);
        sys_poweroff();
    }

    [[noreturn]] void restart(power::Underway underway) {
        set_underway(underway);
        (void)write_boot_magic(power::kNoBootloaderMagic);
        sys_reboot(SYS_REBOOT_COLD);
    }

   protected:
    bool button_wakes() const {
        return power::button_wakes(factory_dfu_button_, Dfu::recovery_armed(), power_switch_);
    }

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
    static power::Retained retained() { return power::decode(read_retained_byte()); }
    static void retain(const power::Retained& kept) { write_retained_byte(power::encode(kept)); }

    static uint8_t read_retained_byte() {
#if DT_NODE_EXISTS(DT_NODELABEL(power_retention))
        const struct device* area = DEVICE_DT_GET(DT_NODELABEL(power_retention));
        uint8_t byte = 0;
        if (!device_is_ready(area)) return 0;
        if (retention_read(area, 0, &byte, sizeof(byte)) != 0) return 0;
        return byte;
#else
        return 0;
#endif
    }

    static void write_retained_byte(uint8_t byte) {
#if DT_NODE_EXISTS(DT_NODELABEL(power_retention))
        const struct device* area = DEVICE_DT_GET(DT_NODELABEL(power_retention));
        if (!device_is_ready(area)) return;
        (void)retention_write(area, 0, &byte, sizeof(byte));
#else
        (void)byte;
#endif
    }

    SupplyMonitor supply_monitor_{};
    power::DfuButton factory_dfu_button_;
    bool charges_while_off_;
    power::Switch power_switch_{power::Switch::Button};
    power::ResetCause causes_{power::ResetCause::None};
    bool causes_read_{false};
};

}
#endif
#endif

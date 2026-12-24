#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_MESHTRACKER_X1_LINES_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_MESHTRACKER_X1_LINES_H
#if defined(__ZEPHYR__)

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>

#include <cstdint>

#include "core/events/sensor.h"
#include "core/util/result.h"
#include "hardware/platform/zephyr/bluetooth_tag.h"
#include "hardware/platform/zephyr/board_lines.h"
#include "ports/capabilities.h"

namespace skyblip::platform::zephyr {

class MeshtrackerX1Lines : public BoardLines {
   public:
    Status begin() {
        if (begin_inputs() != Status::Ok) return Status::Down;
        storage_mounted_ = key_value_.begin() == Status::Ok;
        annunciator_.begin();
        indicator_.begin();
        return Status::Ok;
    }

    Status begin_inputs() {
        if (!gpios_ready()) return Status::Down;
        if (!input(button_) || !input(charge_status_) || !input(charge_done_)) return Status::Down;
        return Status::Ok;
    }

    static uint16_t bluetooth_tag() { return zephyr::bluetooth_tag(); }
    bool storage_mounted() const { return storage_mounted_; }

    bool charging() { return gpio_pin_get_dt(&charge_status_) == 1; }
    // TODO: fc 28nov26 P1.03's polarity from Meshtastic and SoftRF, unverified until #169
    events::ChargerLine charger_line() {
        return charging() ? events::ChargerLine::Charging : events::ChargerLine::Released;
    }
    bool charged() { return gpio_pin_get_dt(&charge_done_) == 1; }

    ports::Capabilities capabilities() const {
        ports::Capabilities found = common_capabilities();
        if (gpio_is_ready_dt(&button_)) found |= ports::Capability::Contacts;
        if (pwm_is_ready_dt(&buzzer_)) found |= ports::Capability::Buzzer;
        if (device_is_ready(flash_device_)) found |= ports::Capability::Storage;
        return found;
    }

   private:
    static bool input(const struct gpio_dt_spec& pin) {
        return gpio_pin_configure_dt(&pin, GPIO_INPUT) == 0;
    }

    const struct device* flash_device_{DEVICE_DT_GET(DT_NODELABEL(ext_flash))};
    struct gpio_dt_spec charge_status_ = GPIO_DT_SPEC_GET(DT_ALIAS(charge_status), gpios);
    struct gpio_dt_spec charge_done_ = GPIO_DT_SPEC_GET(DT_ALIAS(charge_done), gpios);
    bool storage_mounted_{false};
};

}
#endif
#endif

#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_MESHTRACKER_X1_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_MESHTRACKER_X1_H
#if defined(__ZEPHYR__)

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pinctrl.h>

#include "core/util/result.h"
#include "hardware/platform/zephyr/adsb_receiver.h"
#include "hardware/platform/zephyr/ag3335.h"
#include "hardware/platform/zephyr/bluetooth_tag.h"
#include "hardware/platform/zephyr/device_id.h"
#include "hardware/platform/zephyr/dfu.h"
#include "hardware/platform/zephyr/flash_region.h"
#include "hardware/platform/zephyr/io.h"
#include "hardware/platform/zephyr/link.h"
#include "hardware/platform/zephyr/loop_wake.h"
#include "hardware/platform/zephyr/meshtracker_x1_lines.h"
#include "hardware/platform/zephyr/meshtracker_x1_power.h"
#include "hardware/platform/zephyr/polled_spim.h"
#include "hardware/platform/zephyr/random.h"
#include "ports/capabilities.h"
#include "ports/null.h"

PINCTRL_DT_DEFINE(DT_ALIAS(radio_spi));

namespace skyblip::platform::zephyr {

static_assert(!IS_ENABLED(CONFIG_SKYBLIP_ACTIVATION),
              "Bravo is never activated, so the X1 provisions no unit key");

class MeshtrackerX1 {
   public:
    using AdsbReceiver = zephyr::AdsbReceiver;

    explicit MeshtrackerX1(power::DfuButton factory_dfu_button)
        : system_power_{factory_dfu_button, true} {}

    // INFO: fc 12nov26 what the boot path is decided on: why the SoC woke, the button and the cell
    void begin_wake() {
        system_power_.read_causes();
        (void)lines_.begin_inputs();
    }

    Status begin() {
        system_power_.arm_supply_monitor();
        if (lines_.begin() != Status::Ok) return Status::Down;
        (void)wake_on_edges(button_, button_edges_);
        if (!radio_spi_.ready()) return Status::Down;
        (void)gnss_.begin();
        // TODO: fc 12nov26 P0.09 powers the YSN8900 per SoftRF and Seeed, unverified until #169
        (void)gpio_pin_configure_dt(&rtc_enable_, GPIO_OUTPUT_ACTIVE);
        (void)log_flash_.begin();
        (void)link_.begin();
        return Status::Ok;
    }

    void wire(const io::PinMap&) {}

    io::Spi& spi(io::BusId) { return radio_spi_; }
    io::Uart& uart(io::BusId) { return gnss_.uart(); }
    io::I2c& i2c(io::BusId bus) { return lines_.i2c(bus); }
    io::Gpio& gpio() { return lines_.gpio(); }
    io::Delay& delay() { return lines_.delay(); }
    const struct gpio_dt_spec& radio_irq() const { return radio_irq_; }

    zephyr::Clock& clock() { return lines_.clock(); }
    zephyr::Link& link() { return link_; }
    zephyr::KeyValueStore& key_value() { return lines_.key_value(); }
    zephyr::FlashRegion& log_flash() { return log_flash_; }
    zephyr::Annunciator& annunciator() { return lines_.annunciator(); }
    zephyr::Indicator& indicator() { return lines_.indicator(); }
    zephyr::Dfu& dfu() { return dfu_; }
    zephyr::DieTemperature& die_temperature() { return lines_.die_temperature(); }
    zephyr::Pps& pps() { return gnss_.pps(); }
    zephyr::Watchdog& watchdog() { return lines_.watchdog(); }
    MeshtrackerX1Power& system_power() { return system_power_; }
    ports::KeylessIdentity& identity() { return identity_; }
    zephyr::Random& random() { return random_; }

    bool button_down() { return lines_.button_down(); }
    bool read_divider_mv(uint16_t& out_mv) { return lines_.read_divider_mv(out_mv); }
    bool external_power() { return lines_.external_power(); }
    events::ChargerLine charger_line() { return lines_.charger_line(); }
    static bool take_external_power_rose() { return PowerDown::take_external_power_rose(); }

    // INFO: fc 12nov26 the board grants the radio, the barometer and the haptic driver from their
    // probes
    ports::Capabilities capabilities() const {
        ports::Capabilities found =
            lines_.capabilities() | ports::Capability::Link | ports::Capability::Dfu;
        if (device_is_ready(gnss_uart_device_)) found |= ports::Capability::Gnss;
        return found;
    }

   private:
    // TODO: fc 27nov26 build 2873's 8 MHz, until a capture clears the X1's traces at 16 (DS 3.7.2)
    static constexpr uint32_t kRadioSpiHz = 8000000U;

    MeshtrackerX1Power system_power_;
    MeshtrackerX1Lines lines_{};
    const struct device* gnss_uart_device_{DEVICE_DT_GET(DT_ALIAS(gnss_uart))};
    struct gpio_dt_spec radio_cs_ = GPIO_DT_SPEC_GET_BY_IDX(DT_ALIAS(radio_spi), cs_gpios, 0);
    struct gpio_dt_spec button_ = GPIO_DT_SPEC_GET(DT_ALIAS(button), gpios);
    struct gpio_callback button_edges_{};
    struct gpio_dt_spec radio_irq_ = GPIO_DT_SPEC_GET(DT_NODELABEL(radio_irq_gpio), gpios);
    struct gpio_dt_spec rtc_enable_ = GPIO_DT_SPEC_GET(DT_ALIAS(rtc_enable), gpios);
    PolledSpim radio_spi_{
        PolledSpimWiring{reinterpret_cast<NRF_SPIM_Type*>(DT_REG_ADDR(DT_ALIAS(radio_spi))),
                         PINCTRL_DT_DEV_CONFIG_GET(DT_ALIAS(radio_spi)), kRadioSpiHz,
                         DT_PROP(DT_ALIAS(radio_spi), rx_delay),
                         BIT_MASK(DT_PROP(DT_ALIAS(radio_spi), easydma_maxcnt_bits)), radio_cs_}};
    Ag3335Wiring gnss_{};
    FlashRegion log_flash_{PARTITION_ID(log_partition)};
    Dfu dfu_{};
    zephyr::Link& link_{zephyr::link()};
    ports::KeylessIdentity identity_{zephyr::device_id(), zephyr::bluetooth_tag()};
    zephyr::Random random_{};
};

}  // namespace skyblip::platform::zephyr
#endif  // __ZEPHYR__
#endif

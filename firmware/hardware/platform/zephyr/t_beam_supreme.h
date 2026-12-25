#ifndef SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_T_BEAM_SUPREME_H
#define SKYBLIP_HARDWARE_PLATFORM_ZEPHYR_T_BEAM_SUPREME_H
#if defined(__ZEPHYR__)

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>

#include <cstdint>
#include <cstdio>
#include <optional>

#include "boards/lilygo/t_beam_supreme/glass.h"
#include "boards/lilygo/t_beam_supreme/pins.h"
#include "core/bus/bus.h"
#include "core/dfu/update.h"
#include "core/power/reset_reason.h"
#include "hardware/parts/axp2101/axp2101.h"
#include "hardware/parts/bme280/bme280.h"
#include "hardware/parts/l76k/l76k.h"
#include "hardware/parts/sh1106/sh1106.h"
#include "hardware/parts/sx1262/sx1262.h"
#include "hardware/platform/zephyr/clock.h"
#include "hardware/platform/zephyr/dfu.h"
#include "hardware/platform/zephyr/flash_region.h"
#include "hardware/platform/zephyr/identity.h"
#include "hardware/platform/zephyr/io.h"
#include "hardware/platform/zephyr/kvstore.h"
#include "hardware/platform/zephyr/link.h"
#include "hardware/platform/zephyr/loop_wake.h"
#include "hardware/platform/zephyr/pps.h"
#include "hardware/platform/zephyr/random.h"
#include "hardware/platform/zephyr/reset_causes.h"
#include "hardware/platform/zephyr/rf.h"
#include "hardware/platform/zephyr/station_network.h"
#include "hardware/platform/zephyr/watchdog.h"

namespace skyblip::platform::zephyr {

static_assert(IS_ENABLED(CONFIG_SKYBLIP_ACTIVATION),
              "the T-Beam Supreme provisions the unit key, which only an activated product trusts");

class TBeamSupreme {
   public:
    static constexpr uint32_t kRailSettleMs = 100;
    static constexpr uint32_t kBarometerPeriodMs = 1000;
    static constexpr uint32_t kBarometerRetryPeriodMs = 10000;
    static constexpr uint32_t kConversionMs = parts::Bme280::kMeasurementUs / 1000 + 5;

    TBeamSupreme(bus::Bus& bus, bus::RfQueue& radio_events)
        : bus_(bus), rf_{radio_, clock_, radio_events} {}

    Status begin() {
        reset_reason_ = power::classify(read_reset_causes());
        if (!device_is_ready(gpio0_) || !device_is_ready(gpio1_)) return Status::Down;
        (void)key_value_.begin();
        (void)staging_.begin();
        (void)power_manager_.begin();
        k_msleep(kRailSettleMs);
        (void)panel_.begin();
        (void)bme280_.begin();
        (void)gpio_pin_configure_dt(&gnss_wake_, GPIO_OUTPUT_ACTIVE);
        (void)gnss_uart_.begin();
        (void)pps_.begin();
        (void)gpio_pin_configure_dt(&button_, GPIO_INPUT);
        (void)wake_on_edges(button_, button_edges_);
        link_.deliver_to(bus_);
        (void)link_.begin();
        (void)identity_.begin();
        return begin_network();
    }

    void pump(uint32_t now_ms) {
        pump_gnss(now_ms);
        pump_button(now_ms);
        pump_barometer(now_ms);
    }

    zephyr::Clock& clock() { return clock_; }
    zephyr::Random& random() { return random_; }
    zephyr::Rf& rf() { return rf_; }
    zephyr::Link& link() { return link_; }
    parts::Axp2101& power_manager() { return power_manager_; }
    zephyr::StationNetwork& network() { return network_; }
    zephyr::Dfu& dfu() { return dfu_; }
    zephyr::FlashRegion& staging() { return staging_; }
    zephyr::KeyValueStore& key_value() { return key_value_; }
    boards::t_beam_supreme::Glass& glass() { return glass_; }
    zephyr::Identity& identity() { return identity_; }
    zephyr::Pps& pps() { return pps_; }
    zephyr::Watchdog& watchdog() { return watchdog_; }
    power::ResetReason reset_reason() const { return reset_reason_; }

   private:
    static constexpr struct spi_config kRadioSpiConfig = {
        .frequency = 8000000U,
        .operation = SPI_WORD_SET(8) | SPI_TRANSFER_MSB | SPI_OP_MODE_CONTROLLER,
        .slave = 0,
        .cs = {},
    };

    Status begin_network() {
        const identity::DeviceId id = identity_.device_id();
        char callsign[AprsFeed::kCallsignBytes];
        std::snprintf(callsign, sizeof(callsign), "SP%02X%02X%02X", id[id.size() - 3],
                      id[id.size() - 2], id[id.size() - 1]);
        ports::ImageVersion running{};
        (void)dfu_.running_version(running);
        char version[dfu::kVersionTextBytes + 1]{};
        (void)dfu::format_version(running, version, sizeof(version));
        return network_.begin(callsign, version);
    }

    void pump_gnss(uint32_t now_ms) {
        gnss_.service(now_ms);
        if (gnss_.poll(now_ms)) (void)bus_.gnss.push(gnss_.solution());
    }

    void pump_button(uint32_t now_ms) {
        const bool down = gpio_pin_get_dt(&button_) == 1;
        if (down == button_down_) {
            button_moved_ms_.reset();
        } else if (!button_moved_ms_) {
            button_moved_ms_ = now_ms;
        } else if (now_ms - *button_moved_ms_ >= boards::t_beam_supreme::kButtonHoldMs) {
            button_down_ = down;
            button_moved_ms_.reset();
            (void)bus_.input.push(events::ContactEvent{events::Contact::Button, down, now_ms});
        }
    }

    void pump_barometer(uint32_t now_ms) {
        if (converting_) {
            if (now_ms - barometer_ms_ < kConversionMs) return;
            converting_ = false;
            parts::Bme280::Reading reading{};
            if (bme280_.read(reading))
                (void)bus_.barometer.push(events::BarometerSample{
                    reading.pressure_mpa,
                    barometer_ms_ + parts::Bme280::kConversionMidpointMs,
                    reading.temperature_dc,
                    true,
                });
        } else if (now_ms - barometer_ms_ >= barometer_rest_ms_) {
            barometer_ms_ = now_ms;
            converting_ = bme280_.trigger();
            barometer_rest_ms_ = converting_ ? kBarometerPeriodMs : kBarometerRetryPeriodMs;
            if (!converting_) (void)bme280_.begin();
        }
    }

    const struct device* gpio0_{DEVICE_DT_GET(DT_NODELABEL(gpio0))};
    const struct device* gpio1_{DEVICE_DT_GET(DT_NODELABEL(gpio1))};
    struct gpio_dt_spec radio_cs_ = GPIO_DT_SPEC_GET_BY_IDX(DT_ALIAS(radio_spi), cs_gpios, 0);
    struct gpio_dt_spec gnss_wake_ = GPIO_DT_SPEC_GET(DT_ALIAS(gnss_wake), gpios);
    struct gpio_dt_spec button_ = GPIO_DT_SPEC_GET(DT_ALIAS(button), gpios);
    struct gpio_callback button_edges_{};

    bus::Bus& bus_;
    zephyr::Clock clock_{};
    zephyr::Random random_{};
    Gpio gpio_{gpio0_, gpio1_};
    Delay delay_{};
    I2c sensor_i2c_{DEVICE_DT_GET(DT_ALIAS(sensor_i2c))};
    I2c power_i2c_{DEVICE_DT_GET(DT_ALIAS(pmu_i2c))};
    Spi radio_spi_{DEVICE_DT_GET(DT_ALIAS(radio_spi)), kRadioSpiConfig, radio_cs_};
    Uart gnss_uart_{DEVICE_DT_GET(DT_ALIAS(gnss_uart))};

    parts::Axp2101 power_manager_{power_i2c_};
    parts::Sh1106 panel_{sensor_i2c_};
    boards::t_beam_supreme::Glass glass_{panel_};
    parts::Bme280 bme280_{sensor_i2c_};
    parts::L76k gnss_{ports::SolutionRate::Second, gnss_uart_, gnss_uart_};
    parts::Sx1262 radio_{radio_spi_,
                         gpio_,
                         delay_,
                         boards::t_beam_supreme::kRadioBusy,
                         boards::t_beam_supreme::kRadioReset,
                         boards::t_beam_supreme::kRadioDio1};

    zephyr::Rf rf_;
    zephyr::Link& link_{zephyr::link()};
    StationNetwork network_{};
    zephyr::Dfu dfu_{};
    zephyr::FlashRegion staging_{PARTITION_ID(slot1_partition)};
    zephyr::KeyValueStore key_value_{};
    zephyr::Identity identity_{random_};
    zephyr::Pps pps_{};
    zephyr::Watchdog watchdog_{};

    power::ResetReason reset_reason_{power::ResetReason::Unknown};
    bool button_down_{false};
    std::optional<uint32_t> button_moved_ms_{};
    uint32_t barometer_ms_{0};
    uint32_t barometer_rest_ms_{0};
    bool converting_{false};
};

}
#endif
#endif

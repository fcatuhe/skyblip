#ifndef SKYBLIP_HARDWARE_PLATFORM_CONTRACT_H
#define SKYBLIP_HARDWARE_PLATFORM_CONTRACT_H

#include <cstdint>
#include <type_traits>
#include <utility>

#include "core/events/sensor.h"
#include "core/power/reset_reason.h"
#include "core/power/wake.h"
#include "core/util/result.h"
#include "core/util/sha256.h"
#include "core/util/span.h"
#include "hardware/io/io.h"
#include "hardware/parts/bme280/bme280.h"
#include "hardware/parts/ssd1681/panel.h"
#include "hardware/parts/ssd1681/ssd1681.h"
#include "ports/annunciator.h"
#include "ports/capabilities.h"
#include "ports/central.h"
#include "ports/clock.h"
#include "ports/dfu.h"
#include "ports/die_temperature.h"
#include "ports/flash_region.h"
#include "ports/identity.h"
#include "ports/indicator.h"
#include "ports/kvstore.h"
#include "ports/link.h"
#include "ports/random.h"

namespace skyblip::platform {

struct BarometerReading {
    uint32_t pressure_mpa{0};
    int16_t temperature_dc{0};
    bool temperature_valid{false};
};

template <class Platform>
constexpr bool fills_the_platform_contract() {
    using Self = Platform&;

    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().spi(io::BusId::Radio)), io::Spi&>,
        "platform: spi(io::BusId) -> io::Spi&");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().half_duplex(io::BusId::Epd)),
                              io::HalfDuplexSpi&>,
        "platform: half_duplex(io::BusId) -> io::HalfDuplexSpi&, which clocks bytes in on "
        "the one data line a bus writes on");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().i2c(io::BusId::Sensor)), io::I2c&>,
        "platform: i2c(io::BusId) -> io::I2c&");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().uart(io::BusId::Gnss)), io::Uart&>,
        "platform: uart(io::BusId) -> io::Uart&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().uart_rate(io::BusId::Gnss)),
                                        io::UartRate&>,
                  "platform: uart_rate(io::BusId) -> io::UartRate&, the receiver's baud");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().gpio()), io::Gpio&>,
                  "platform: gpio() -> io::Gpio&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().delay()), io::Delay&>,
                  "platform: delay() -> io::Delay&, the windows a datasheet asks a part to hold");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().backlight()), io::Pwm&>,
                  "platform: backlight() -> io::Pwm&, the panel's front light");
    static_assert(
        std::is_void_v<decltype(std::declval<Self>().wire(std::declval<const io::PinMap&>()))>,
        "platform: wire(const io::PinMap&), the board's map of the lines a part drives");

    static_assert(std::is_convertible_v<decltype(std::declval<Self>().clock()), ports::Clock&>,
                  "platform: clock() -> ports::Clock&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().link()), ports::Link&>,
                  "platform: link() -> ports::Link&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().central()), ports::Central&>,
                  "platform: central() -> ports::Central&, the Go's link to its Bravo");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().key_value()), ports::KeyValueStore&>,
        "platform: key_value() -> ports::KeyValueStore&");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().log_flash()), ports::FlashRegion&>,
        "platform: log_flash() -> ports::FlashRegion&");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().annunciator()), ports::Annunciator&>,
        "platform: annunciator() -> ports::Annunciator&");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().indicator()), ports::Indicator&>,
        "platform: indicator() -> ports::Indicator&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().dfu()), ports::Dfu&>,
                  "platform: dfu() -> ports::Dfu&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().die_temperature()),
                                        ports::DieTemperature&>,
                  "platform: die_temperature() -> ports::DieTemperature&");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().watchdog().arm()), Status>,
                  "platform: watchdog().arm() -> Status, the one window prj.conf sets");
    static_assert(std::is_void_v<decltype(std::declval<Self>().watchdog().feed())>,
                  "platform: watchdog().feed()");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().system_power().reset_causes()),
                              power::ResetCause>,
        "platform: system_power().reset_causes() -> power::ResetCause, read once at boot");
    static_assert(std::is_void_v<decltype(std::declval<Self>().system_power().system_off(
                      power::Switch::Button))>,
                  "platform: system_power().system_off(power::Switch)");
    static_assert(std::is_void_v<decltype(std::declval<Self>().system_power().restart(
                      power::Underway::Running))>,
                  "platform: system_power().restart(power::Underway), what the restart resumes");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().system_power().underway()),
                                        power::Underway>,
                  "platform: system_power().underway() -> power::Underway, kept through a reset");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().system_power().take_supply_warning()),
                              bool>,
        "platform: system_power().take_supply_warning() -> bool, false with no comparator");
    static_assert(
        std::is_convertible_v<
            decltype(std::declval<Self>().system_power().take_external_power_rose()), bool>,
        "platform: system_power().take_external_power_rose() -> bool, reads and clears "
        "USBDETECTED");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().system_power().cell_on_glass()),
                              power::CellOnGlass>,
        "platform: system_power().cell_on_glass() -> power::CellOnGlass, kept across "
        "SYSTEM OFF with set_cell_on_glass()");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().system_power().went_dark_flat()), bool>,
        "platform: system_power().went_dark_flat() -> bool, kept across SYSTEM OFF with "
        "set_went_dark_flat()");

    static_assert(std::is_convertible_v<decltype(std::declval<Self>().begin()), Status>,
                  "platform: begin() -> Status");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().capabilities()), ports::Capabilities>,
        "platform: capabilities() -> ports::Capabilities, what this unit was found to have");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().identity()), ports::Identity&>,
        "platform: identity() -> ports::Identity&, the unit's key provisioned before the link "
        "comes up");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().random()), ports::Random&>,
                  "platform: random() -> ports::Random&, the RNG nonces and boot epochs draw from");

    static_assert(
        std::is_same_v<decltype(std::declval<Self>().probe_barometer()), parts::Bme280::Probe>,
        "platform: probe_barometer() -> parts::Bme280::Probe, the board's probe of the "
        "BME280");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().trigger_barometer()), bool>,
                  "platform: trigger_barometer() -> bool, one conversion started, never waited on");
    static_assert(
        std::is_convertible_v<
            decltype(std::declval<Self>().read_barometer(std::declval<BarometerReading&>())), bool>,
        "platform: read_barometer(BarometerReading&) -> bool, the started conversion once it is "
        "done, "
        "which becomes events::BarometerSample. False while it is still converting. Temperature "
        "carries its own validity: a part that answers with pressure and no temperature "
        "still answers true");
    static_assert(
        std::is_convertible_v<
            decltype(std::declval<Self>().read_divider_mv(std::declval<uint16_t&>())), bool>,
        "platform: read_divider_mv(uint16_t&) -> bool, whether power::plausible_mv believes the "
        "reading. It writes what the divider read either way, 0 when the ADC gave nothing, and "
        "that becomes events::BatterySample");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().external_power()), bool>,
                  "platform: external_power() -> bool");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().charger_line()), events::ChargerLine>,
        "platform: charger_line() -> events::ChargerLine, Unread with no charger pin");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().button_down()), bool>,
                  "platform: button_down() -> bool, which becomes events::ContactEvent");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().pad_down()), bool>,
                  "platform: pad_down() -> bool, which becomes events::ContactEvent");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().buzzer_pin_held_low()), bool>,
                  "platform: buzzer_pin_held_low() -> bool, read before any driver owns the pin");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().glass_rotation()),
                                        parts::GlassRotation>,
                  "platform: glass_rotation() -> parts::GlassRotation");
    static_assert(
        std::is_convertible_v<
            decltype(std::declval<Self>().read_panel_id(std::declval<parts::PanelId&>())), bool>,
        "platform: read_panel_id(parts::PanelId&) -> bool");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().imu_firmware()), ConstByteSpan>,
        "platform: imu_firmware() -> ConstByteSpan, the BHI260AP image this build carries, empty "
        "in a build that leaves it on the external flash");
    static_assert(std::is_convertible_v<decltype(std::declval<Self>().imu_firmware_digest()),
                                        const Sha256::Digest&>,
                  "platform: imu_firmware_digest() -> const Sha256::Digest&, the SHA-256 of the "
                  "BHI260AP image this build was made with, carried or not");
    static_assert(
        std::is_convertible_v<decltype(std::declval<Self>().imu_flash()), ports::FlashRegion&>,
        "platform: imu_flash() -> ports::FlashRegion&, where the BHI260AP image is kept");

    static_assert(std::is_void_v<decltype(void(std::declval<Self>().pps()))>,
                  "platform: pps(), the edge the clock's phase is carried from");

    return true;
}

}

#endif

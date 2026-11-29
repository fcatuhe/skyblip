#ifndef SKYBLIP_BOARDS_T_ECHO_PLUS_PINS_H
#define SKYBLIP_BOARDS_T_ECHO_PLUS_PINS_H

#include <cstdint>

#if defined(CONFIG_BOARD_T_ECHO_PLUS)
#include <zephyr/devicetree.h>
#endif

#include "core/power/shutdown.h"
#include "hardware/io/io.h"

namespace skyblip::boards::t_echo_plus {

constexpr int pin_number(int port, int pin) { return port * 32 + pin; }

constexpr int kRadioDio1 = pin_number(0, 20);
constexpr int kRadioBusy = pin_number(0, 17);
constexpr int kRadioReset = pin_number(0, 25);

constexpr int kEpdDc = pin_number(0, 28);
constexpr int kEpdReset = pin_number(0, 2);
constexpr int kEpdBusy = pin_number(0, 3);
constexpr int kEpdBacklight = pin_number(1, 11);

constexpr int kHapticEnable = pin_number(0, 8);

constexpr int kGnssReset = pin_number(1, 5);

constexpr uint32_t kButtonHoldMs = 30;
constexpr uint32_t kPadSettleMs = 30;

constexpr power::DfuButton kFactoryDfuButton = power::DfuButton::PressEntersDfu;

constexpr io::PinRole kPinRoles[] = {
    {io::PinFunction::RadioBusy, kRadioBusy},       {io::PinFunction::RadioReset, kRadioReset},
    {io::PinFunction::RadioIrq, kRadioDio1},        {io::PinFunction::EpdDc, kEpdDc},
    {io::PinFunction::EpdReset, kEpdReset},         {io::PinFunction::EpdBusy, kEpdBusy},
    {io::PinFunction::EpdBacklight, kEpdBacklight}, {io::PinFunction::HapticEnable, kHapticEnable},
    {io::PinFunction::GnssReset, kGnssReset},
};

constexpr io::PinMap kPinMap{kPinRoles, static_cast<int>(sizeof(kPinRoles) / sizeof(kPinRoles[0]))};

#if defined(CONFIG_BOARD_T_ECHO_PLUS)
#define SKYBLIP_DEVICETREE_PIN(node_id) \
    (DT_PROP(DT_GPIO_CTLR(node_id, gpios), port) * 32 + DT_GPIO_PIN(node_id, gpios))

static_assert(kRadioBusy == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(radio_busy_gpio)));
static_assert(kRadioDio1 == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(radio_dio1_gpio)));
static_assert(kRadioReset == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(radio_reset)));
static_assert(kGnssReset == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(gnss_reset)));
static_assert(kEpdDc == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(epd_dc_gpio)));
static_assert(kEpdReset == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(epd_reset_gpio)));
static_assert(kEpdBusy == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(epd_busy_gpio)));
static_assert(kEpdBacklight == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(epd_backlight_gpio)));
static_assert(kHapticEnable == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(haptic_enable)));

#undef SKYBLIP_DEVICETREE_PIN
#endif

}

#endif

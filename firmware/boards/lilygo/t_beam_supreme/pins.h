#ifndef SKYBLIP_BOARDS_T_BEAM_SUPREME_PINS_H
#define SKYBLIP_BOARDS_T_BEAM_SUPREME_PINS_H

#include <cstdint>

#if defined(CONFIG_BOARD_T_BEAM_SUPREME)
#include <zephyr/devicetree.h>
#endif

namespace skyblip::boards::t_beam_supreme {

constexpr int kRadioSelect = 10;
constexpr int kRadioMosi = 11;
constexpr int kRadioClock = 12;
constexpr int kRadioMiso = 13;
constexpr int kRadioReset = 5;
constexpr int kRadioBusy = 4;
constexpr int kRadioDio1 = 1;

constexpr int kGnssRx = 9;
constexpr int kGnssTx = 8;
constexpr int kGnssPps = 6;
constexpr int kGnssWake = 7;

constexpr int kPowerSda = 42;
constexpr int kPowerScl = 41;
constexpr int kPowerIrq = 40;

constexpr int kSensorSda = 17;
constexpr int kSensorScl = 18;

constexpr int kButton = 0;

constexpr uint32_t kButtonHoldMs = 30;

#if defined(CONFIG_BOARD_T_BEAM_SUPREME)
#define SKYBLIP_DEVICETREE_PIN(node_id)                                               \
    ((DT_REG_ADDR(DT_GPIO_CTLR(node_id, gpios)) - DT_REG_ADDR(DT_NODELABEL(gpio0))) / \
         (DT_REG_ADDR(DT_NODELABEL(gpio1)) - DT_REG_ADDR(DT_NODELABEL(gpio0))) * 32 + \
     DT_GPIO_PIN(node_id, gpios))

static_assert(kRadioReset == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(radio_reset)));
static_assert(kRadioBusy == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(radio_busy_gpio)));
static_assert(kRadioDio1 == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(radio_dio1_gpio)));
static_assert(kRadioSelect == DT_GPIO_PIN(DT_ALIAS(radio_spi), cs_gpios));
static_assert(kGnssPps == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(gnss_pps)));
static_assert(kGnssWake == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(gnss_wake)));
static_assert(kPowerIrq == SKYBLIP_DEVICETREE_PIN(DT_NODELABEL(pmu_irq_gpio)));
static_assert(kButton == SKYBLIP_DEVICETREE_PIN(DT_ALIAS(button)));

#undef SKYBLIP_DEVICETREE_PIN
#endif

}

#endif

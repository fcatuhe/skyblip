#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/dt-bindings/pinctrl/nrf-pinctrl.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>

#define BOARD_GPIO_PIN(node_id) \
	(DT_PROP(DT_GPIO_CTLR(node_id, gpios), port) * 32 + DT_GPIO_PIN(node_id, gpios))
#define BOARD_PSEL_PIN(node_id, index) \
	((DT_PROP_BY_IDX(node_id, psels, index) >> NRF_PIN_POS) & NRF_PIN_MSK)

BUILD_ASSERT(BOARD_GPIO_PIN(DT_NODELABEL(led_green)) ==
	     BOARD_PSEL_PIN(DT_CHILD(DT_NODELABEL(pwm1_default), group1), 0));
BUILD_ASSERT(BOARD_GPIO_PIN(DT_NODELABEL(led_red)) ==
	     BOARD_PSEL_PIN(DT_CHILD(DT_NODELABEL(pwm1_default), group1), 1));
BUILD_ASSERT(BOARD_GPIO_PIN(DT_NODELABEL(led_blue)) ==
	     BOARD_PSEL_PIN(DT_CHILD(DT_NODELABEL(pwm1_default), group1), 2));

enum {
	/* TODO: fc 11nov26 SoftRF waits 30 ms after raising these enables (nRF52.cpp:934-942), unverified until #169 */
	RAIL_SETTLE_US = 30000,
};

static const struct gpio_dt_spec board_rails[] = {
	GPIO_DT_SPEC_GET(DT_ALIAS(flash_enable), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(gnss_rtc_enable), gpios),
#if !defined(CONFIG_MCUBOOT)
	GPIO_DT_SPEC_GET(DT_ALIAS(sensor_rail), gpios),
#endif
};

static int board_raise_rails(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(board_rails); i++) {
		if (!gpio_is_ready_dt(&board_rails[i])) {
			return -ENODEV;
		}

		int error = gpio_pin_configure_dt(&board_rails[i], GPIO_OUTPUT_ACTIVE);

		if (error != 0) {
			return error;
		}
	}

	k_busy_wait(RAIL_SETTLE_US);
	return 0;
}

SYS_INIT(board_raise_rails, PRE_KERNEL_1, CONFIG_KERNEL_INIT_PRIORITY_DEVICE);

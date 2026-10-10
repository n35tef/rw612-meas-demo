#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>

#include "osc.h"

LOG_MODULE_REGISTER(osc_inputs, LOG_LEVEL_INF);

#define USER_NODE     DT_PATH(zephyr_user)
#define POLL_MS       5
#define STABLE_POLLS  4 /* 20 ms of agreement */

struct input {
	struct gpio_dt_spec spec;
	const char *name;
	uint8_t flag;
	uint8_t count;
	bool state;
};

static struct input inputs[] = {
	{ GPIO_DT_SPEC_GET(USER_NODE, btn1_gpios), "button SW2", OSC_FLAG_BTN1 },
};

static atomic_t flags;
static struct k_work_delayable poll_work;

static void poll_fn(struct k_work *work)
{
	for (size_t i = 0; i < ARRAY_SIZE(inputs); i++) {
		struct input *in = &inputs[i];
		int v = gpio_pin_get_dt(&in->spec);

		if (v < 0) {
			continue;
		}
		if ((bool)v == in->state) {
			in->count = 0;
			continue;
		}
		if (++in->count >= STABLE_POLLS) {
			in->state = v;
			in->count = 0;
			if (v) {
				atomic_or(&flags, in->flag);
			} else {
				atomic_and(&flags, ~(atomic_val_t)in->flag);
			}
			LOG_INF("%s %s", in->name, v ? "ON/pressed" : "OFF/released");
		}
	}
	k_work_reschedule(&poll_work, K_MSEC(POLL_MS));
}

uint8_t inputs_flags(void)
{
	return (uint8_t)atomic_get(&flags);
}

int inputs_start(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(inputs); i++) {
		struct input *in = &inputs[i];

		if (!gpio_is_ready_dt(&in->spec) ||
		    gpio_pin_configure_dt(&in->spec, GPIO_INPUT)) {
			LOG_ERR("cannot configure %s", in->name);
			return -ENODEV;
		}
		if (gpio_pin_get_dt(&in->spec) > 0) {
			in->state = true;
			atomic_or(&flags, in->flag);
		}
	}
	k_work_init_delayable(&poll_work, poll_fn);
	k_work_reschedule(&poll_work, K_MSEC(POLL_MS));
	LOG_INF("inputs ready: SW2 (GPIO11 / D2)");
	return 0;
}

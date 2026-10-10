/* Sine generator on DAC_B (A1): a phase accumulator stepped by a 5 kHz timer.
 * The frequency follows the pot on A2.
 */
#include <math.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/dac.h>
#include <zephyr/logging/log.h>

#include "osc.h"

LOG_MODULE_REGISTER(osc_generator, LOG_LEVEL_INF);

#define USER_NODE      DT_PATH(zephyr_user)
#define DAC_CHANNEL_ID DT_PROP(USER_NODE, dac_channel_id)
#define DAC_RESOLUTION DT_PROP(USER_NODE, dac_resolution)

#define UPDATE_HZ    5000
#define TABLE_BITS   8
#define TABLE_SIZE   (1 << TABLE_BITS)
#define DAC_MIN      150
#define DAC_MAX      850
#define MOD_PERIOD   K_MSEC(20)

static const struct device *const dac_dev = DEVICE_DT_GET(DT_PHANDLE(USER_NODE, dac));
static uint16_t sine_table[TABLE_SIZE];

static volatile uint32_t phase_inc;
static volatile uint16_t freq_x10;
static uint32_t phase;

static void dac_timer_fn(struct k_timer *timer)
{
	phase += phase_inc;
	dac_write_value(dac_dev, DAC_CHANNEL_ID, sine_table[phase >> (32 - TABLE_BITS)]);
}

K_TIMER_DEFINE(dac_timer, dac_timer_fn, NULL);

static void set_freq_x10(uint32_t f_x10)
{
	/* inc = f * 2^32 / UPDATE_HZ, with f = f_x10 / 10 */
	phase_inc = (uint32_t)(((uint64_t)f_x10 << 32) / (10ULL * UPDATE_HZ));
	freq_x10 = f_x10;
}

uint16_t generator_freq_x10(void)
{
	return freq_x10;
}

/* Linear map of pot voltage to frequency, clamped to [FREQ_MIN, FREQ_MAX]. */
static uint32_t pot_to_freq_x10(int32_t mv)
{
	const int32_t vmin = CONFIG_OSC_POT_VMIN_MV, vmax = CONFIG_OSC_POT_VMAX_MV;
	const int32_t fmin = CONFIG_OSC_FREQ_MIN_HZ * 10, fmax = CONFIG_OSC_FREQ_MAX_HZ * 10;

	mv = CLAMP(mv, vmin, vmax);
	return fmin + (int64_t)(fmax - fmin) * (mv - vmin) / (vmax - vmin);
}

static struct k_work_delayable mod_work;

static void mod_fn(struct k_work *work)
{
	uint32_t target = pot_to_freq_x10(pot_get_mv());

	if (target != freq_x10) {
		set_freq_x10(target);
	}
	k_work_reschedule(&mod_work, MOD_PERIOD);
}

int generator_start(void)
{
	const struct dac_channel_cfg cfg = {
		.channel_id = DAC_CHANNEL_ID,
		.resolution = DAC_RESOLUTION,
		.buffered = true, /* route to the pad */
	};

	if (!device_is_ready(dac_dev)) {
		LOG_ERR("DAC not ready");
		return -ENODEV;
	}

	for (int i = 0; i < TABLE_SIZE; i++) {
		float s = sinf(2.0f * 3.14159265f * i / TABLE_SIZE);

		sine_table[i] = (uint16_t)(DAC_MIN + (DAC_MAX - DAC_MIN) * (s + 1.0f) / 2.0f);
	}

	int ret = dac_channel_setup(dac_dev, &cfg);

	if (ret) {
		LOG_ERR("dac_channel_setup failed: %d", ret);
		return ret;
	}

	set_freq_x10(CONFIG_OSC_FREQ_DEFAULT_X10);
	k_work_init_delayable(&mod_work, mod_fn);
	k_work_reschedule(&mod_work, MOD_PERIOD);
	k_timer_start(&dac_timer, K_USEC(1000000 / UPDATE_HZ), K_USEC(1000000 / UPDATE_HZ));
	LOG_INF("sine on DAC_B (A1), follows the pot on A2: %d-%d Hz over %d-%d mV",
		CONFIG_OSC_FREQ_MIN_HZ, CONFIG_OSC_FREQ_MAX_HZ, CONFIG_OSC_POT_VMIN_MV,
		CONFIG_OSC_POT_VMAX_MV);
	return 0;
}

#include <zephyr/kernel.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/logging/log.h>

#include "osc.h"

LOG_MODULE_REGISTER(osc_sampler, LOG_LEVEL_INF);

#define USER_NODE DT_PATH(zephyr_user)

/* The pot is read inline between scope samples, every POT_EVERY samples (100 Hz). */
#define POT_EVERY (CONFIG_OSC_SAMPLE_RATE_HZ / 100)

static const struct adc_dt_spec adc_scope = ADC_DT_SPEC_GET_BY_IDX(USER_NODE, 0);
static const struct adc_dt_spec adc_pot = ADC_DT_SPEC_GET_BY_IDX(USER_NODE, 1);

static uint8_t block[OSC_BLOCK_MAX_BYTES];

static volatile uint16_t pot_mv;

uint16_t pot_get_mv(void)
{
	return pot_mv;
}

static int read_raw(const struct adc_dt_spec *spec, uint16_t *out)
{
	struct adc_sequence seq = {
		.buffer = out,
		.buffer_size = sizeof(*out),
	};

	adc_sequence_init_dt(spec, &seq);
	seq.resolution = CONFIG_OSC_ADC_RESOLUTION;
	return adc_read(spec->dev, &seq);
}

static uint16_t raw_to_mv(const struct adc_dt_spec *spec, uint16_t raw)
{
	return ((uint32_t)raw * spec->vref_mv) >> CONFIG_OSC_ADC_RESOLUTION;
}

/* Read a pot and smooth it with a 1/4 first-order filter. */
static void update_pot(const struct adc_dt_spec *spec, volatile uint16_t *mv)
{
	uint16_t raw;

	if (read_raw(spec, &raw) == 0) {
		*mv = (3 * (uint32_t)*mv + raw_to_mv(spec, raw)) / 4;
	}
}

static void sampler_fn(void *a, void *b, void *c)
{
	struct osc_block_header *hdr = (void *)block;
	uint16_t *samples = (uint16_t *)(block + sizeof(*hdr));
	const uint32_t period = sys_clock_hw_cycles_per_sec() / CONFIG_OSC_SAMPLE_RATE_HZ;
	uint32_t seq = 0, count = 0;
	uint16_t value;

	uint32_t next = k_cycle_get_32() + period;

	while (true) {
		for (int i = 0; i < CONFIG_OSC_BLOCK_SAMPLES; i++) {
			/* Pace with the cycle counter; yield so other threads still run. */
			while ((int32_t)(k_cycle_get_32() - next) < 0) {
				k_yield();
			}
			next += period;

			if (read_raw(&adc_scope, &value)) {
				value = 0;
			}
			samples[i] = value;

			if (++count >= POT_EVERY) {
				count = 0;
				update_pot(&adc_pot, &pot_mv);
			}
		}

		hdr->magic = OSC_MAGIC;
		hdr->seq = seq++;
		hdr->sample_rate = CONFIG_OSC_SAMPLE_RATE_HZ;
		hdr->n_samples = CONFIG_OSC_BLOCK_SAMPLES;
		hdr->resolution = CONFIG_OSC_ADC_RESOLUTION;
		hdr->flags = inputs_flags();
		hdr->vref_mv = adc_scope.vref_mv;
		hdr->pot_mv = pot_mv;
		hdr->reserved = 0;
		hdr->gen_freq_x10 = generator_freq_x10();
		stream_submit(block, sizeof(*hdr) + sizeof(uint16_t) * CONFIG_OSC_BLOCK_SAMPLES);
	}
}

K_THREAD_STACK_DEFINE(sampler_stack, 2048);
static struct k_thread sampler_thread;

static int setup_channel(const struct adc_dt_spec *spec, const char *name)
{
	if (!adc_is_ready_dt(spec)) {
		LOG_ERR("ADC not ready");
		return -ENODEV;
	}
	int ret = adc_channel_setup_dt(spec);

	if (ret) {
		LOG_ERR("channel setup failed for %s: %d", name, ret);
	}
	return ret;
}

int sampler_start(void)
{
	if (setup_channel(&adc_scope, "scope A0") || setup_channel(&adc_pot, "pot (A2)")) {
		return -EIO;
	}

	k_thread_create(&sampler_thread, sampler_stack, K_THREAD_STACK_SIZEOF(sampler_stack),
			sampler_fn, NULL, NULL, NULL, K_LOWEST_APPLICATION_THREAD_PRIO, 0, K_NO_WAIT);
	k_thread_name_set(&sampler_thread, "sampler");
	LOG_INF("sampling A0 at %d Hz, %d-bit; pot at %d Hz", CONFIG_OSC_SAMPLE_RATE_HZ,
		CONFIG_OSC_ADC_RESOLUTION, CONFIG_OSC_SAMPLE_RATE_HZ / POT_EVERY);
	return 0;
}

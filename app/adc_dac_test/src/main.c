/*
 * Phase 1 bring-up: generate a sine on DAC_B (A1), sample it on ADC0 ch0 (A0)
 * and report how fast Zephyr's one-shot GAU ADC driver can go.
 * Wire A1 to A0 with a jumper before running.
 */
#include <math.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/dac.h>
#include <zephyr/sys/printk.h>

#define USER_NODE DT_PATH(zephyr_user)

#define DAC_CHANNEL_ID DT_PROP(USER_NODE, dac_channel_id)
#define DAC_RESOLUTION DT_PROP(USER_NODE, dac_resolution)

#define SINE_POINTS     32
#define DAC_STEP_US     1000 /* 32 points -> ~31 Hz sine */
#define DAC_MIN         150
#define DAC_MAX         850

#define BENCH_SAMPLES   2000
#define CAPTURE_SAMPLES 256

static const struct device *const dac_dev = DEVICE_DT_GET(DT_PHANDLE(USER_NODE, dac));
static const struct adc_dt_spec adc_ch = ADC_DT_SPEC_GET_BY_IDX(USER_NODE, 0);

static uint16_t sine_table[SINE_POINTS];

static void dac_timer_fn(struct k_timer *timer)
{
	static unsigned int idx;

	dac_write_value(dac_dev, DAC_CHANNEL_ID, sine_table[idx]);
	idx = (idx + 1) % SINE_POINTS;
}

K_TIMER_DEFINE(dac_timer, dac_timer_fn, NULL);

static int setup_dac(void)
{
	const struct dac_channel_cfg cfg = {
		.channel_id = DAC_CHANNEL_ID,
		.resolution = DAC_RESOLUTION,
		.buffered = true, /* route to the pad */
	};

	if (!device_is_ready(dac_dev)) {
		printk("DAC not ready\n");
		return -ENODEV;
	}

	for (int i = 0; i < SINE_POINTS; i++) {
		float s = sinf(2.0f * 3.14159265f * i / SINE_POINTS);

		sine_table[i] = (uint16_t)(DAC_MIN + (DAC_MAX - DAC_MIN) * (s + 1.0f) / 2.0f);
	}

	int ret = dac_channel_setup(dac_dev, &cfg);

	if (ret) {
		printk("dac_channel_setup failed: %d\n", ret);
		return ret;
	}

	k_timer_start(&dac_timer, K_USEC(DAC_STEP_US), K_USEC(DAC_STEP_US));
	return 0;
}

static int read_one(uint8_t resolution, uint16_t *buf)
{
	struct adc_sequence seq = {
		.buffer = buf,
		.buffer_size = sizeof(*buf),
	};

	adc_sequence_init_dt(&adc_ch, &seq);
	seq.resolution = resolution;
	return adc_read(adc_ch.dev, &seq);
}

static void bench(uint8_t resolution)
{
	uint16_t v = 0;
	uint32_t start = k_cycle_get_32();

	for (int i = 0; i < BENCH_SAMPLES; i++) {
		int ret = read_one(resolution, &v);

		if (ret) {
			printk("adc_read failed: %d\n", ret);
			return;
		}
	}

	uint64_t cycles = k_cycle_get_32() - start;
	uint64_t us = cycles * 1000000ULL / sys_clock_hw_cycles_per_sec();

	printk("%2u-bit: %d reads in %llu us -> %llu S/s\n", resolution, BENCH_SAMPLES,
	       us, (uint64_t)BENCH_SAMPLES * 1000000ULL / us);
}

static void capture(uint8_t resolution)
{
	uint16_t v;

	printk("capture %u-bit, %d samples\nindex,raw,mv\n", resolution, CAPTURE_SAMPLES);
	for (int i = 0; i < CAPTURE_SAMPLES; i++) {
		int32_t mv;

		if (read_one(resolution, &v)) {
			printk("read error\n");
			return;
		}
		mv = v;
		adc_raw_to_millivolts_dt(&adc_ch, &mv);
		printk("%d,%u,%d\n", i, v, mv);
		k_busy_wait(500);
	}
}

int main(void)
{
	if (!adc_is_ready_dt(&adc_ch)) {
		printk("ADC not ready\n");
		return 0;
	}

	int ret = adc_channel_setup_dt(&adc_ch);

	if (ret) {
		printk("adc_channel_setup failed: %d\n", ret);
		return 0;
	}

	if (setup_dac()) {
		return 0;
	}

	printk("ADC/DAC test: DAC_B (A1) -> ADC0 ch0 (A0). Jumper A1 to A0.\n");

	while (1) {
		bench(12);
		bench(14);
		bench(16);
		capture(12);
		k_sleep(K_SECONDS(5));
	}
	return 0;
}

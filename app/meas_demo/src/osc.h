#ifndef OSC_H_
#define OSC_H_

#include <stdint.h>
#include <stddef.h>

/* Wire format of one WebSocket binary message (little-endian):
 * header followed by n_samples uint16 raw ADC codes of the scope input (A0).
 */
#define OSC_MAGIC 0x3243534fU /* "OSC2" */

#define OSC_FLAG_BTN1 BIT(0) /* on-board SW2 pressed */

struct osc_block_header {
	uint32_t magic;
	uint32_t seq;         /* increments per block, gaps = dropped blocks */
	uint32_t sample_rate; /* Hz */
	uint16_t n_samples;
	uint8_t resolution;   /* bits */
	uint8_t flags;        /* OSC_FLAG_* */
	uint16_t vref_mv;
	uint16_t pot_mv;      /* frequency pot on A2 */
	uint16_t reserved;
	uint16_t gen_freq_x10; /* generated sine frequency, 0.1 Hz units */
} __packed;

#define OSC_BLOCK_MAX_BYTES \
	(sizeof(struct osc_block_header) + CONFIG_OSC_BLOCK_SAMPLES * sizeof(uint16_t))

int wifi_start(void);
int stream_start(void);
/* Queue a finished block for sending; drops it if the queue is full. */
void stream_submit(const void *block, size_t len);

int sampler_start(void);
/* Latest filtered pot voltage in mV. */
uint16_t pot_get_mv(void);

int inputs_start(void);
/* Debounced input state as OSC_FLAG_* bits (1 = pressed / ON). */
uint8_t inputs_flags(void);

int generator_start(void);
uint16_t generator_freq_x10(void);

#endif

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "osc.h"

LOG_MODULE_REGISTER(osc_main, LOG_LEVEL_INF);

int main(void)
{
	LOG_INF("rw612 meas-demo starting");

	inputs_start();
	if (IS_ENABLED(CONFIG_OSC_TEST_SIGNAL)) {
		generator_start();
	}
	stream_start();
	sampler_start();
	wifi_start();

	return 0;
}

/* Brings the board up as a Wi-Fi access point. The NXP driver assigns the AP's IPv4
 * address (CONFIG_NXP_WIFI_SOFTAP_IP_ADDRESS, 192.168.10.1 by default). Its own attempt
 * to start the DHCP server runs too early and fails (and it then skips the AP-enabled
 * event), so we start the server ourselves once the AP is up, retrying until it works.
 */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/dhcpv4_server.h>
#include <zephyr/net/wifi_mgmt.h>

#include "osc.h"

LOG_MODULE_REGISTER(osc_wifi, LOG_LEVEL_INF);

#define RETRY_DELAY K_SECONDS(5)

static struct net_mgmt_event_callback wifi_cb;
static struct k_work_delayable ap_work;
static struct k_work_delayable dhcp_work;
static int dhcp_tries;

#define DHCP_RETRY_DELAY K_SECONDS(2)
#define DHCP_MAX_TRIES   15

static void dhcp_start_fn(struct k_work *work)
{
	struct net_if *iface = net_if_get_wifi_sap();
	struct in_addr base;
	int ret = -ENODEV;

	if (iface && net_addr_pton(AF_INET, CONFIG_NXP_WIFI_SOFTAP_IP_BASE, &base) == 0) {
		ret = net_dhcpv4_server_start(iface, &base);
	}

	if (ret == 0 || ret == -EALREADY) {
		LOG_INF("DHCP server running: join \"%s\", then connect the page to %s",
			CONFIG_OSC_AP_SSID, CONFIG_NXP_WIFI_SOFTAP_IP_ADDRESS);
		return;
	}
	if (++dhcp_tries < DHCP_MAX_TRIES) {
		k_work_reschedule(&dhcp_work, DHCP_RETRY_DELAY);
	} else {
		LOG_ERR("DHCP server did not start (%d); use: net dhcpv4 server start 2 %s", ret,
			CONFIG_NXP_WIFI_SOFTAP_IP_BASE);
	}
}

static void ap_enable_fn(struct k_work *work)
{
	struct net_if *iface = net_if_get_wifi_sap();
	const bool secured = strlen(CONFIG_OSC_AP_PSK) > 0;
	struct wifi_connect_req_params params = {
		.ssid = CONFIG_OSC_AP_SSID,
		.ssid_length = strlen(CONFIG_OSC_AP_SSID),
		.psk = CONFIG_OSC_AP_PSK,
		.psk_length = strlen(CONFIG_OSC_AP_PSK),
		.security = secured ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE,
		.band = WIFI_FREQ_BAND_2_4_GHZ,
		.channel = WIFI_CHANNEL_ANY,
	};

	if (!iface) {
		LOG_ERR("no Wi-Fi AP interface, retrying");
		k_work_reschedule(&ap_work, RETRY_DELAY);
		return;
	}

	LOG_INF("starting access point \"%s\" (%s)", CONFIG_OSC_AP_SSID,
		secured ? "WPA2-PSK" : "OPEN");
	int ret = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, iface, &params, sizeof(params));

	if (ret) {
		LOG_ERR("AP enable request failed: %d, retrying", ret);
		k_work_reschedule(&ap_work, RETRY_DELAY);
		return;
	}

	dhcp_tries = 0;
	k_work_reschedule(&dhcp_work, DHCP_RETRY_DELAY);
}

static void wifi_event(struct net_mgmt_event_callback *cb, uint64_t event, struct net_if *iface)
{
	switch (event) {
	case NET_EVENT_WIFI_AP_ENABLE_RESULT: {
		const struct wifi_status *st = cb->info;

		if (st && st->status) {
			LOG_ERR("AP start failed (%d), retrying", st->status);
			k_work_reschedule(&ap_work, RETRY_DELAY);
		} else {
			LOG_INF("AP up");
		}
		break;
	}
	case NET_EVENT_WIFI_AP_STA_CONNECTED:
		LOG_INF("client joined the access point");
		break;
	case NET_EVENT_WIFI_AP_STA_DISCONNECTED:
		LOG_INF("client left the access point");
		break;
	default:
		break;
	}
}

int wifi_start(void)
{
	net_mgmt_init_event_callback(&wifi_cb, wifi_event,
				     NET_EVENT_WIFI_AP_ENABLE_RESULT |
				     NET_EVENT_WIFI_AP_STA_CONNECTED |
				     NET_EVENT_WIFI_AP_STA_DISCONNECTED);
	net_mgmt_add_event_callback(&wifi_cb);

	k_work_init_delayable(&ap_work, ap_enable_fn);
	k_work_init_delayable(&dhcp_work, dhcp_start_fn);
	/* Give the Wi-Fi firmware a moment to boot. */
	k_work_reschedule(&ap_work, K_SECONDS(2));
	return 0;
}

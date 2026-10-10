#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <zephyr/net/websocket.h>

#include "osc.h"

LOG_MODULE_REGISTER(osc_stream, LOG_LEVEL_INF);

#define QUEUE_DEPTH 6

struct queued_block {
	uint32_t len;

	uint8_t data[(OSC_BLOCK_MAX_BYTES + 3) & ~3U];
};

K_MEM_SLAB_DEFINE_STATIC(block_slab, sizeof(struct queued_block), QUEUE_DEPTH, 4);
K_MSGQ_DEFINE(block_q, sizeof(struct queued_block *), QUEUE_DEPTH, sizeof(void *));

static atomic_t ws_sock = ATOMIC_INIT(-1);
static uint32_t dropped;

static uint16_t http_port = 80;
HTTP_SERVICE_DEFINE(osc_service, NULL, &http_port, 2, 4, NULL, NULL, NULL);

static uint8_t ws_buffer[128];

static int ws_setup(int sock, struct http_request_ctx *request_ctx, void *user_data)
{
	/* One client at a time: a new connection replaces the old one, which may be
	 * a dead peer we haven't noticed yet.
	 */
	int old = atomic_set(&ws_sock, sock);

	if (old >= 0 && old != sock) {
		LOG_INF("replacing previous client");
		(void)websocket_unregister(old);
	}
	LOG_INF("client connected");
	return 0;
}

static struct http_resource_detail_websocket ws_detail = {
	.common = {
		.type = HTTP_RESOURCE_TYPE_WEBSOCKET,
		.bitmask_of_supported_http_methods = BIT(HTTP_GET),
	},
	.cb = ws_setup,
	.data_buffer = ws_buffer,
	.data_buffer_len = sizeof(ws_buffer),
};

HTTP_RESOURCE_DEFINE(ws_resource, osc_service, "/ws", &ws_detail);

static const uint8_t index_html_gz[] = {
#include "index.html.gz.inc"
};

static struct http_resource_detail_static index_detail = {
	.common = {
		.type = HTTP_RESOURCE_TYPE_STATIC,
		.bitmask_of_supported_http_methods = BIT(HTTP_GET),
		.content_encoding = "gzip",
		.content_type = "text/html",
	},
	.static_data = index_html_gz,
	.static_data_len = sizeof(index_html_gz),
};

HTTP_RESOURCE_DEFINE(index_resource, osc_service, "/", &index_detail);

void stream_submit(const void *block, size_t len)
{
	struct queued_block *qb;

	if (atomic_get(&ws_sock) < 0) {
		return; /* nobody listening */
	}
	if (k_mem_slab_alloc(&block_slab, (void **)&qb, K_NO_WAIT)) {
		dropped++;
		return;
	}
	qb->len = len;
	memcpy(qb->data, block, len);
	if (k_msgq_put(&block_q, &qb, K_NO_WAIT)) {
		k_mem_slab_free(&block_slab, qb);
		dropped++;
	}
}

static void sender_fn(void *a, void *b, void *c)
{
	struct queued_block *qb;

	while (true) {
		k_msgq_get(&block_q, &qb, K_FOREVER);

		int sock = atomic_get(&ws_sock);

		if (sock >= 0) {
			int ret = websocket_send_msg(sock, qb->data, qb->len,
						     WEBSOCKET_OPCODE_DATA_BINARY, false, true,
						     500);
			if (ret < 0) {
				LOG_INF("client gone (%d), %u blocks dropped so far", ret, dropped);
				atomic_set(&ws_sock, -1);
				(void)websocket_unregister(sock);
			}
		}
		k_mem_slab_free(&block_slab, qb);
	}
}

K_THREAD_DEFINE(sender, 4096, sender_fn, NULL, NULL, NULL, 7, 0, 0);

int stream_start(void)
{
	return http_server_start();
}

#include "alioth_touch.h"

#define FTS_DATA_OFFSET 7u
#define FTS_CRC_BYTES 2u
#define FTS_POINT_BYTES 6u
#define FTS_REPORT_BYTES (2u + FTS_POINT_BYTES * ALIOTH_FTS_CONTACTS)
#define FTS_FRAME_BYTES (FTS_DATA_OFFSET + FTS_REPORT_BYTES + FTS_CRC_BYTES)
#define FTS_X_MAX 8639u
#define FTS_Y_MAX 19199u
#define FTS_STALE_MS 150u

static uint16_t
fts_crc(const uint8_t *data, uint32_t length)
{
	uint16_t crc = 0xffff;
	for (uint32_t index = 0; index < length; ++index) {
		crc ^= data[index];
		for (unsigned bit = 0; bit < 8; ++bit) {
			crc = (crc >> 1) ^ ((crc & 1u) ? 0x8408u : 0u);
		}
	}
	return crc;
}

static enum alioth_touch_result
fts_read(const struct alioth_touch *touch, uint8_t reg, uint32_t size, uint8_t *rx)
{
	if (!touch->exchange || size > FTS_REPORT_BYTES) {
		return ALIOTH_TOUCH_NO_DEVICE;
	}
	uint8_t tx[FTS_FRAME_BYTES] = { reg, 0xa0, (uint8_t)(size >> 8), (uint8_t)size };
	const uint32_t length = FTS_DATA_OFFSET + size + FTS_CRC_BYTES;
	if (touch->exchange(touch->exchange_context, tx, rx, length) != length) {
		return ALIOTH_TOUCH_IO;
	}
	if (rx[3] & 0xa0u) {
		return ALIOTH_TOUCH_STATUS;
	}
	const uint8_t *data = rx + FTS_DATA_OFFSET;
	const uint16_t expected = data[size] | (data[size + 1] << 8);
	return fts_crc(data, size) == expected ? ALIOTH_TOUCH_OK : ALIOTH_TOUCH_CRC;
}

static void
release_missing(struct alioth_touch *touch, uint32_t current)
{
	const uint32_t lifted = touch->active & ~current;
	for (unsigned finger = 0; finger < ALIOTH_FTS_CONTACTS; ++finger) {
		if (lifted & (1u << finger)) {
			touch->post(touch->post_context, ALIOTH_TOUCH_EVENT_UP, finger,
			    touch->points[finger].x, touch->points[finger].y);
		}
	}
	touch->active &= current;
}

static enum alioth_touch_result
submit_report(struct alioth_touch *touch, const uint8_t *data)
{
	const unsigned count = data[1] & 15u;
	struct alioth_contact points[ALIOTH_FTS_CONTACTS];
	uint32_t seen = 0, current = 0;
	unsigned contacts = 0;
	for (unsigned slot = 0; slot < ALIOTH_FTS_CONTACTS; ++slot) {
		const uint8_t *point = data + 2 + slot * FTS_POINT_BYTES;
		const unsigned finger = point[2] >> 4;
		if (finger >= ALIOTH_FTS_CONTACTS) {
			break;
		}
		const uint32_t bit = 1u << finger;
		const unsigned event = point[0] >> 6;
		if ((seen & bit) || event == 3) {
			return ALIOTH_TOUCH_BAD_REPORT;
		}
		seen |= bit;
		if (event == 1) {
			continue;
		}
		const uint32_t raw_x = ((point[0] & 15u) << 11) | (point[1] << 3) | (point[4] >> 5);
		const uint32_t raw_y = ((point[2] & 15u) << 11) | (point[3] << 3) | ((point[4] >> 2) & 7u);
		if (raw_x > FTS_X_MAX || raw_y > FTS_Y_MAX) {
			return ALIOTH_TOUCH_BAD_REPORT;
		}
		points[finger].x = raw_x * 65535u / FTS_X_MAX;
		points[finger].y = raw_y * 65535u / FTS_Y_MAX;
		current |= bit;
		++contacts;
	}
	if (contacts != count) {
		return ALIOTH_TOUCH_BAD_REPORT;
	}

	release_missing(touch, current);
	for (unsigned finger = 0; finger < ALIOTH_FTS_CONTACTS; ++finger) {
		const uint32_t bit = 1u << finger;
		if (!(current & bit)) {
			continue;
		}
		const struct alioth_contact point = points[finger];
		const struct alioth_contact previous = touch->points[finger];
		if (!(touch->active & bit)) {
			touch->post(touch->post_context, ALIOTH_TOUCH_EVENT_DOWN, finger,
			    point.x, point.y);
		} else if (point.x != previous.x || point.y != previous.y) {
			touch->post(touch->post_context, ALIOTH_TOUCH_EVENT_MOVE, finger,
			    point.x, point.y);
		}
		touch->points[finger] = point;
	}
	touch->active = current;
	return ALIOTH_TOUCH_OK;
}

enum alioth_touch_result
alioth_touch_open(struct alioth_touch *touch, alioth_spi_exchange exchange,
    void *exchange_context, alioth_touch_post post, void *post_context)
{
	*touch = (struct alioth_touch){
		.exchange = exchange,
		.exchange_context = exchange_context,
		.post = post,
		.post_context = post_context
	};
	if (!exchange || !post) {
		return ALIOTH_TOUCH_NO_DEVICE;
	}
	const uint8_t registers[] = { 0xa3, 0x9f };
	const uint8_t expected[] = { 0x56, 0x52 };
	uint8_t rx[FTS_FRAME_BYTES];
	for (unsigned index = 0; index < sizeof(registers); ++index) {
		enum alioth_touch_result result = fts_read(touch, registers[index], 1, rx);
		if (result != ALIOTH_TOUCH_OK || rx[FTS_DATA_OFFSET] != expected[index]) {
			touch->exchange = 0;
			touch->post = 0;
			return result == ALIOTH_TOUCH_OK ? ALIOTH_TOUCH_NO_DEVICE : result;
		}
	}
	return ALIOTH_TOUCH_OK;
}

enum alioth_touch_result
alioth_touch_poll(struct alioth_touch *touch, uint64_t now_ms)
{
	uint8_t rx[FTS_FRAME_BYTES];
	enum alioth_touch_result result = fts_read(touch, 0x01, FTS_REPORT_BYTES, rx);
	if (result == ALIOTH_TOUCH_OK) {
		result = submit_report(touch, rx + FTS_DATA_OFFSET);
	}
	if (result == ALIOTH_TOUCH_OK) {
		touch->last_valid_ms = now_ms;
	} else if (touch->active && now_ms - touch->last_valid_ms >= FTS_STALE_MS) {
		release_missing(touch, 0);
	}
	return result;
}

void
alioth_touch_close(struct alioth_touch *touch)
{
	release_missing(touch, 0);
	touch->exchange = 0;
}

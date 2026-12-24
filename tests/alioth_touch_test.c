#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_touch.h"

struct event {
	uint32_t type;
	uint32_t finger;
	uint32_t x;
	uint32_t y;
};

struct fake_device {
	uint8_t report[62];
	bool corrupt_crc;
	bool fail_transfer;
	bool status_error;
};

static struct event events[32];
static unsigned event_count;

static void
record_event(void *context, enum alioth_touch_event type, uint32_t finger,
    uint32_t x, uint32_t y)
{
	(void)context;
	assert(event_count < sizeof(events) / sizeof(events[0]));
	events[event_count++] = (struct event){ (uint32_t)type, finger, x, y };
}

static uint16_t
test_crc(const uint8_t *data, unsigned length)
{
	uint16_t crc = 0xffff;
	for (unsigned index = 0; index < length; ++index) {
		crc ^= data[index];
		for (unsigned bit = 0; bit < 8; ++bit) {
			crc = (crc >> 1) ^ ((crc & 1u) ? 0x8408u : 0u);
		}
	}
	return crc;
}

static void
empty_report(struct fake_device *device)
{
	memset(device->report, 0xff, sizeof(device->report));
	device->report[0] = 0;
	device->report[1] = 0;
}

static void
put_contact(struct fake_device *device, unsigned slot, unsigned finger,
    unsigned event, unsigned x, unsigned y)
{
	assert(slot < 10 && finger < 10 && event < 4);
	uint8_t *point = device->report + 2 + 6 * slot;
	point[0] = (uint8_t)((event << 6) | (x >> 11));
	point[1] = (uint8_t)(x >> 3);
	point[2] = (uint8_t)((finger << 4) | (y >> 11));
	point[3] = (uint8_t)(y >> 3);
	point[4] = (uint8_t)(((x & 7u) << 5) | ((y & 7u) << 2));
	point[5] = 0x10;
	++device->report[1];
}

static uint32_t
fake_exchange(void *context, const uint8_t *tx, uint8_t *rx, uint32_t length)
{
	struct fake_device *device = context;
	if (device->fail_transfer) {
		return length - 1;
	}
	const unsigned size = ((unsigned)tx[2] << 8) | tx[3];
	assert(tx[1] == 0xa0);
	assert(tx[4] == 0 && tx[5] == 0 && tx[6] == 0);
	assert(length == 7 + size + 2);
	memset(rx, 0, length);
	if (device->status_error) {
		rx[3] = 0x20;
	}
	if (tx[0] == 0xa3) {
		rx[7] = 0x56;
	} else if (tx[0] == 0x9f) {
		rx[7] = 0x52;
	} else if (tx[0] == 0x01 && size == sizeof(device->report)) {
		memcpy(rx + 7, device->report, sizeof(device->report));
	} else {
		assert(false);
	}
	const uint16_t crc = test_crc(rx + 7, size);
	rx[7 + size] = (uint8_t)crc;
	rx[8 + size] = (uint8_t)(crc >> 8);
	if (device->corrupt_crc) {
		rx[7 + size] ^= 1;
	}
	return length;
}

static void
assert_event(unsigned index, enum alioth_touch_event type, unsigned finger,
	unsigned x, unsigned y)
{
	assert(index < event_count);
	assert(events[index].type == type);
	assert(events[index].finger == finger);
	assert(events[index].x == x);
	assert(events[index].y == y);
}

int
main(void)
{
	static const uint8_t crc_vector[] = "123456789";
	assert(test_crc(crc_vector, sizeof(crc_vector) - 1) == 0x6f91);

	struct alioth_touch touch;
	struct fake_device device = { 0 };
	empty_report(&device);
	assert(alioth_touch_open(&touch, fake_exchange, &device, record_event, 0) ==
	    ALIOTH_TOUCH_OK);

	put_contact(&device, 0, 0, 0, 0, 0);
	assert(alioth_touch_poll(&touch, 100) == ALIOTH_TOUCH_OK);
	assert(event_count == 1);
	assert_event(0, ALIOTH_TOUCH_EVENT_DOWN, 0, 0, 0);

	empty_report(&device);
	put_contact(&device, 0, 0, 2, 8639, 19199);
	assert(alioth_touch_poll(&touch, 101) == ALIOTH_TOUCH_OK);
	assert(event_count == 2);
	assert_event(1, ALIOTH_TOUCH_EVENT_MOVE, 0, 65535, 65535);

	empty_report(&device);
	put_contact(&device, 0, 0, 2, 8639, 19199);
	put_contact(&device, 1, 2, 0, 4319, 9599);
	assert(alioth_touch_poll(&touch, 102) == ALIOTH_TOUCH_OK);
	assert(event_count == 3);
	assert_event(2, ALIOTH_TOUCH_EVENT_DOWN, 2, 4319u * 65535u / 8639u,
	    9599u * 65535u / 19199u);

	empty_report(&device);
	assert(alioth_touch_poll(&touch, 103) == ALIOTH_TOUCH_OK);
	assert(event_count == 5);
	assert_event(3, ALIOTH_TOUCH_EVENT_UP, 0, 65535, 65535);
	assert_event(4, ALIOTH_TOUCH_EVENT_UP, 2, 4319u * 65535u / 8639u,
	    9599u * 65535u / 19199u);

	empty_report(&device);
	put_contact(&device, 0, 1, 0, 1, 1);
	assert(alioth_touch_poll(&touch, 200) == ALIOTH_TOUCH_OK);
	assert(event_count == 6);
	assert_event(5, ALIOTH_TOUCH_EVENT_DOWN, 1, 1u * 65535u / 8639u,
	    1u * 65535u / 19199u);

	device.corrupt_crc = true;
	assert(alioth_touch_poll(&touch, 201) == ALIOTH_TOUCH_CRC);
	assert(event_count == 6);
	device.corrupt_crc = false;
	device.fail_transfer = true;
	assert(alioth_touch_poll(&touch, 202) == ALIOTH_TOUCH_IO);
	assert(alioth_touch_poll(&touch, 349) == ALIOTH_TOUCH_IO);
	assert(event_count == 6);
	assert(alioth_touch_poll(&touch, 350) == ALIOTH_TOUCH_IO);
	assert(event_count == 7);
	assert_event(6, ALIOTH_TOUCH_EVENT_UP, 1, 1u * 65535u / 8639u,
	    1u * 65535u / 19199u);

	device.fail_transfer = false;
	device.status_error = true;
	assert(alioth_touch_poll(&touch, 351) == ALIOTH_TOUCH_STATUS);
	assert(event_count == 7);
	device.status_error = false;

	empty_report(&device);
	put_contact(&device, 0, 2, 0, 8640, 100);
	assert(alioth_touch_poll(&touch, 352) == ALIOTH_TOUCH_BAD_REPORT);
	assert(touch.active == 0);

	empty_report(&device);
	put_contact(&device, 0, 2, 0, 100, 19200);
	assert(alioth_touch_poll(&touch, 353) == ALIOTH_TOUCH_BAD_REPORT);
	assert(touch.active == 0);

	empty_report(&device);
	put_contact(&device, 0, 2, 0, 100, 100);
	device.report[1] = 0;
	assert(alioth_touch_poll(&touch, 354) == ALIOTH_TOUCH_BAD_REPORT);
	assert(touch.active == 0);

	empty_report(&device);
	put_contact(&device, 0, 2, 0, 100, 100);
	put_contact(&device, 1, 2, 2, 200, 200);
	assert(alioth_touch_poll(&touch, 355) == ALIOTH_TOUCH_BAD_REPORT);
	assert(touch.active == 0);

	empty_report(&device);
	put_contact(&device, 0, 2, 3, 100, 100);
	assert(alioth_touch_poll(&touch, 356) == ALIOTH_TOUCH_BAD_REPORT);
	assert(touch.active == 0);

	empty_report(&device);
	put_contact(&device, 0, 3, 0, 8639, 19199);
	assert(alioth_touch_poll(&touch, 360) == ALIOTH_TOUCH_OK);
	assert_event(7, ALIOTH_TOUCH_EVENT_DOWN, 3, 65535, 65535);

	empty_report(&device);
	put_contact(&device, 0, 3, 1, 8639, 19199);
	device.report[1] = 0;
	assert(alioth_touch_poll(&touch, 361) == ALIOTH_TOUCH_OK);
	assert_event(8, ALIOTH_TOUCH_EVENT_UP, 3, 65535, 65535);
	assert(event_count == 9);

	alioth_touch_close(&touch);
	assert(touch.active == 0);
	puts("alioth touch frame test passed");
	return 0;
}

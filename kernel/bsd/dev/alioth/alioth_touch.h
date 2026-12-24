#ifndef ALIOTH_TOUCH_H
#define ALIOTH_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

#define ALIOTH_FTS_CONTACTS 10u
#define ALIOTH_FTS_CS_HIGH_US 150u
#define ALIOTH_FTS_MAX_HZ 10000000u

typedef uint32_t (*alioth_spi_exchange)(void *context, const uint8_t *tx,
    uint8_t *rx, uint32_t length);

enum alioth_touch_event {
	ALIOTH_TOUCH_EVENT_DOWN,
	ALIOTH_TOUCH_EVENT_MOVE,
	ALIOTH_TOUCH_EVENT_UP
};

typedef void (*alioth_touch_post)(void *context, enum alioth_touch_event event,
    uint32_t finger, uint32_t x, uint32_t y);

struct alioth_contact {
	uint16_t x, y;
};

struct alioth_touch {
	alioth_spi_exchange exchange;
	void *exchange_context;
	alioth_touch_post post;
	void *post_context;
	uint64_t last_valid_ms;
	uint32_t active;
	struct alioth_contact points[ALIOTH_FTS_CONTACTS];
};

enum alioth_touch_result {
	ALIOTH_TOUCH_OK,
	ALIOTH_TOUCH_NO_DEVICE,
	ALIOTH_TOUCH_IO,
	ALIOTH_TOUCH_STATUS,
	ALIOTH_TOUCH_CRC,
	ALIOTH_TOUCH_BAD_REPORT
};

enum alioth_touch_result alioth_touch_open(struct alioth_touch *touch,
    alioth_spi_exchange exchange, void *exchange_context, alioth_touch_post post,
    void *post_context);
enum alioth_touch_result alioth_touch_poll(struct alioth_touch *touch, uint64_t now_ms);
void alioth_touch_close(struct alioth_touch *touch);

#endif

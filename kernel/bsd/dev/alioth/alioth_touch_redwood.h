#ifndef ALIOTH_TOUCH_REDWOOD_H
#define ALIOTH_TOUCH_REDWOOD_H

#include "alioth_touch.h"

void alioth_touch_redwood_post(void *context, enum alioth_touch_event event,
	uint32_t finger, uint32_t x, uint32_t y);

#endif

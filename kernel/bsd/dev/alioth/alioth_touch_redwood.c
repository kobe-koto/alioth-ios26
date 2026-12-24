#include <sys/types.h>
#include <sys/redwood_input.h>

#include "alioth_touch_redwood.h"

void
alioth_touch_redwood_post(void *context, enum alioth_touch_event event,
	uint32_t finger, uint32_t x, uint32_t y)
{
	(void)context;
	static const uint32_t redwood_events[] = {
		REDWOOD_TOUCH_DOWN,
		REDWOOD_TOUCH_MOVE,
		REDWOOD_TOUCH_UP
	};
	if ((unsigned)event < sizeof(redwood_events) / sizeof(redwood_events[0])) {
		redwood_touch_post(redwood_events[event], finger, x, y);
	}
}

#ifndef ALIOTH_TLMM_H
#define ALIOTH_TLMM_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Touch-pin TLMM programming for the live Alioth pinctrl states.
 *
 * Offsets are relative to the TLMM window at 0xf000000, size 0x1000000.
 * GPIO 8/9/10 are the SE4 bus and share one electrical configuration. This
 * layer does not name them MISO, MOSI, or clock: the legacy K40 overlay is not
 * a capture, and these registers cannot tell the three signals apart.
 *
 * Bias for GPIO 8/9/10 follows Linux pinconf-generic table order. The live DT
 * lists both bias-disable and bias-pull-down; the table applies pull-down
 * last. That is source-equivalent programming, not a live register readback.
 */

struct alioth_tlmm_io {
	void *context;
	uint32_t (*read32)(void *context, uint32_t offset);
	void (*write32)(void *context, uint32_t offset, uint32_t value);
};

enum alioth_tlmm_result {
	ALIOTH_TLMM_OK,
	ALIOTH_TLMM_INVALID_ARGUMENT,
	ALIOTH_TLMM_UNSUPPORTED_PIN
};

enum alioth_tlmm_touch_pin {
	ALIOTH_TLMM_PIN_BUS0 = 0,
	ALIOTH_TLMM_PIN_BUS1,
	ALIOTH_TLMM_PIN_BUS2,
	ALIOTH_TLMM_PIN_CS,
	ALIOTH_TLMM_PIN_RESET,
	ALIOTH_TLMM_PIN_IRQ,
	ALIOTH_TLMM_PIN_COUNT
};

enum alioth_tlmm_touch_state {
	ALIOTH_TLMM_TOUCH_ACTIVE,
	ALIOTH_TLMM_TOUCH_SLEEP,
	ALIOTH_TLMM_TOUCH_RELEASE
};

struct alioth_tlmm_pin {
	uint32_t gpio;
	uint32_t ctl_offset;
	uint8_t mux;
	uint8_t drive_ma;
	uint8_t bias;
};

struct alioth_tlmm_state {
	uint32_t gpio;
	uint32_t ctl_offset;
	uint8_t mux;
	uint8_t drive_ma;
	uint8_t bias;
	bool output_enabled;
	bool output_high;
	bool input_high;
	bool egpio_present;
};

bool alioth_tlmm_touch_config(enum alioth_tlmm_touch_state state,
	enum alioth_tlmm_touch_pin pin, struct alioth_tlmm_pin *out);

enum alioth_tlmm_result alioth_tlmm_apply(const struct alioth_tlmm_io *io,
	const struct alioth_tlmm_pin *pin);

enum alioth_tlmm_result alioth_tlmm_read(const struct alioth_tlmm_io *io,
	uint32_t gpio, struct alioth_tlmm_state *out);

bool alioth_tlmm_matches(const struct alioth_tlmm_pin *expected,
	const struct alioth_tlmm_state *actual);

#endif

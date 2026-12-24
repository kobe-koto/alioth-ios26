#ifndef ALIOTH_FTS_GPIO_H
#define ALIOTH_FTS_GPIO_H

#include <stdbool.h>
#include <stdint.h>

/*
 * FocalTech reset pulse and GPIO 39 interrupt setup.
 *
 * Offsets are relative to the TLMM window at 0xf000000. GPIO 33 is the live
 * fts_reset_gpio output. GPIO 39 is the live fts_irq_gpio input. Register
 * layout is the Kona PINGROUP macro in KosminorKernel-Alioth
 * dc53fdef4ffe293f7643329941d88925add1e257 drivers/pinctrl/qcom/pinctrl-kona.c:
 * ctl at tile+0x1000*gpio, io at ctl+4, intr_cfg and intr_target at ctl+8,
 * intr_status at ctl+0xc. South tile base is 0x500000.
 *
 * The low pulse is fts_reset_proc from the Alioth focaltech source: drive
 * output 0, wait 1 ms, drive output 1, then wait hold_ms if it is non-zero.
 * Falling-edge plus oneshot is that source overwriting the DT IRQ flags. The
 * live DT cell is <39 0x2008>: the low nibble is IRQ_TYPE_LEVEL_LOW in this
 * kernel's irq.h, and bit 13 is not defined there. The installed Linux IRQ is
 * edge because the driver replaced the flags. Those two facts disagree, so
 * falling remains source corroboration, not a live polarity read. Oneshot is
 * a software policy; TLMM has no oneshot bit. This leaves the summary enable
 * bit clear.
 *
 * Not an XNU driver. Not in bsd/conf/files. Do not call it at boot.
 */

struct alioth_fts_gpio_io {
	void *context;
	uint32_t (*read32)(void *context, uint32_t offset);
	void (*write32)(void *context, uint32_t offset, uint32_t value);
	void (*delay_us)(void *context, uint32_t usec);
};

enum alioth_fts_gpio_result {
	ALIOTH_FTS_GPIO_OK,
	ALIOTH_FTS_GPIO_INVALID_ARGUMENT,
	ALIOTH_FTS_GPIO_UNSUPPORTED
};

enum alioth_fts_irq_edge {
	ALIOTH_FTS_IRQ_EDGE_FALLING = 1
};

struct alioth_fts_irq {
	bool edge_falling;
	bool oneshot;
	bool armed;
};

enum alioth_fts_gpio_result alioth_fts_reset(const struct alioth_fts_gpio_io *io,
	uint32_t hold_ms);

enum alioth_fts_gpio_result alioth_fts_irq_prepare(const struct alioth_fts_gpio_io *io,
	enum alioth_fts_irq_edge edge, bool oneshot, struct alioth_fts_irq *out);

enum alioth_fts_gpio_result alioth_fts_irq_arm(const struct alioth_fts_gpio_io *io,
	struct alioth_fts_irq *irq);

enum alioth_fts_gpio_result alioth_fts_irq_mask(const struct alioth_fts_gpio_io *io,
	struct alioth_fts_irq *irq);

enum alioth_fts_gpio_result alioth_fts_irq_ack(const struct alioth_fts_gpio_io *io,
	const struct alioth_fts_irq *irq);

#endif

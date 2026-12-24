#include "alioth_fts_gpio.h"

#define FTS_RESET_CTL 0x521000u
#define FTS_RESET_IO 0x521004u
#define FTS_IRQ_CTL 0x527000u
#define FTS_IRQ_IO 0x527004u
#define FTS_IRQ_CFG 0x527008u
#define FTS_IRQ_STATUS 0x52700cu

#define TLMM_OE_BIT 9u
#define TLMM_OUT_BIT 1u
#define TLMM_INTR_ENABLE_BIT 0u
#define TLMM_INTR_STATUS_BIT 0u
#define TLMM_INTR_POLARITY_BIT 1u
#define TLMM_INTR_DETECTION_BIT 2u
#define TLMM_INTR_RAW_BIT 4u
#define TLMM_INTR_TARGET_BIT 5u
#define TLMM_INTR_TARGET_KPSS 3u
#define FTS_RESET_LOW_US 1000u

static bool
io_ready(const struct alioth_fts_gpio_io *io, bool need_delay)
{
	if (io == 0 || io->read32 == 0 || io->write32 == 0) {
		return false;
	}
	return !need_delay || io->delay_us != 0;
}

static void
direction_output(const struct alioth_fts_gpio_io *io, bool high)
{
	uint32_t value = io->read32(io->context, FTS_RESET_IO);
	if (high) {
		value |= 1u << TLMM_OUT_BIT;
	} else {
		value &= ~(1u << TLMM_OUT_BIT);
	}
	io->write32(io->context, FTS_RESET_IO, value);

	value = io->read32(io->context, FTS_RESET_CTL);
	value |= 1u << TLMM_OE_BIT;
	io->write32(io->context, FTS_RESET_CTL, value);
}

enum alioth_fts_gpio_result
alioth_fts_reset(const struct alioth_fts_gpio_io *io, uint32_t hold_ms)
{
	if (!io_ready(io, true) || hold_ms > (UINT32_MAX / FTS_RESET_LOW_US)) {
		return ALIOTH_FTS_GPIO_INVALID_ARGUMENT;
	}

	direction_output(io, false);
	io->delay_us(io->context, FTS_RESET_LOW_US);
	direction_output(io, true);
	if (hold_ms != 0u) {
		io->delay_us(io->context, hold_ms * FTS_RESET_LOW_US);
	}
	return ALIOTH_FTS_GPIO_OK;
}

static void
program_falling(const struct alioth_fts_gpio_io *io)
{
	uint32_t value = io->read32(io->context, FTS_IRQ_CFG);
	value &= ~(7u << TLMM_INTR_TARGET_BIT);
	value |= TLMM_INTR_TARGET_KPSS << TLMM_INTR_TARGET_BIT;
	io->write32(io->context, FTS_IRQ_CFG, value);

	value = io->read32(io->context, FTS_IRQ_CFG);
	value |= 1u << TLMM_INTR_RAW_BIT;
	value &= ~(3u << TLMM_INTR_DETECTION_BIT);
	value &= ~(1u << TLMM_INTR_POLARITY_BIT);
	value |= 2u << TLMM_INTR_DETECTION_BIT;
	value |= 1u << TLMM_INTR_POLARITY_BIT;
	value &= ~(1u << TLMM_INTR_ENABLE_BIT);
	io->write32(io->context, FTS_IRQ_CFG, value);
}

enum alioth_fts_gpio_result
alioth_fts_irq_prepare(const struct alioth_fts_gpio_io *io, enum alioth_fts_irq_edge edge,
	bool oneshot, struct alioth_fts_irq *out)
{
	if (out == 0) {
		return ALIOTH_FTS_GPIO_INVALID_ARGUMENT;
	}
	*out = (struct alioth_fts_irq){ 0 };
	if (!io_ready(io, false)) {
		return ALIOTH_FTS_GPIO_INVALID_ARGUMENT;
	}
	if (edge != ALIOTH_FTS_IRQ_EDGE_FALLING) {
		return ALIOTH_FTS_GPIO_UNSUPPORTED;
	}

	uint32_t ctl = io->read32(io->context, FTS_IRQ_CTL);
	ctl &= ~(1u << TLMM_OE_BIT);
	io->write32(io->context, FTS_IRQ_CTL, ctl);
	program_falling(io);

	out->edge_falling = true;
	out->oneshot = oneshot;
	out->armed = false;
	return ALIOTH_FTS_GPIO_OK;
}

enum alioth_fts_gpio_result
alioth_fts_irq_arm(const struct alioth_fts_gpio_io *io, struct alioth_fts_irq *irq)
{
	if (!io_ready(io, false) || irq == 0 || !irq->edge_falling) {
		return ALIOTH_FTS_GPIO_INVALID_ARGUMENT;
	}

	uint32_t status = io->read32(io->context, FTS_IRQ_STATUS);
	status &= ~(1u << TLMM_INTR_STATUS_BIT);
	io->write32(io->context, FTS_IRQ_STATUS, status);

	uint32_t cfg = io->read32(io->context, FTS_IRQ_CFG);
	cfg |= 1u << TLMM_INTR_RAW_BIT;
	cfg |= 1u << TLMM_INTR_ENABLE_BIT;
	io->write32(io->context, FTS_IRQ_CFG, cfg);
	irq->armed = true;
	return ALIOTH_FTS_GPIO_OK;
}

enum alioth_fts_gpio_result
alioth_fts_irq_mask(const struct alioth_fts_gpio_io *io, struct alioth_fts_irq *irq)
{
	if (!io_ready(io, false) || irq == 0 || !irq->edge_falling) {
		return ALIOTH_FTS_GPIO_INVALID_ARGUMENT;
	}

	uint32_t cfg = io->read32(io->context, FTS_IRQ_CFG);
	cfg &= ~(1u << TLMM_INTR_ENABLE_BIT);
	io->write32(io->context, FTS_IRQ_CFG, cfg);
	irq->armed = false;
	return ALIOTH_FTS_GPIO_OK;
}

enum alioth_fts_gpio_result
alioth_fts_irq_ack(const struct alioth_fts_gpio_io *io, const struct alioth_fts_irq *irq)
{
	if (!io_ready(io, false) || irq == 0 || !irq->edge_falling) {
		return ALIOTH_FTS_GPIO_INVALID_ARGUMENT;
	}

	uint32_t status = io->read32(io->context, FTS_IRQ_STATUS);
	status &= ~(1u << TLMM_INTR_STATUS_BIT);
	io->write32(io->context, FTS_IRQ_STATUS, status);
	return ALIOTH_FTS_GPIO_OK;
}

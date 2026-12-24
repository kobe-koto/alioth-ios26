#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "../kernel/bsd/dev/alioth/alioth_fts_gpio.h"

#define TRACE 16u

struct fake_gpio {
	uint32_t offset[TRACE];
	uint32_t value[TRACE];
	bool is_write[TRACE];
	uint32_t delay_us[TRACE];
	uint32_t count;
	uint32_t delays;
	uint32_t reg[8];
	uint32_t reg_off[8];
	uint32_t reg_count;
};

static int
reg_index(struct fake_gpio *fake, uint32_t offset, bool create)
{
	for (uint32_t index = 0; index < fake->reg_count; ++index) {
		if (fake->reg_off[index] == offset) {
			return (int)index;
		}
	}
	if (!create || fake->reg_count >= 8u) {
		return -1;
	}
	const uint32_t index = fake->reg_count++;
	fake->reg_off[index] = offset;
	return (int)index;
}

static uint32_t
fake_read32(void *context, uint32_t offset)
{
	struct fake_gpio *fake = context;
	assert(fake->count < TRACE);
	fake->offset[fake->count] = offset;
	fake->is_write[fake->count] = false;
	const int index = reg_index(fake, offset, false);
	const uint32_t value = index < 0 ? 0u : fake->reg[index];
	fake->value[fake->count] = value;
	fake->count++;
	return value;
}

static void
fake_write32(void *context, uint32_t offset, uint32_t value)
{
	struct fake_gpio *fake = context;
	assert(fake->count < TRACE);
	fake->offset[fake->count] = offset;
	fake->value[fake->count] = value;
	fake->is_write[fake->count] = true;
	fake->count++;
	const int index = reg_index(fake, offset, true);
	assert(index >= 0);
	fake->reg[index] = value;
}

static void
fake_delay(void *context, uint32_t usec)
{
	struct fake_gpio *fake = context;
	assert(fake->delays < TRACE);
	fake->delay_us[fake->delays++] = usec;
}

static uint32_t
reg_of(struct fake_gpio *fake, uint32_t offset)
{
	const int index = reg_index(fake, offset, false);
	assert(index >= 0);
	return fake->reg[index];
}

static void
test_reset_sequence(void)
{
	struct fake_gpio fake = { 0 };
	fake.reg[0] = 0x00a5u;
	fake.reg_off[0] = 0x521004u;
	fake.reg[1] = 0x001007c5u;
	fake.reg_off[1] = 0x521000u;
	fake.reg_count = 2u;
	const struct alioth_fts_gpio_io io = {
		.context = &fake,
		.read32 = fake_read32,
		.write32 = fake_write32,
		.delay_us = fake_delay,
	};

	assert(alioth_fts_reset(&io, 200u) == ALIOTH_FTS_GPIO_OK);
	assert(fake.delays == 2u);
	assert(fake.delay_us[0] == 1000u);
	assert(fake.delay_us[1] == 200000u);
	assert(reg_of(&fake, 0x521004u) == (0x00a5u | (1u << 1)));
	assert(reg_of(&fake, 0x521000u) == (0x001007c5u | (1u << 9)));
	assert(fake.count >= 4u);
	assert(fake.is_write[1] && fake.offset[1] == 0x521004u);
	assert((fake.value[1] & (1u << 1)) == 0u);
	assert((fake.value[1] & 0x00a5u) == 0x00a5u);
	assert(fake.is_write[3] && fake.offset[3] == 0x521000u);
	assert((fake.value[3] & 0x001007c5u) == 0x001007c5u);

	bool saw_irq = false;
	for (uint32_t index = 0; index < fake.count; ++index) {
		if (fake.offset[index] == 0x527000u || fake.offset[index] == 0x527008u) {
			saw_irq = true;
		}
	}
	assert(!saw_irq);
}

static void
test_reset_skips_zero_hold(void)
{
	struct fake_gpio fake = { 0 };
	const struct alioth_fts_gpio_io io = {
		.context = &fake,
		.read32 = fake_read32,
		.write32 = fake_write32,
		.delay_us = fake_delay,
	};
	assert(alioth_fts_reset(&io, 0u) == ALIOTH_FTS_GPIO_OK);
	assert(fake.delays == 1u);
	assert(fake.delay_us[0] == 1000u);
	assert(alioth_fts_reset(0, 0u) == ALIOTH_FTS_GPIO_INVALID_ARGUMENT);
	assert(alioth_fts_reset(&io, (UINT32_MAX / 1000u) + 1u) == ALIOTH_FTS_GPIO_INVALID_ARGUMENT);
}

static void
test_irq_prepare_is_masked_falling(void)
{
	struct fake_gpio fake = { 0 };
	fake.reg[0] = 0xffff0e00u;
	fake.reg_off[0] = 0x527000u;
	fake.reg[1] = 0x11110021u;
	fake.reg_off[1] = 0x527008u;
	fake.reg[2] = 0x5a5a5a5bu;
	fake.reg_off[2] = 0x52700cu;
	fake.reg_count = 3u;
	const struct alioth_fts_gpio_io io = {
		.context = &fake,
		.read32 = fake_read32,
		.write32 = fake_write32,
		.delay_us = fake_delay,
	};
	struct alioth_fts_irq irq = { 0 };

	assert(alioth_fts_irq_prepare(&io, 0, true, &irq) == ALIOTH_FTS_GPIO_UNSUPPORTED);
	assert(!irq.edge_falling);
	assert(reg_of(&fake, 0x527008u) == 0x11110021u);

	assert(alioth_fts_irq_prepare(&io, ALIOTH_FTS_IRQ_EDGE_FALLING, true, &irq) ==
	    ALIOTH_FTS_GPIO_OK);
	assert(irq.edge_falling && irq.oneshot && !irq.armed);
	assert(reg_of(&fake, 0x527000u) == (0xffff0e00u & ~(1u << 9)));
	const uint32_t cfg = reg_of(&fake, 0x527008u);
	assert((cfg & (7u << 5)) == (3u << 5));
	assert((cfg & (3u << 2)) == (2u << 2));
	assert((cfg & (1u << 1)) != 0u);
	assert((cfg & (1u << 4)) != 0u);
	assert((cfg & 1u) == 0u);
	assert((cfg & 0x11110000u) == 0x11110000u);
	assert(reg_of(&fake, 0x52700cu) == 0x5a5a5a5bu);

	bool saw_reset = false;
	for (uint32_t index = 0; index < fake.count; ++index) {
		if (fake.offset[index] == 0x521000u || fake.offset[index] == 0x521004u) {
			saw_reset = true;
		}
	}
	assert(!saw_reset);

	assert(alioth_fts_irq_arm(&io, &irq) == ALIOTH_FTS_GPIO_OK);
	assert(irq.armed);
	assert((reg_of(&fake, 0x52700cu) & 1u) == 0u);
	assert(reg_of(&fake, 0x52700cu) == 0x5a5a5a5au);
	assert((reg_of(&fake, 0x527008u) & 1u) != 0u);
	assert((reg_of(&fake, 0x527008u) & (3u << 2)) == (2u << 2));

	assert(alioth_fts_irq_ack(&io, &irq) == ALIOTH_FTS_GPIO_OK);
	assert((reg_of(&fake, 0x52700cu) & 1u) == 0u);
	assert(alioth_fts_irq_mask(&io, &irq) == ALIOTH_FTS_GPIO_OK);
	assert(!irq.armed);
	assert((reg_of(&fake, 0x527008u) & 1u) == 0u);
	assert((reg_of(&fake, 0x527008u) & (1u << 4)) != 0u);

	struct alioth_fts_irq blank = { 0 };
	const uint32_t writes = fake.count;
	assert(alioth_fts_irq_arm(&io, &blank) == ALIOTH_FTS_GPIO_INVALID_ARGUMENT);
	assert(alioth_fts_irq_prepare(0, ALIOTH_FTS_IRQ_EDGE_FALLING, false, 0) ==
	    ALIOTH_FTS_GPIO_INVALID_ARGUMENT);
	assert(fake.count == writes);
}

int
main(void)
{
	test_reset_sequence();
	test_reset_skips_zero_hold();
	test_irq_prepare_is_masked_falling();
	puts("alioth FTS GPIO test passed");
	return 0;
}

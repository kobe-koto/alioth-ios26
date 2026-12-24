#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "../kernel/bsd/dev/alioth/alioth_tlmm.h"

struct fake_tlmm {
	uint32_t ctl[6];
	uint32_t io_reg[6];
	uint32_t gpio[6];
	uint32_t count;
};

static int
index_of(struct fake_tlmm *fake, uint32_t offset, bool create)
{
	for (uint32_t index = 0; index < fake->count; ++index) {
		if (fake->gpio[index] == offset) {
			return (int)index;
		}
	}
	if (!create || fake->count >= 6u) {
		return -1;
	}
	const uint32_t index = fake->count++;
	fake->gpio[index] = offset;
	return (int)index;
}

static uint32_t
fake_read32(void *context, uint32_t offset)
{
	struct fake_tlmm *fake = context;
	const int index = index_of(fake, offset & ~4u, false);
	if (index < 0) {
		return 0;
	}
	if ((offset & 4u) != 0) {
		return fake->io_reg[index];
	}
	return fake->ctl[index];
}

static void
fake_write32(void *context, uint32_t offset, uint32_t value)
{
	struct fake_tlmm *fake = context;
	const int index = index_of(fake, offset, true);
	assert(index >= 0);
	assert((offset & 4u) == 0);
	fake->ctl[index] = value;
}

static void
test_active_encoding(void)
{
	struct alioth_tlmm_pin bus0 = { 0 };
	struct alioth_tlmm_pin bus1 = { 0 };
	struct alioth_tlmm_pin bus2 = { 0 };
	struct alioth_tlmm_pin cs = { 0 };
	struct alioth_tlmm_pin reset = { 0 };
	struct alioth_tlmm_pin irq = { 0 };
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_BUS0, &bus0));
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_BUS1, &bus1));
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_BUS2, &bus2));
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_CS, &cs));
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_RESET, &reset));
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_IRQ, &irq));

	assert(bus0.gpio == 8u && bus0.ctl_offset == 0x908000u);
	assert(bus1.gpio == 9u && bus1.ctl_offset == 0x909000u);
	assert(bus2.gpio == 10u && bus2.ctl_offset == 0x90a000u);
	assert(cs.gpio == 11u && cs.ctl_offset == 0x90b000u);
	assert(reset.gpio == 33u && reset.ctl_offset == 0x521000u);
	assert(irq.gpio == 39u && irq.ctl_offset == 0x527000u);
	assert(bus0.mux == bus1.mux && bus0.mux == bus2.mux && bus0.mux == 1u);
	assert(bus0.drive_ma == 6u && bus1.drive_ma == 6u && bus2.drive_ma == 6u);
	assert(bus0.bias == 1u && bus1.bias == 1u && bus2.bias == 1u);
	assert(cs.mux == 1u && cs.drive_ma == 16u && cs.bias == 3u);
	assert(reset.mux == 0u && reset.drive_ma == 8u && reset.bias == 3u);
	assert(irq.mux == 0u && irq.drive_ma == 8u && irq.bias == 3u);
}

static void
test_apply_preserves_unrelated_bits(void)
{
	struct fake_tlmm fake = { 0 };
	fake.count = 1;
	fake.gpio[0] = 0x908000u;
	fake.ctl[0] = (1u << 11) | (1u << 21);
	fake.io_reg[0] = 1u;
	const struct alioth_tlmm_io io = {
		.context = &fake, .read32 = fake_read32, .write32 = fake_write32
	};
	struct alioth_tlmm_pin pin = { 0 };
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_BUS0, &pin));
	assert(alioth_tlmm_apply(&io, &pin) == ALIOTH_TLMM_OK);
	assert((fake.ctl[0] & (1u << 21)) != 0);
	assert((fake.ctl[0] & (1u << 11)) != 0);
	assert((fake.ctl[0] & (1u << 12)) != 0);
	assert(((fake.ctl[0] >> 2) & 0xfu) == 1u);
	assert((fake.ctl[0] & 3u) == 1u);
	assert(((fake.ctl[0] >> 6) & 7u) == 2u);
	assert(fake.io_reg[0] == 1u);

	struct alioth_tlmm_state state = { 0 };
	assert(alioth_tlmm_read(&io, 8u, &state) == ALIOTH_TLMM_OK);
	assert(alioth_tlmm_matches(&pin, &state));
	assert(state.egpio_present);
	assert(state.input_high);
	assert(!state.output_enabled);
}

static void
test_sleep_and_release(void)
{
	struct alioth_tlmm_pin sleep_bus = { 0 };
	struct alioth_tlmm_pin sleep_reset = { 0 };
	struct alioth_tlmm_pin release_reset = { 0 };
	struct alioth_tlmm_pin release_bus = { .gpio = 9u };
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_SLEEP, ALIOTH_TLMM_PIN_BUS1, &sleep_bus));
	assert(sleep_bus.mux == 0u && sleep_bus.drive_ma == 6u && sleep_bus.bias == 1u);
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_SLEEP, ALIOTH_TLMM_PIN_RESET, &sleep_reset));
	assert(sleep_reset.mux == 0u && sleep_reset.drive_ma == 2u && sleep_reset.bias == 1u);
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_RELEASE, ALIOTH_TLMM_PIN_RESET,
	    &release_reset));
	assert(release_reset.mux == 0u && release_reset.drive_ma == 2u && release_reset.bias == 0u);
	assert(!alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_RELEASE, ALIOTH_TLMM_PIN_BUS1,
	    &release_bus));
	assert(release_bus.gpio == 0 && release_bus.ctl_offset == 0);
}

static void
test_rejects_guessed_config(void)
{
	struct fake_tlmm fake = { 0 };
	const struct alioth_tlmm_io io = {
		.context = &fake, .read32 = fake_read32, .write32 = fake_write32
	};
	struct alioth_tlmm_pin pin = { 0 };
	assert(alioth_tlmm_touch_config(ALIOTH_TLMM_TOUCH_ACTIVE, ALIOTH_TLMM_PIN_CS, &pin));
	pin.drive_ma = 8u;
	assert(alioth_tlmm_apply(&io, &pin) == ALIOTH_TLMM_UNSUPPORTED_PIN);
	assert(fake.count == 0);
	struct alioth_tlmm_state state = { 0 };
	assert(alioth_tlmm_read(&io, 12u, &state) == ALIOTH_TLMM_UNSUPPORTED_PIN);
	assert(alioth_tlmm_read(0, 8u, &state) == ALIOTH_TLMM_INVALID_ARGUMENT);
	assert(alioth_tlmm_apply(0, &pin) == ALIOTH_TLMM_INVALID_ARGUMENT);
	assert(!alioth_tlmm_matches(0, &state));
}

int
main(void)
{
	test_active_encoding();
	test_apply_preserves_unrelated_bits();
	test_sleep_and_release();
	test_rejects_guessed_config();
	puts("alioth TLMM test passed");
	return 0;
}

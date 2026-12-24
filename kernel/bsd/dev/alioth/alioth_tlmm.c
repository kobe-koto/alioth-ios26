#include "alioth_tlmm.h"

#define TLMM_NORTH 0x00900000u
#define TLMM_SOUTH 0x00500000u
#define TLMM_REG_STRIDE 0x1000u
#define TLMM_MUX_BIT 2u
#define TLMM_MUX_MASK (0xfu << TLMM_MUX_BIT)
#define TLMM_PULL_MASK 0x3u
#define TLMM_DRIVE_BIT 6u
#define TLMM_DRIVE_MASK (0x7u << TLMM_DRIVE_BIT)
#define TLMM_OE_BIT 9u
#define TLMM_EGPIO_PRESENT 11u
#define TLMM_EGPIO_ENABLE 12u
#define TLMM_IN_BIT 0u
#define TLMM_OUT_BIT 1u

#define MUX_GPIO 0u
#define MUX_QUP4 1u
#define BIAS_DISABLE 0u
#define BIAS_PULL_DOWN 1u
#define BIAS_PULL_UP 3u

struct alioth_tlmm_facts {
	uint32_t gpio;
	uint32_t tile;
	uint8_t active_mux;
	uint8_t active_drive_ma;
	uint8_t active_bias;
	uint8_t sleep_drive_ma;
	uint8_t sleep_bias;
	bool has_release;
	uint8_t release_drive_ma;
	uint8_t release_bias;
};

static const struct alioth_tlmm_facts touch_pins[ALIOTH_TLMM_PIN_COUNT] = {
	{ 8u, TLMM_NORTH, MUX_QUP4, 6u, BIAS_PULL_DOWN, 6u, BIAS_PULL_DOWN, false, 0u, 0u },
	{ 9u, TLMM_NORTH, MUX_QUP4, 6u, BIAS_PULL_DOWN, 6u, BIAS_PULL_DOWN, false, 0u, 0u },
	{ 10u, TLMM_NORTH, MUX_QUP4, 6u, BIAS_PULL_DOWN, 6u, BIAS_PULL_DOWN, false, 0u, 0u },
	{ 11u, TLMM_NORTH, MUX_QUP4, 16u, BIAS_PULL_UP, 16u, BIAS_PULL_UP, false, 0u, 0u },
	{ 33u, TLMM_SOUTH, MUX_GPIO, 8u, BIAS_PULL_UP, 2u, BIAS_PULL_DOWN, true, 2u, BIAS_DISABLE },
	{ 39u, TLMM_SOUTH, MUX_GPIO, 8u, BIAS_PULL_UP, 2u, BIAS_PULL_DOWN, true, 2u, BIAS_DISABLE },
};

static uint32_t
ctl_offset(const struct alioth_tlmm_facts *facts)
{
	return facts->tile + TLMM_REG_STRIDE * facts->gpio;
}

static const struct alioth_tlmm_facts *
facts_for_gpio(uint32_t gpio)
{
	for (uint32_t index = 0; index < ALIOTH_TLMM_PIN_COUNT; ++index) {
		if (touch_pins[index].gpio == gpio) {
			return &touch_pins[index];
		}
	}
	return 0;
}

static bool
fill_config(enum alioth_tlmm_touch_state state, const struct alioth_tlmm_facts *facts,
	struct alioth_tlmm_pin *out)
{
	*out = (struct alioth_tlmm_pin){
		.gpio = facts->gpio,
		.ctl_offset = ctl_offset(facts),
	};
	if (state == ALIOTH_TLMM_TOUCH_ACTIVE) {
		out->mux = facts->active_mux;
		out->drive_ma = facts->active_drive_ma;
		out->bias = facts->active_bias;
		return true;
	}
	if (state == ALIOTH_TLMM_TOUCH_SLEEP) {
		out->mux = MUX_GPIO;
		out->drive_ma = facts->sleep_drive_ma;
		out->bias = facts->sleep_bias;
		return true;
	}
	if (state == ALIOTH_TLMM_TOUCH_RELEASE && facts->has_release) {
		out->mux = MUX_GPIO;
		out->drive_ma = facts->release_drive_ma;
		out->bias = facts->release_bias;
		return true;
	}
	return false;
}

static bool
known_config(const struct alioth_tlmm_pin *pin)
{
	const struct alioth_tlmm_facts *facts = facts_for_gpio(pin->gpio);
	if (facts == 0 || pin->ctl_offset != ctl_offset(facts)) {
		return false;
	}
	const enum alioth_tlmm_touch_state states[] = {
		ALIOTH_TLMM_TOUCH_ACTIVE,
		ALIOTH_TLMM_TOUCH_SLEEP,
		ALIOTH_TLMM_TOUCH_RELEASE,
	};
	for (uint32_t index = 0; index < 3u; ++index) {
		struct alioth_tlmm_pin expected = { 0 };
		if (!fill_config(states[index], facts, &expected)) {
			continue;
		}
		if (expected.mux == pin->mux && expected.drive_ma == pin->drive_ma &&
		    expected.bias == pin->bias) {
			return true;
		}
	}
	return false;
}

static uint32_t
drive_field(uint8_t drive_ma)
{
	return ((uint32_t)drive_ma / 2u - 1u) << TLMM_DRIVE_BIT;
}

bool
alioth_tlmm_touch_config(enum alioth_tlmm_touch_state state,
	enum alioth_tlmm_touch_pin pin, struct alioth_tlmm_pin *out)
{
	if (out == 0 || (uint32_t)pin >= ALIOTH_TLMM_PIN_COUNT) {
		return false;
	}
	if (state != ALIOTH_TLMM_TOUCH_ACTIVE && state != ALIOTH_TLMM_TOUCH_SLEEP &&
	    state != ALIOTH_TLMM_TOUCH_RELEASE) {
		return false;
	}
	if (!fill_config(state, &touch_pins[pin], out)) {
		*out = (struct alioth_tlmm_pin){ 0 };
		return false;
	}
	return true;
}

enum alioth_tlmm_result
alioth_tlmm_apply(const struct alioth_tlmm_io *io, const struct alioth_tlmm_pin *pin)
{
	if (io == 0 || io->read32 == 0 || io->write32 == 0 || pin == 0) {
		return ALIOTH_TLMM_INVALID_ARGUMENT;
	}
	if (!known_config(pin)) {
		return ALIOTH_TLMM_UNSUPPORTED_PIN;
	}
	uint32_t ctl = io->read32(io->context, pin->ctl_offset);
	ctl &= ~TLMM_MUX_MASK;
	ctl |= (uint32_t)pin->mux << TLMM_MUX_BIT;
	if ((ctl & (1u << TLMM_EGPIO_PRESENT)) != 0) {
		ctl |= 1u << TLMM_EGPIO_ENABLE;
	}
	ctl &= ~TLMM_PULL_MASK;
	ctl |= pin->bias;
	ctl &= ~TLMM_DRIVE_MASK;
	ctl |= drive_field(pin->drive_ma);
	io->write32(io->context, pin->ctl_offset, ctl);
	return ALIOTH_TLMM_OK;
}

enum alioth_tlmm_result
alioth_tlmm_read(const struct alioth_tlmm_io *io, uint32_t gpio, struct alioth_tlmm_state *out)
{
	if (out == 0) {
		return ALIOTH_TLMM_INVALID_ARGUMENT;
	}
	*out = (struct alioth_tlmm_state){ 0 };
	if (io == 0 || io->read32 == 0) {
		return ALIOTH_TLMM_INVALID_ARGUMENT;
	}
	const struct alioth_tlmm_facts *facts = facts_for_gpio(gpio);
	if (facts == 0) {
		return ALIOTH_TLMM_UNSUPPORTED_PIN;
	}
	const uint32_t offset = ctl_offset(facts);
	const uint32_t ctl = io->read32(io->context, offset);
	const uint32_t io_reg = io->read32(io->context, offset + 4u);
	const uint32_t drive = (ctl & TLMM_DRIVE_MASK) >> TLMM_DRIVE_BIT;
	out->gpio = gpio;
	out->ctl_offset = offset;
	out->mux = (uint8_t)((ctl >> TLMM_MUX_BIT) & 0xfu);
	out->drive_ma = (uint8_t)((drive + 1u) * 2u);
	out->bias = (uint8_t)(ctl & TLMM_PULL_MASK);
	out->output_enabled = (ctl & (1u << TLMM_OE_BIT)) != 0;
	out->output_high = (io_reg & (1u << TLMM_OUT_BIT)) != 0;
	out->input_high = (io_reg & (1u << TLMM_IN_BIT)) != 0;
	out->egpio_present = (ctl & (1u << TLMM_EGPIO_PRESENT)) != 0;
	return ALIOTH_TLMM_OK;
}

bool
alioth_tlmm_matches(const struct alioth_tlmm_pin *expected, const struct alioth_tlmm_state *actual)
{
	if (expected == 0 || actual == 0) {
		return false;
	}
	return expected->gpio == actual->gpio && expected->ctl_offset == actual->ctl_offset &&
	    expected->mux == actual->mux && expected->drive_ma == actual->drive_ma &&
	    expected->bias == actual->bias;
}

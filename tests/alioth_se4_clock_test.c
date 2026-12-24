#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_se4_clock.h"

#define GCC_APSS_VOTE 0x52008u
#define GCC_VOTE_ENABLE ((1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 14))
#define GCC_M_AHB_HALT 0x17004u
#define GCC_S_AHB_HALT 0x17008u
#define GCC_CORE_HALT 0x23000u
#define GCC_CORE_2X_HALT 0x23008u
#define GCC_SE4_HALT 0x174ccu
#define GCC_SE4_CMD 0x174d0u
#define GCC_SE4_CFG 0x174d4u
#define GCC_SE4_DFS (GCC_SE4_CMD + 0x14u)
#define CMD_UPDATE (1u << 0)
#define CMD_ROOT_EN (1u << 1)
#define CMD_ROOT_OFF (1u << 31)
#define BRANCH_CLK_OFF (1u << 31)
#define CFG_CXO (1u | (1u << 20))
#define CFG_FIELD_MASK (0x1fu | (0x7u << 8) | (0x3u << 12) | (1u << 20))

struct slot {
	uint32_t offset;
	uint32_t value;
	bool present;
};

struct fake_gcc {
	struct slot slots[32];
	uint32_t writes[64];
	uint32_t write_count;
	uint32_t delay_total;
	bool halt_stuck;
	bool update_stuck;
	bool root_stuck;
	bool s_ahb_hwcg;
};

static struct slot *
find_slot(struct fake_gcc *fake, uint32_t offset, bool create)
{
	for (uint32_t index = 0; index < 32u; ++index) {
		if (fake->slots[index].present && fake->slots[index].offset == offset) {
			return &fake->slots[index];
		}
	}
	if (!create) {
		return 0;
	}
	for (uint32_t index = 0; index < 32u; ++index) {
		if (!fake->slots[index].present) {
			fake->slots[index].present = true;
			fake->slots[index].offset = offset;
			fake->slots[index].value = 0;
			return &fake->slots[index];
		}
	}
	assert(false);
	return 0;
}

static uint32_t
fake_read32(void *context, uint32_t offset)
{
	struct fake_gcc *fake = context;
	if (offset == GCC_M_AHB_HALT || offset == GCC_CORE_HALT ||
	    offset == GCC_CORE_2X_HALT || offset == GCC_SE4_HALT) {
		const struct slot *vote = find_slot(fake, GCC_APSS_VOTE, false);
		const bool voted = vote != 0 && (vote->value & GCC_VOTE_ENABLE) == GCC_VOTE_ENABLE;
		if (fake->halt_stuck || !voted) {
			return BRANCH_CLK_OFF;
		}
		return 0;
	}
	if (offset == GCC_S_AHB_HALT && fake->s_ahb_hwcg) {
		return BRANCH_CLK_OFF | (1u << 1);
	}
	if (offset == GCC_S_AHB_HALT) {
		const struct slot *vote = find_slot(fake, GCC_APSS_VOTE, false);
		const bool voted = vote != 0 && (vote->value & GCC_VOTE_ENABLE) == GCC_VOTE_ENABLE;
		if (fake->halt_stuck || !voted) {
			return BRANCH_CLK_OFF;
		}
		return 0;
	}
	struct slot *slot = find_slot(fake, offset, false);
	uint32_t value = slot == 0 ? 0 : slot->value;
	if (offset == GCC_SE4_CMD && (value & CMD_UPDATE) != 0 && !fake->update_stuck) {
		value &= ~CMD_UPDATE;
		slot->value = value;
	}
	return value;
}

static void
fake_write32(void *context, uint32_t offset, uint32_t value)
{
	struct fake_gcc *fake = context;
	assert(fake->write_count < 64u);
	fake->writes[fake->write_count++] = offset;
	struct slot *slot = find_slot(fake, offset, true);
	if (offset == GCC_SE4_CMD && (value & CMD_ROOT_EN) != 0 && !fake->root_stuck) {
		value &= ~CMD_ROOT_OFF;
	}
	slot->value = value;
}

static void
fake_delay(void *context, uint32_t usec)
{
	struct fake_gcc *fake = context;
	fake->delay_total += usec;
}

static bool
wrote(const struct fake_gcc *fake, uint32_t offset)
{
	for (uint32_t index = 0; index < fake->write_count; ++index) {
		if (fake->writes[index] == offset) {
			return true;
		}
	}
	return false;
}

static void
prepare(struct fake_gcc *fake)
{
	memset(fake, 0, sizeof(*fake));
	find_slot(fake, GCC_APSS_VOTE, true)->value = 1u;
	find_slot(fake, GCC_SE4_CMD, true)->value = CMD_ROOT_OFF;
	find_slot(fake, GCC_SE4_CFG, true)->value = 0x00e00000u;
}

static struct alioth_se4_clock_io
io_for(struct fake_gcc *fake)
{
	return (struct alioth_se4_clock_io){
		.context = fake,
		.read32 = fake_read32,
		.write32 = fake_write32,
		.delay_us = fake_delay,
	};
}

static void
test_cxo_program(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_OK);
	assert(clock.source_hz == 19200000u);
	assert(clock.clock_select == 0);
	assert(!clock.dfs_enabled);
	const struct slot *vote = find_slot(&fake, GCC_APSS_VOTE, false);
	assert(vote->value == (1u | GCC_VOTE_ENABLE));
	const struct slot *cfg = find_slot(&fake, GCC_SE4_CFG, false);
	assert((cfg->value & CFG_FIELD_MASK) == CFG_CXO);
	assert((cfg->value & 0x00e00000u) == 0x00e00000u);
	const struct slot *cmd = find_slot(&fake, GCC_SE4_CMD, false);
	assert((cmd->value & (CMD_ROOT_EN | CMD_UPDATE)) == 0);
	assert(alioth_se4_clock_release(&io) == ALIOTH_SE4_CLOCK_OK);
	assert((vote->value & (1u << 14)) == 0);
	assert((vote->value & ((1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | 1u)) ==
	    ((1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | 1u));
	assert(fake.delay_total >= 10u);
}

static void
test_vote_timeout_restores(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	fake.halt_stuck = true;
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { .source_hz = 1u };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_VOTE_TIMEOUT);
	assert(clock.source_hz == 0 && clock.clock_select == 0);
	assert(find_slot(&fake, GCC_APSS_VOTE, false)->value == 1u);
	assert(!wrote(&fake, GCC_SE4_CFG));
}

static void
test_root_timeout_restores(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	fake.root_stuck = true;
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_ROOT_TIMEOUT);
	assert(find_slot(&fake, GCC_APSS_VOTE, false)->value == 1u);
	assert((find_slot(&fake, GCC_SE4_CMD, false)->value & CMD_ROOT_EN) == 0);
	assert(!wrote(&fake, GCC_SE4_CFG));
}

static void
test_update_timeout_clears_force_enable(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	fake.update_stuck = true;
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_ROOT_TIMEOUT);
	assert(find_slot(&fake, GCC_APSS_VOTE, false)->value == 1u);
	assert((find_slot(&fake, GCC_SE4_CMD, false)->value & CMD_ROOT_EN) == 0);
}

static void
test_hwcg_skips_s_ahb_halt(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	fake.s_ahb_hwcg = true;
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_OK);
	assert(clock.source_hz == 19200000u);
}

static void
program_level(struct fake_gcc *fake, uint32_t index, uint32_t cfg, uint32_t m, uint32_t n)
{
	find_slot(fake, GCC_SE4_CMD + 0x1cu + 4u * index, true)->value = cfg;
	find_slot(fake, GCC_SE4_CMD + 0x5cu + 4u * index, true)->value = m;
	find_slot(fake, GCC_SE4_CMD + 0x9cu + 4u * index, true)->value = n;
}

static void
test_dfs_selects_table_rate(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	find_slot(&fake, GCC_SE4_DFS, true)->value = 1u;
	program_level(&fake, 0, 0x100001u, 0, 0);
	program_level(&fake, 1, 7u << 8, 0, 0);
	program_level(&fake, 2, 11u | (6u << 8), 0, 0);
	program_level(&fake, 3, 1u | (6u << 8) | (2u << 12), 384u, 0xc476u);
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_OK);
	assert(clock.dfs_enabled);
	assert(clock.clock_select == 3u);
	assert(clock.source_hz == 7372800u);
	assert(!wrote(&fake, GCC_SE4_CMD));
	assert(!wrote(&fake, GCC_SE4_CFG));
	assert(find_slot(&fake, GCC_APSS_VOTE, false)->value == (1u | GCC_VOTE_ENABLE));
}

static void
test_dfs_unresolved_restores(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	find_slot(&fake, GCC_SE4_DFS, true)->value = 1u;
	program_level(&fake, 0, 7u << 8, 0, 0);
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_DFS_UNRESOLVED);
	assert(clock.source_hz == 0);
	assert(find_slot(&fake, GCC_APSS_VOTE, false)->value == 1u);
	assert(!wrote(&fake, GCC_SE4_CFG));
}

static void
test_dfs_falls_back_to_lowest(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	find_slot(&fake, GCC_SE4_DFS, true)->value = 1u;
	program_level(&fake, 4, 1u, 0, 0);
	program_level(&fake, 5, 11u | (6u << 8), 0, 0);
	const struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_OK);
	assert(clock.clock_select == 4u);
	assert(clock.source_hz == 19200000u);
}

static void
test_invalid_argument(void)
{
	struct fake_gcc fake;
	prepare(&fake);
	struct alioth_se4_clock_io io = io_for(&fake);
	struct alioth_se4_clock clock = { 0 };
	assert(alioth_se4_clock_enable(0, &clock) == ALIOTH_SE4_CLOCK_INVALID_ARGUMENT);
	assert(alioth_se4_clock_enable(&io, 0) == ALIOTH_SE4_CLOCK_INVALID_ARGUMENT);
	io.delay_us = 0;
	assert(alioth_se4_clock_enable(&io, &clock) == ALIOTH_SE4_CLOCK_INVALID_ARGUMENT);
	assert(alioth_se4_clock_release(0) == ALIOTH_SE4_CLOCK_INVALID_ARGUMENT);
}

int
main(void)
{
	test_cxo_program();
	test_vote_timeout_restores();
	test_root_timeout_restores();
	test_update_timeout_clears_force_enable();
	test_hwcg_skips_s_ahb_halt();
	test_dfs_selects_table_rate();
	test_dfs_unresolved_restores();
	test_dfs_falls_back_to_lowest();
	test_invalid_argument();
	puts("alioth SE4 clock test passed");
	return 0;
}

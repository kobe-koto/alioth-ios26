#include "alioth_se4_clock.h"

#define GCC_APSS_VOTE 0x52008u
#define GCC_VOTE_M_AHB (1u << 6)
#define GCC_VOTE_S_AHB (1u << 7)
#define GCC_VOTE_CORE (1u << 8)
#define GCC_VOTE_CORE_2X (1u << 9)
#define GCC_VOTE_SE4 (1u << 14)
#define GCC_VOTE_ENABLE (GCC_VOTE_M_AHB | GCC_VOTE_S_AHB | GCC_VOTE_CORE | \
	GCC_VOTE_CORE_2X | GCC_VOTE_SE4)

#define GCC_M_AHB_HALT 0x17004u
#define GCC_S_AHB_HALT 0x17008u
#define GCC_CORE_HALT 0x23000u
#define GCC_CORE_2X_HALT 0x23008u
#define GCC_SE4_HALT 0x174ccu
#define GCC_SE4_CMD 0x174d0u
#define GCC_SE4_CFG 0x174d4u

#define CMD_UPDATE (1u << 0)
#define CMD_ROOT_EN (1u << 1)
#define CMD_ROOT_OFF (1u << 31)
#define BRANCH_CLK_OFF (1u << 31)
#define BRANCH_NOC_FSM_ON (0x2u << 28)
#define BRANCH_HALT_MASK ((0x7u << 28) | BRANCH_CLK_OFF)
#define HWCG_BIT (1u << 1)

#define CFG_SRC_SEL_SHIFT 8u
#define CFG_MODE_SHIFT 12u
#define CFG_HW_CLK_CTRL (1u << 20)
#define CFG_FIELD_MASK (0x1fu | (0x7u << 8) | (0x3u << 12) | CFG_HW_CLK_CTRL)
#define CFG_CXO (1u | CFG_HW_CLK_CTRL)
#define CXO_HZ 19200000u
#define GPLL0_MAIN_HZ 600000000u
#define GPLL0_EVEN_HZ 300000000u
#define SE4_RATE_MAX_HZ 100000000u
#define SPI_TARGET_HZ 10000000u

#define DFS_CMD_OFFSET 0x14u
#define DFS_ENABLE (1u << 0)
#define DFS_LEVELS 8u
#define MND_MASK 0xffffu
#define BRANCH_POLLS 200u
#define ROOT_POLLS 500u
#define RELEASE_DELAY_US 10u

struct alioth_se4_level {
	uint32_t index;
	uint32_t rate_hz;
};

static uint32_t
clock_read(const struct alioth_se4_clock_io *io, uint32_t offset)
{
	return io->read32(io->context, offset);
}

static void
clock_write(const struct alioth_se4_clock_io *io, uint32_t offset, uint32_t value)
{
	io->write32(io->context, offset, value);
}

static void
clock_rmw(const struct alioth_se4_clock_io *io, uint32_t offset, uint32_t clear,
	uint32_t set)
{
	const uint32_t value = clock_read(io, offset);
	clock_write(io, offset, (value & ~clear) | set);
}

static bool
io_ok(const struct alioth_se4_clock_io *io)
{
	return io != 0 && io->read32 != 0 && io->write32 != 0 && io->delay_us != 0;
}

static bool
branch_running(uint32_t value)
{
	value &= BRANCH_HALT_MASK;
	return (value & BRANCH_CLK_OFF) == 0 || value == BRANCH_NOC_FSM_ON;
}

static bool
wait_branch(const struct alioth_se4_clock_io *io, uint32_t halt, bool hwcg)
{
	if (hwcg && (clock_read(io, halt) & HWCG_BIT) != 0) {
		return true;
	}
	for (uint32_t attempt = 0; attempt < BRANCH_POLLS; ++attempt) {
		if (branch_running(clock_read(io, halt))) {
			return true;
		}
		io->delay_us(io->context, 1);
	}
	return false;
}

static bool
wait_clear(const struct alioth_se4_clock_io *io, uint32_t offset, uint32_t bit,
	uint32_t polls)
{
	for (uint32_t attempt = 0; attempt < polls; ++attempt) {
		if ((clock_read(io, offset) & bit) == 0) {
			return true;
		}
		io->delay_us(io->context, 1);
	}
	return false;
}

static bool
parent_hz(uint32_t src, uint32_t *hz)
{
	if (src == 0) {
		*hz = CXO_HZ;
		return true;
	}
	if (src == 1) {
		*hz = GPLL0_MAIN_HZ;
		return true;
	}
	if (src == 6) {
		*hz = GPLL0_EVEN_HZ;
		return true;
	}
	return false;
}

static bool
decode_level(const struct alioth_se4_clock_io *io, uint32_t index, uint32_t *rate_hz)
{
	const uint32_t cfg = clock_read(io, GCC_SE4_CMD + 0x1cu + 4u * index);
	const uint32_t hid = cfg & 0x1fu;
	const uint32_t src = (cfg >> CFG_SRC_SEL_SHIFT) & 7u;
	const uint32_t mode = (cfg >> CFG_MODE_SHIFT) & 3u;
	/*
	 * gcc-kona.c stores every divider as 2*h-1, so a programmed level has a
	 * non-zero hid field. Zero is an unprogrammed slot, not the CXO entry.
	 */
	if (hid == 0) {
		return false;
	}
	const uint32_t pre_div = hid;
	uint32_t parent = 0;
	if (!parent_hz(src, &parent)) {
		return false;
	}
	uint64_t rate = (uint64_t)parent * 2u / (pre_div + 1u);
	if (mode != 0) {
		const uint32_t m = clock_read(io, GCC_SE4_CMD + 0x5cu + 4u * index) & MND_MASK;
		const uint32_t n_reg = clock_read(io, GCC_SE4_CMD + 0x9cu + 4u * index);
		const uint32_t n = ((~n_reg) & MND_MASK) + m;
		if (m == 0 || n == 0) {
			return false;
		}
		rate = rate * m / n;
	}
	if (rate == 0 || rate > SE4_RATE_MAX_HZ) {
		return false;
	}
	*rate_hz = (uint32_t)rate;
	return true;
}

static bool
select_dfs_level(const struct alioth_se4_clock_io *io, struct alioth_se4_level *selected)
{
	bool under_cap = false;
	bool any = false;
	struct alioth_se4_level best_under = { 0, 0 };
	struct alioth_se4_level lowest = { 0, UINT32_MAX };
	for (uint32_t index = 0; index < DFS_LEVELS; ++index) {
		uint32_t rate_hz = 0;
		if (!decode_level(io, index, &rate_hz)) {
			continue;
		}
		if (!any || rate_hz < lowest.rate_hz) {
			lowest.index = index;
			lowest.rate_hz = rate_hz;
			any = true;
		}
		if (rate_hz <= SPI_TARGET_HZ && (!under_cap || rate_hz > best_under.rate_hz)) {
			best_under.index = index;
			best_under.rate_hz = rate_hz;
			under_cap = true;
		}
	}
	if (under_cap) {
		*selected = best_under;
		return true;
	}
	if (!any) {
		return false;
	}
	*selected = lowest;
	return true;
}

static bool
program_cxo(const struct alioth_se4_clock_io *io)
{
	clock_rmw(io, GCC_SE4_CMD, 0, CMD_ROOT_EN);
	if (!wait_clear(io, GCC_SE4_CMD, CMD_ROOT_OFF, ROOT_POLLS)) {
		clock_rmw(io, GCC_SE4_CMD, CMD_ROOT_EN, 0);
		return false;
	}
	clock_rmw(io, GCC_SE4_CFG, CFG_FIELD_MASK, CFG_CXO);
	clock_rmw(io, GCC_SE4_CMD, 0, CMD_UPDATE);
	const bool updated = wait_clear(io, GCC_SE4_CMD, CMD_UPDATE, ROOT_POLLS);
	clock_rmw(io, GCC_SE4_CMD, CMD_ROOT_EN, 0);
	if (!updated) {
		return false;
	}
	return (clock_read(io, GCC_SE4_CFG) & CFG_FIELD_MASK) == CFG_CXO;
}

static void
restore_vote(const struct alioth_se4_clock_io *io, uint32_t saved)
{
	clock_write(io, GCC_APSS_VOTE, saved);
}

enum alioth_se4_clock_result
alioth_se4_clock_enable(const struct alioth_se4_clock_io *io, struct alioth_se4_clock *out)
{
	if (out == 0) {
		return ALIOTH_SE4_CLOCK_INVALID_ARGUMENT;
	}
	*out = (struct alioth_se4_clock){ 0 };
	if (!io_ok(io)) {
		return ALIOTH_SE4_CLOCK_INVALID_ARGUMENT;
	}

	const uint32_t saved = clock_read(io, GCC_APSS_VOTE);
	clock_write(io, GCC_APSS_VOTE, saved | GCC_VOTE_ENABLE);
	if (!wait_branch(io, GCC_M_AHB_HALT, false) ||
	    !wait_branch(io, GCC_S_AHB_HALT, true) ||
	    !wait_branch(io, GCC_CORE_HALT, false) ||
	    !wait_branch(io, GCC_CORE_2X_HALT, false) ||
	    !wait_branch(io, GCC_SE4_HALT, false)) {
		restore_vote(io, saved);
		return ALIOTH_SE4_CLOCK_VOTE_TIMEOUT;
	}

	if ((clock_read(io, GCC_SE4_CMD + DFS_CMD_OFFSET) & DFS_ENABLE) != 0) {
		struct alioth_se4_level selected = { 0, 0 };
		if (!select_dfs_level(io, &selected)) {
			restore_vote(io, saved);
			return ALIOTH_SE4_CLOCK_DFS_UNRESOLVED;
		}
		out->source_hz = selected.rate_hz;
		out->clock_select = selected.index;
		out->dfs_enabled = true;
		return ALIOTH_SE4_CLOCK_OK;
	}

	if (!program_cxo(io)) {
		restore_vote(io, saved);
		return ALIOTH_SE4_CLOCK_ROOT_TIMEOUT;
	}
	out->source_hz = CXO_HZ;
	out->clock_select = 0;
	out->dfs_enabled = false;
	return ALIOTH_SE4_CLOCK_OK;
}

enum alioth_se4_clock_result
alioth_se4_clock_release(const struct alioth_se4_clock_io *io)
{
	if (!io_ok(io)) {
		return ALIOTH_SE4_CLOCK_INVALID_ARGUMENT;
	}
	clock_rmw(io, GCC_APSS_VOTE, GCC_VOTE_SE4, 0);
	io->delay_us(io->context, RELEASE_DELAY_US);
	return ALIOTH_SE4_CLOCK_OK;
}

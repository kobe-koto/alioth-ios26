#ifndef ALIOTH_SE4_CLOCK_H
#define ALIOTH_SE4_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/*
 * QUPv3 wrap0 SE4 clock vote and root setup.
 *
 * Offsets are relative to the GCC window. The live DT places that window at
 * 0x100000 with size 0x1f0000; the caller must map at least that size and pass
 * window-relative offsets. This does not locate the node itself.
 *
 * Register facts are from KosminorKernel-Alioth
 * dc53fdef4ffe293f7643329941d88925add1e257 drivers/clk/qcom/gcc-kona.c and
 * clk-rcg2.c. Parent rates used to decode a DFS table are the rates implied by
 * that file's frequency table, not a measured PLL lock. An unknown parent fails
 * closed. A DFS-enabled root is never rewritten.
 */

struct alioth_se4_clock_io {
	void *context;
	uint32_t (*read32)(void *context, uint32_t offset);
	void (*write32)(void *context, uint32_t offset, uint32_t value);
	void (*delay_us)(void *context, uint32_t usec);
};

enum alioth_se4_clock_result {
	ALIOTH_SE4_CLOCK_OK,
	ALIOTH_SE4_CLOCK_INVALID_ARGUMENT,
	ALIOTH_SE4_CLOCK_VOTE_TIMEOUT,
	ALIOTH_SE4_CLOCK_ROOT_TIMEOUT,
	ALIOTH_SE4_CLOCK_DFS_UNRESOLVED
};

struct alioth_se4_clock {
	uint32_t source_hz;
	uint32_t clock_select;
	bool dfs_enabled;
};

enum alioth_se4_clock_result alioth_se4_clock_enable(
	const struct alioth_se4_clock_io *io, struct alioth_se4_clock *out);

/*
 * Drop only the SE4 branch vote. Wrapper votes stay set because those bits are
 * shared with the other wrap0 engines. Does not rewrite a DFS root.
 */
enum alioth_se4_clock_result alioth_se4_clock_release(
	const struct alioth_se4_clock_io *io);

#endif

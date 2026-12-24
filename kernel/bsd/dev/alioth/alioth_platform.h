#ifndef ALIOTH_PLATFORM_H
#define ALIOTH_PLATFORM_H

#include <stdint.h>

/*
 * Alioth (SM8250-AC / Kona) GIC as the loader publishes it under /arm-io/gic,
 * and as the live Linux DT intc@17a00000 has it.
 *
 *   io_base     0x00400000
 *   GICD        0x17a00000  size 0x10000
 *   GICR        0x17a60000  size 0x100000
 *   relative    0x17600000 / 0x17660000
 *
 * Those relative words are the same pair the k60pro tree treats as "redwood".
 * GIC alone must not enable redwood Adreno/Goodix/cpufreq on this phone.
 * Discriminators: chip-id 0x8150, board-id 0x08, or /arm-io alioth=1.
 * Nothing here maps memory or touches the phone.
 */

#define ALIOTH_SOC_BASE      0x00400000ull
#define ALIOTH_GICD          0x17a00000ull
#define ALIOTH_GICR          0x17a60000ull
#define ALIOTH_GICD_SIZE     0x10000ull
#define ALIOTH_GICR_SIZE     0x100000ull
#define ALIOTH_GICD_REL      (ALIOTH_GICD - ALIOTH_SOC_BASE)
#define ALIOTH_GICR_REL      (ALIOTH_GICR - ALIOTH_SOC_BASE)

#define ALIOTH_REDWOOD_GICD_REL 0x17600000ull
#define ALIOTH_REDWOOD_GICR_REL 0x17660000ull

enum alioth_platform_result {
	ALIOTH_PLATFORM_OK = 0,
	ALIOTH_PLATFORM_INVALID_ARGUMENT,
	ALIOTH_PLATFORM_NO_MATCH
};

static inline int
alioth_platform_gic_rel(uint64_t io_base, uint64_t dist, uint64_t dist_sz,
    uint64_t redist, uint64_t redist_sz)
{
	if (io_base != ALIOTH_SOC_BASE || dist_sz != ALIOTH_GICD_SIZE ||
	    redist_sz != ALIOTH_GICR_SIZE) {
		return ALIOTH_PLATFORM_NO_MATCH;
	}
	if (dist != ALIOTH_GICD_REL || redist != ALIOTH_GICR_REL) {
		return ALIOTH_PLATFORM_NO_MATCH;
	}
	return ALIOTH_PLATFORM_OK;
}

/* 1 if this GIC pair is the k60pro redwood detect. Alioth collides. */
static inline int
alioth_platform_gic_looks_redwood(uint64_t io_base, uint64_t dist, uint64_t redist)
{
	return io_base == ALIOTH_SOC_BASE && dist == ALIOTH_REDWOOD_GICD_REL &&
	    redist == ALIOTH_REDWOOD_GICR_REL;
}

/*
 * Alioth only when GIC matches and a discriminator is present.
 * chip_ok: chip-id is 0x8150. alioth_prop: /arm-io alioth=1.
 */
static inline int
alioth_platform_is_alioth(int gic_ok, int chip_ok, int alioth_prop)
{
	if (!gic_ok) {
		return 0;
	}
	return (chip_ok || alioth_prop) ? 1 : 0;
}

#endif

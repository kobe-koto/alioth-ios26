#include <assert.h>
#include <stdio.h>

#include "../kernel/bsd/dev/alioth/alioth_platform.h"

int
main(void)
{
	assert(ALIOTH_GICD_REL == 0x17600000ull);
	assert(ALIOTH_GICR_REL == 0x17660000ull);
	assert(alioth_platform_gic_rel(ALIOTH_SOC_BASE, ALIOTH_GICD_REL, ALIOTH_GICD_SIZE,
	    ALIOTH_GICR_REL, ALIOTH_GICR_SIZE) == ALIOTH_PLATFORM_OK);
	assert(alioth_platform_gic_rel(ALIOTH_SOC_BASE, 0x16D00000ull, ALIOTH_GICD_SIZE,
	    0x16D80000ull, 0x200000ull) == ALIOTH_PLATFORM_NO_MATCH);
	assert(alioth_platform_gic_looks_redwood(ALIOTH_SOC_BASE, ALIOTH_GICD_REL, ALIOTH_GICR_REL) == 1);
	assert(alioth_platform_gic_looks_redwood(ALIOTH_SOC_BASE, 0x16D00000ull, 0x16D80000ull) == 0);
	assert(alioth_platform_is_alioth(1, 0, 0) == 0);
	assert(alioth_platform_is_alioth(1, 1, 0) == 1);
	assert(alioth_platform_is_alioth(1, 0, 1) == 1);
	assert(alioth_platform_is_alioth(0, 1, 1) == 0);
	puts("alioth platform test passed");
	return 0;
}

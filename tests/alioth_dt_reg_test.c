#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_dt_reg.h"

static void
put_be32(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)(value >> 24);
	bytes[1] = (uint8_t)(value >> 16);
	bytes[2] = (uint8_t)(value >> 8);
	bytes[3] = (uint8_t)value;
}

static void
put_reg(uint8_t *property, unsigned index, uint64_t address, uint64_t size)
{
	uint8_t *entry = property + index * 16u;
	put_be32(entry, (uint32_t)(address >> 32));
	put_be32(entry + 4, (uint32_t)address);
	put_be32(entry + 8, (uint32_t)(size >> 32));
	put_be32(entry + 12, (uint32_t)size);
}

int
main(void)
{
	uint8_t property[48] = { 0 };
	uint64_t address = 0;
	uint64_t size = 0;

	put_reg(property, 0, 0x18200000u, 0x10000u);
	put_reg(property, 1, 0x18210000u, 0x10000u);
	put_reg(property, 2, 0x18220000u, 0x10000u);
	assert(alioth_dt_reg_get(property, sizeof(property), 2, 2, 2, &address, &size) ==
	    ALIOTH_DT_REG_OK);
	assert(address == 0x18220000u && size == 0x10000u);
	assert(alioth_dt_reg_get(property, sizeof(property), 2, 2, 3, &address, &size) ==
	    ALIOTH_DT_REG_OUT_OF_RANGE);
	assert(alioth_dt_reg_get(property, sizeof(property) - 1u, 2, 2, 2,
	    &address, &size) == ALIOTH_DT_REG_INVALID_PROPERTY);
	assert(alioth_dt_reg_get(property, sizeof(property), 3, 2, 0,
	    &address, &size) == ALIOTH_DT_REG_INVALID_PROPERTY);
	assert(alioth_dt_reg_get(NULL, sizeof(property), 2, 2, 0,
	    &address, &size) == ALIOTH_DT_REG_INVALID_ARGUMENT);

	memset(property, 0, sizeof(property));
	assert(alioth_dt_reg_get(property, 16, 2, 2, 0, &address, &size) ==
	    ALIOTH_DT_REG_INVALID_PROPERTY);
	put_be32(property, UINT32_MAX);
	put_be32(property + 4, UINT32_MAX);
	put_be32(property + 8, 0);
	put_be32(property + 12, 1);
	assert(alioth_dt_reg_get(property, 16, 2, 2, 0, &address, &size) ==
	    ALIOTH_DT_REG_INVALID_PROPERTY);

	puts("alioth_dt_reg_test: ok");
	return 0;
}

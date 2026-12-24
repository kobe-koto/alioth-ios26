#ifndef ALIOTH_DT_REG_H
#define ALIOTH_DT_REG_H

#include <stddef.h>
#include <stdint.h>

enum alioth_dt_reg_result {
	ALIOTH_DT_REG_OK,
	ALIOTH_DT_REG_INVALID_ARGUMENT,
	ALIOTH_DT_REG_INVALID_PROPERTY,
	ALIOTH_DT_REG_OUT_OF_RANGE
};

enum alioth_dt_reg_result alioth_dt_reg_get(const uint8_t *property,
	size_t property_size, uint32_t address_cells, uint32_t size_cells,
	uint32_t index, uint64_t *address, uint64_t *size);

#endif

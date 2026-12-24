#include "alioth_dt_reg.h"

static uint32_t
read_be32(const uint8_t *bytes)
{
	return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
	    ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
}

static uint64_t
read_cells(const uint8_t *bytes, uint32_t cells)
{
	uint64_t value = 0;
	for (uint32_t index = 0; index < cells; ++index) {
		value = (value << 32) | read_be32(bytes + index * 4u);
	}
	return value;
}

enum alioth_dt_reg_result
alioth_dt_reg_get(const uint8_t *property, size_t property_size,
	uint32_t address_cells, uint32_t size_cells, uint32_t index,
	uint64_t *address, uint64_t *size)
{
	if (property == NULL || address == NULL || size == NULL) {
		return ALIOTH_DT_REG_INVALID_ARGUMENT;
	}
	if (address_cells == 0 || address_cells > 2 || size_cells == 0 || size_cells > 2) {
		return ALIOTH_DT_REG_INVALID_PROPERTY;
	}
	const size_t entry_cells = (size_t)address_cells + size_cells;
	const size_t entry_bytes = entry_cells * sizeof(uint32_t);
	if (property_size == 0 || property_size % entry_bytes != 0) {
		return ALIOTH_DT_REG_INVALID_PROPERTY;
	}
	const size_t entry_count = property_size / entry_bytes;
	if ((size_t)index >= entry_count) {
		return ALIOTH_DT_REG_OUT_OF_RANGE;
	}
	const uint8_t *entry = property + (size_t)index * entry_bytes;
	const uint64_t parsed_address = read_cells(entry, address_cells);
	const uint64_t parsed_size = read_cells(entry + address_cells * 4u, size_cells);
	if (parsed_size == 0 || parsed_address > UINT64_MAX - parsed_size) {
		return ALIOTH_DT_REG_INVALID_PROPERTY;
	}
	*address = parsed_address;
	*size = parsed_size;
	return ALIOTH_DT_REG_OK;
}

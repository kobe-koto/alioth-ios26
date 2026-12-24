#ifndef ALIOTH_CMD_DB_H
#define ALIOTH_CMD_DB_H

#include <stddef.h>
#include <stdint.h>

enum alioth_cmd_db_result {
	ALIOTH_CMD_DB_OK,
	ALIOTH_CMD_DB_INVALID_ARGUMENT,
	ALIOTH_CMD_DB_INVALID_DATABASE,
	ALIOTH_CMD_DB_NOT_FOUND,
	ALIOTH_CMD_DB_AMBIGUOUS,
	ALIOTH_CMD_DB_WRONG_RESOURCE_TYPE
};

enum alioth_cmd_db_result alioth_cmd_db_lookup_vrm(const uint8_t *database,
	size_t database_size, const char *resource_name, uint32_t *address);

#endif

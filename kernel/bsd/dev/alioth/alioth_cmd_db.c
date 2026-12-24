#include "alioth_cmd_db.h"

#include <stdbool.h>
#include <string.h>

#define CMD_DB_HEADER_BYTES 144u
#define CMD_DB_VERSION 3u
#define CMD_DB_SLAVE_COUNT 8u
#define CMD_DB_SLAVE_BYTES 16u
#define CMD_DB_ENTRY_BYTES 24u
#define CMD_DB_MAX_ENTRIES 512u
#define CMD_DB_VRM_SLAVE 4u
#define CMD_DB_VRM_ADDRESS_TYPE 4u

static uint16_t
read_le16(const uint8_t *bytes)
{
	return (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t
read_le32(const uint8_t *bytes)
{
	return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
	    ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static bool
span_valid(size_t offset, size_t length, size_t size)
{
	return offset <= size && length <= size - offset;
}

static bool
make_resource_id(const char *name, uint8_t resource_id[8])
{
	size_t length = 0;

	while (length < 8 && name[length] != '\0') {
		resource_id[length] = (uint8_t)name[length];
		++length;
	}
	if (length == 0 || (length == 8 && name[length] != '\0')) {
		return false;
	}
	while (length < 8) {
		resource_id[length++] = 0;
	}
	return true;
}

enum alioth_cmd_db_result
alioth_cmd_db_lookup_vrm(const uint8_t *database, size_t database_size,
	const char *resource_name, uint32_t *address)
{
	static const uint8_t magic[4] = { 0xdb, 0x30, 0x03, 0x0c };
	uint8_t resource_id[8];
	uint32_t found_address = 0;
	unsigned found = 0;
	bool wrong_type = false;

	if (database == NULL || resource_name == NULL || address == NULL) {
		return ALIOTH_CMD_DB_INVALID_ARGUMENT;
	}
	if (!make_resource_id(resource_name, resource_id)) {
		return ALIOTH_CMD_DB_INVALID_ARGUMENT;
	}
	if (database_size < CMD_DB_HEADER_BYTES ||
	    read_le32(database) != CMD_DB_VERSION ||
	    memcmp(database + 4, magic, sizeof(magic)) != 0) {
		return ALIOTH_CMD_DB_INVALID_DATABASE;
	}

	for (unsigned slave_index = 0; slave_index < CMD_DB_SLAVE_COUNT; ++slave_index) {
		const size_t slave_offset = 8u + slave_index * CMD_DB_SLAVE_BYTES;
		const uint8_t *slave = database + slave_offset;
		const uint16_t slave_id = read_le16(slave);
		const size_t header_offset = CMD_DB_HEADER_BYTES + read_le16(slave + 2);
		const size_t data_offset = CMD_DB_HEADER_BYTES + read_le16(slave + 4);
		const uint16_t entry_count = read_le16(slave + 6);
		size_t entries_size;

		if (slave_id == 0) {
			continue;
		}
		if (entry_count > CMD_DB_MAX_ENTRIES) {
			return ALIOTH_CMD_DB_INVALID_DATABASE;
		}
		entries_size = (size_t)entry_count * CMD_DB_ENTRY_BYTES;
		if (!span_valid(header_offset, entries_size, database_size) ||
		    data_offset > database_size) {
			return ALIOTH_CMD_DB_INVALID_DATABASE;
		}

		for (unsigned entry_index = 0; entry_index < entry_count; ++entry_index) {
			const size_t entry_offset = header_offset +
			    (size_t)entry_index * CMD_DB_ENTRY_BYTES;
			const uint8_t *entry = database + entry_offset;
			const size_t value_offset = data_offset + read_le16(entry + 22);
			const size_t value_size = read_le16(entry + 20);
			const uint32_t entry_address = read_le32(entry + 16);

			if (!span_valid(value_offset, value_size, database_size)) {
				return ALIOTH_CMD_DB_INVALID_DATABASE;
			}
			if (memcmp(entry, resource_id, sizeof(resource_id)) != 0) {
				continue;
			}
			if (slave_id != CMD_DB_VRM_SLAVE || entry_address == 0 ||
			    (entry_address & 3u) != 0 ||
			    ((entry_address >> 16) & 0x0fu) != CMD_DB_VRM_ADDRESS_TYPE) {
				wrong_type = true;
				continue;
			}
			found_address = entry_address;
			++found;
		}
	}

	if (wrong_type) {
		return ALIOTH_CMD_DB_WRONG_RESOURCE_TYPE;
	}
	if (found > 1) {
		return ALIOTH_CMD_DB_AMBIGUOUS;
	}
	if (found == 0) {
		return ALIOTH_CMD_DB_NOT_FOUND;
	}
	*address = found_address;
	return ALIOTH_CMD_DB_OK;
}

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_cmd_db.h"

#define DB_SIZE 0x20000u
#define DB_DATA_OFFSET 144u
#define DB_ENTRY_OFFSET 0x100u
#define DB_RESOURCE_OFFSET 0x400u

static void
put_le16(uint8_t *bytes, uint16_t value)
{
	bytes[0] = (uint8_t)value;
	bytes[1] = (uint8_t)(value >> 8);
}

static void
put_le32(uint8_t *bytes, uint32_t value)
{
	bytes[0] = (uint8_t)value;
	bytes[1] = (uint8_t)(value >> 8);
	bytes[2] = (uint8_t)(value >> 16);
	bytes[3] = (uint8_t)(value >> 24);
}

static void
put_entry(uint8_t *database, unsigned slave_index, unsigned entry_index,
	const char *name, uint32_t address)
{
	uint8_t *slave = database + 8u + slave_index * 16u;
	uint8_t *entry = database + DB_DATA_OFFSET + DB_ENTRY_OFFSET +
	    slave_index * 24u + entry_index * 24u;
	const size_t name_length = strlen(name);

	assert(name_length <= 8);
	memcpy(entry, name, name_length);
	put_le32(entry + 16, address);
	put_le16(entry + 20, 4);
	put_le16(entry + 22, (uint16_t)(entry_index * 4u));
	put_le16(slave, 4);
	put_le16(slave + 2, (uint16_t)(DB_ENTRY_OFFSET + slave_index * 24u));
	put_le16(slave + 4, DB_RESOURCE_OFFSET);
	put_le16(slave + 6, (uint16_t)(entry_index + 1u));
}

static void
init_database(uint8_t *database)
{
	memset(database, 0, DB_SIZE);
	put_le32(database, 3);
	database[4] = 0xdb;
	database[5] = 0x30;
	database[6] = 0x03;
	database[7] = 0x0c;
}

int
main(void)
{
	static uint8_t database[DB_SIZE];
	uint32_t address = 0;

	init_database(database);
	put_entry(database, 0, 0, "ldoc1", 0x00440000u);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc1", &address) ==
	    ALIOTH_CMD_DB_OK);
	assert(address == 0x00440000u);

	address = 0xfeedfaceu;
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc10", &address) ==
	    ALIOTH_CMD_DB_NOT_FOUND);
	assert(address == 0xfeedfaceu);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "", &address) ==
	    ALIOTH_CMD_DB_INVALID_ARGUMENT);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "resource9", &address) ==
	    ALIOTH_CMD_DB_INVALID_ARGUMENT);
	assert(alioth_cmd_db_lookup_vrm(database, DB_DATA_OFFSET - 1u, "ldoc1", &address) ==
	    ALIOTH_CMD_DB_INVALID_DATABASE);

	init_database(database);
	put_entry(database, 0, 0, "ldoc1", 0x00310000u);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc1", &address) ==
	    ALIOTH_CMD_DB_WRONG_RESOURCE_TYPE);

	init_database(database);
	put_entry(database, 0, 0, "ldoc1", 0x00440000u);
	put_entry(database, 1, 0, "ldoc1", 0x00440004u);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc1", &address) ==
	    ALIOTH_CMD_DB_AMBIGUOUS);

	init_database(database);
	put_entry(database, 0, 0, "ldoc1", 0x00440000u);
	put_le16(database + 8 + 6, UINT16_MAX);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc1", &address) ==
	    ALIOTH_CMD_DB_INVALID_DATABASE);

	init_database(database);
	put_entry(database, 0, 0, "ldoc1", 0x00440000u);
	put_le32(database, 2);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc1", &address) ==
	    ALIOTH_CMD_DB_INVALID_DATABASE);

	init_database(database);
	put_entry(database, 0, 0, "ldoc1", 0x00440000u);
	put_le16(database + DB_DATA_OFFSET + DB_ENTRY_OFFSET + 20, UINT16_MAX);
	put_le16(database + DB_DATA_OFFSET + DB_ENTRY_OFFSET + 22, UINT16_MAX);
	assert(alioth_cmd_db_lookup_vrm(database, sizeof(database), "ldoc1", &address) ==
	    ALIOTH_CMD_DB_INVALID_DATABASE);

	puts("alioth_cmd_db_test: ok");
	return 0;
}

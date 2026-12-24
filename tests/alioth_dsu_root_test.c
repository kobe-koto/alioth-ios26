#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_dsu_root.h"

#define OS_BYTES (0x245a00ULL * 4096ULL)
#define CX_BYTES (0x139a00ULL * 4096ULL)

static void
test_parse(void)
{
	struct alioth_dsu_volume os, cx;
	char line[96];

	assert(alioth_dsu_parse_vol("dsu_vol=0,9758048256,9758048256,5261754368", &os, &cx) == ALIOTH_DSU_ROOT_OK);
	assert(os.offset == 0);
	assert(os.bytes == OS_BYTES);
	assert(cx.offset == OS_BYTES);
	assert(cx.bytes == CX_BYTES);

	assert(alioth_dsu_parse_vol("0,9758048256,9758048256,5261754368", &os, &cx) == ALIOTH_DSU_ROOT_OK);
	assert(os.bytes == OS_BYTES);

	snprintf(line, sizeof(line), "dsu_vol=0,%llu,%llu,%llu",
	    (unsigned long long)OS_BYTES,
	    (unsigned long long)(OS_BYTES + 4096u),
	    (unsigned long long)CX_BYTES);
	assert(alioth_dsu_parse_vol(line, &os, &cx) == ALIOTH_DSU_ROOT_OK);
	assert(cx.offset == OS_BYTES + 4096u);

	assert(alioth_dsu_parse_vol("dsu_vol=0,9758048256,9758048256,5261754368 extra", &os, &cx) == ALIOTH_DSU_ROOT_OK);
	assert(alioth_dsu_parse_vol("dsu_vol=0,9758048256,9758048256,5261754368x", &os, &cx) == ALIOTH_DSU_ROOT_BAD_TOKEN);
	assert(alioth_dsu_parse_vol("dsu_vol=0,9758048256,9758048256,5261754368,", &os, &cx) == ALIOTH_DSU_ROOT_BAD_TOKEN);
	assert(alioth_dsu_parse_vol("dsu_vol=4096,9758048256,9762041856,5261754368", &os, &cx) == ALIOTH_DSU_ROOT_BAD_TOKEN);
	assert(alioth_dsu_parse_vol("dsu_vol=0,100,4096,4096", &os, &cx) == ALIOTH_DSU_ROOT_UNALIGNED);
	assert(alioth_dsu_parse_vol("dsu_vol=0,4096,0,4096", &os, &cx) == ALIOTH_DSU_ROOT_GAP);

	snprintf(line, sizeof(line), "dsu_vol=0,4096,%llu,4096",
	    (unsigned long long)(4096u + (uint64_t)ALIOTH_DSU_PAD_MAX + 4096u));
	assert(alioth_dsu_parse_vol(line, &os, &cx) == ALIOTH_DSU_ROOT_GAP);
	assert(alioth_dsu_parse_vol(NULL, &os, &cx) == ALIOTH_DSU_ROOT_INVALID_ARGUMENT);
}

static void
test_names(void)
{
	assert(strcmp(ALIOTH_DSU_OS_NAME, "ios_os") == 0);
	assert(strcmp(ALIOTH_DSU_CX_NAME, "ios_cryptex") == 0);
	assert(strcmp(ALIOTH_DSU_ROOTDEV, "ufs_ios_os") == 0);
	assert(alioth_dsu_want_darwin_alias(0) == 1);
	assert(alioth_dsu_want_darwin_alias(1) == 0);
}

int
main(void)
{
	test_parse();
	test_names();
	puts("alioth DSU root test passed");
	return 0;
}

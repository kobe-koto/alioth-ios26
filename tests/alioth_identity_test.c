#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_identity.h"

struct plant {
	char target_type[8];
	char target_sub[8];
	char compatible[32];
	char model[16];
	char platform[8];
	uint32_t chip;
	uint32_t board;
	int missing;
	unsigned too_small;
};

static int
get_prop(void *ctx, const char *node, const char *name, void **val, unsigned *len)
{
	struct plant *p = ctx;

	if (p->missing) {
		return -1;
	}
	if (strcmp(node, "device-tree") == 0 && strcmp(name, "target-type") == 0) {
		*val = p->target_type;
		*len = p->too_small ? 1u : (unsigned)sizeof(p->target_type);
		return 0;
	}
	if (strcmp(node, "device-tree") == 0 && strcmp(name, "target-sub-type") == 0) {
		*val = p->target_sub;
		*len = (unsigned)sizeof(p->target_sub);
		return 0;
	}
	if (strcmp(node, "device-tree") == 0 && strcmp(name, "compatible") == 0) {
		*val = p->compatible;
		*len = (unsigned)sizeof(p->compatible);
		return 0;
	}
	if (strcmp(node, "device-tree") == 0 && strcmp(name, "model") == 0) {
		*val = p->model;
		*len = (unsigned)sizeof(p->model);
		return 0;
	}
	if (strcmp(node, "device-tree") == 0 && strcmp(name, "platform-name") == 0) {
		*val = p->platform;
		*len = (unsigned)sizeof(p->platform);
		return 0;
	}
	if (strcmp(node, "/chosen") == 0 && strcmp(name, "chip-id") == 0) {
		*val = &p->chip;
		*len = (unsigned)sizeof(p->chip);
		return 0;
	}
	if (strcmp(node, "/chosen") == 0 && strcmp(name, "board-id") == 0) {
		*val = &p->board;
		*len = (unsigned)sizeof(p->board);
		return 0;
	}
	return -1;
}

static void
test_apply(void)
{
	struct plant p;
	const struct alioth_identity_prop *props;
	unsigned n;

	memset(&p, 0, sizeof(p));
	memcpy(p.target_type, "XXXX", 4);
	memcpy(p.target_sub, "YYYYYY", 6);
	memcpy(p.model, "old-model", 9);
	memcpy(p.platform, "oldpl", 5);
	p.chip = 0x1111;
	p.board = 0x22;
	assert(alioth_identity_props(&props, &n) == ALIOTH_IDENTITY_OK);
	assert(n == 7);
	assert(alioth_identity_apply(&p, get_prop) == ALIOTH_IDENTITY_OK);
	assert(memcmp(p.target_type, "V57", 4) == 0);
	assert(memcmp(p.target_sub, "V57AP", 6) == 0);
	assert(memcmp(p.model, "iPhone18,3", 11) == 0);
	assert(memcmp(p.platform, "t8150", 6) == 0);
	assert(p.chip == 0x8150u);
	assert(p.board == 0x08u);
	assert(memcmp(p.compatible, "V57AP\0iPhone18,3\0AppleARM", 25) == 0);
}

static void
test_fail_closed(void)
{
	struct plant p;

	memset(&p, 0, sizeof(p));
	p.missing = 1;
	assert(alioth_identity_apply(&p, get_prop) == ALIOTH_IDENTITY_MISSING);
	p.missing = 0;
	p.too_small = 1;
	assert(alioth_identity_apply(&p, get_prop) == ALIOTH_IDENTITY_TOO_SMALL);
	assert(alioth_identity_apply(NULL, NULL) == ALIOTH_IDENTITY_INVALID_ARGUMENT);
}

static void
test_fb(void)
{
	char a[64] = "keep fbwidth=0 fbheight=0 pac_patch=15";
	char b[32] = "fbwidth=1125 fbheight=2436";
	char c[32] = "fbwidth=640 fbheight=480";
	char tight[sizeof("fbwidth=0 fbheight=0")] = "fbwidth=0 fbheight=0";

	assert(alioth_identity_set_fb(a, sizeof(a)) == ALIOTH_IDENTITY_OK);
	assert(strcmp(a, "keep fbwidth=1125 fbheight=2436 pac_patch=15") == 0);
	assert(alioth_identity_set_fb(b, sizeof(b)) == ALIOTH_IDENTITY_OK);
	assert(alioth_identity_set_fb(c, sizeof(c)) == ALIOTH_IDENTITY_MISMATCH);
	assert(alioth_identity_set_fb(tight, sizeof(tight)) == ALIOTH_IDENTITY_TOO_SMALL);
	assert(alioth_identity_set_fb(NULL, 8) == ALIOTH_IDENTITY_INVALID_ARGUMENT);
}

int
main(void)
{
	test_apply();
	test_fail_closed();
	test_fb();
	puts("alioth identity test passed");
	return 0;
}

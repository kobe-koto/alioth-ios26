#ifndef ALIOTH_IDENTITY_H
#define ALIOTH_IDENTITY_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/*
 * Locked Phase 1 identity. These values are the only ones an Alioth kernel
 * may present. They are not a live DT read. Nothing here maps memory or
 * touches the phone.
 *
 *   V57 / V57AP / iPhone18,3
 *   chip-id 0x8150, board-id 0x08, platform-name t8150
 *   framebuffer 1125 x 2436
 *
 * Properties that are missing or too small fail closed. The helper does not
 * create keys, and it does not write MG6K4 / A3258 / iPhone17 extras from
 * the lmi template.
 *
 * Not an XNU driver. Not in bsd/conf/files. Do not call it at boot until a
 * PE_init_platform wrapper in the applied xnu-12377 tree uses it.
 */

#define ALIOTH_IDENTITY_TARGET_TYPE "V57"
#define ALIOTH_IDENTITY_TARGET_SUB  "V57AP"
#define ALIOTH_IDENTITY_MODEL       "iPhone18,3"
#define ALIOTH_IDENTITY_PLATFORM    "t8150"
#define ALIOTH_IDENTITY_CHIP_ID     0x8150u
#define ALIOTH_IDENTITY_BOARD_ID    0x08u
#define ALIOTH_IDENTITY_FB_WIDTH    1125u
#define ALIOTH_IDENTITY_FB_HEIGHT   2436u

enum alioth_identity_result {
	ALIOTH_IDENTITY_OK = 0,
	ALIOTH_IDENTITY_INVALID_ARGUMENT,
	ALIOTH_IDENTITY_MISSING,
	ALIOTH_IDENTITY_TOO_SMALL,
	ALIOTH_IDENTITY_MISMATCH
};

struct alioth_identity_prop {
	const char *node;
	const char *name;
	const void *bytes;
	unsigned len;
};

/* 0 if the property exists. *val and *len are the live buffer. */
typedef int (*alioth_identity_get_fn)(void *ctx, const char *node, const char *name,
    void **val, unsigned *len);

static inline int
alioth_identity_props(const struct alioth_identity_prop **out, unsigned *n)
{
	static const char compat[] = "V57AP\0iPhone18,3\0AppleARM";
	static const uint32_t chip = ALIOTH_IDENTITY_CHIP_ID;
	static const uint32_t board = ALIOTH_IDENTITY_BOARD_ID;
	static const struct alioth_identity_prop props[] = {
		{ "device-tree", "target-type", ALIOTH_IDENTITY_TARGET_TYPE, 4 },
		{ "device-tree", "target-sub-type", ALIOTH_IDENTITY_TARGET_SUB, 6 },
		{ "device-tree", "compatible", compat, sizeof(compat) },
		{ "device-tree", "model", ALIOTH_IDENTITY_MODEL, 11 },
		{ "device-tree", "platform-name", ALIOTH_IDENTITY_PLATFORM, 6 },
		{ "/chosen", "chip-id", &chip, sizeof(chip) },
		{ "/chosen", "board-id", &board, sizeof(board) },
	};

	if (out == NULL || n == NULL) {
		return ALIOTH_IDENTITY_INVALID_ARGUMENT;
	}
	*out = props;
	*n = (unsigned)(sizeof(props) / sizeof(props[0]));
	return ALIOTH_IDENTITY_OK;
}

static inline int
alioth_identity_apply(void *ctx, alioth_identity_get_fn get)
{
	const struct alioth_identity_prop *props;
	unsigned n, i;

	if (get == NULL || alioth_identity_props(&props, &n) != ALIOTH_IDENTITY_OK) {
		return ALIOTH_IDENTITY_INVALID_ARGUMENT;
	}
	for (i = 0; i < n; i++) {
		void *dst = NULL;
		unsigned len = 0;

		if (get(ctx, props[i].node, props[i].name, &dst, &len) != 0 || dst == NULL) {
			return ALIOTH_IDENTITY_MISSING;
		}
		if (len < props[i].len) {
			return ALIOTH_IDENTITY_TOO_SMALL;
		}
		memset(dst, 0, len);
		memcpy(dst, props[i].bytes, props[i].len);
	}
	return ALIOTH_IDENTITY_OK;
}

/*
 * Rewrite the first fbwidth=0 fbheight=0 to the locked size. Already-correct
 * values succeed. Any other pair, a second pair, or a buffer that cannot
 * hold the longer text fails closed.
 */
static inline int
alioth_identity_set_fb(char *line, size_t cap)
{
	static const char zeros[] = "fbwidth=0 fbheight=0";
	static const char want[] = "fbwidth=1125 fbheight=2436";
	const size_t zlen = sizeof(zeros) - 1;
	const size_t wlen = sizeof(want) - 1;
	char *p;
	size_t used, tail, need;

	if (line == NULL || cap == 0) {
		return ALIOTH_IDENTITY_INVALID_ARGUMENT;
	}
	used = strlen(line);
	if (used >= cap) {
		return ALIOTH_IDENTITY_INVALID_ARGUMENT;
	}
	if (strstr(line, want) != NULL && strstr(line, zeros) == NULL) {
		return ALIOTH_IDENTITY_OK;
	}
	p = strstr(line, zeros);
	if (p == NULL) {
		return ALIOTH_IDENTITY_MISMATCH;
	}
	if (strstr(p + zlen, "fbwidth=") != NULL || strstr(p + zlen, "fbheight=") != NULL) {
		return ALIOTH_IDENTITY_MISMATCH;
	}
	tail = used - (size_t)(p - line) - zlen;
	need = (size_t)(p - line) + wlen + tail + 1;
	if (need > cap) {
		return ALIOTH_IDENTITY_TOO_SMALL;
	}
	memmove(p + wlen, p + zlen, tail + 1);
	memcpy(p, want, wlen);
	return ALIOTH_IDENTITY_OK;
}

#endif

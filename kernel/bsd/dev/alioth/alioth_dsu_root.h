#ifndef ALIOTH_DSU_ROOT_H
#define ALIOTH_DSU_ROOT_H

#include <stddef.h>
#include <stdint.h>

#include "alioth_dsu_volumes.h"

/*
 * How a kernel names the two DSU slices the loader publishes.
 *
 * redwood_ufs.c (in the applied xnu-12377 tree, not an xnu-8796 import)
 * creates /dev/ufs_NAME for every loader partition that is not a whole
 * unit. The loader publishes ios_os and ios_cryptex as BLOCK_PART_VIRTUAL.
 * When the name darwin is free, the loader also aliases ios_os as darwin
 * so disk1s1 points at the OS container. That alias is not a GPT partition
 * and is never a write target.
 *
 * rootdev is ufs_ios_os, not ufs_darwin: the lmi script's rootdev=ufs_darwin
 * expected a GPT darwin layout, which this port must not create.
 *
 * Nothing here touches the phone.
 */

#define ALIOTH_DSU_OS_NAME     "ios_os"
#define ALIOTH_DSU_CX_NAME     "ios_cryptex"
#define ALIOTH_DSU_DARWIN_NAME "darwin"
#define ALIOTH_DSU_ROOTDEV     "ufs_ios_os"

enum alioth_dsu_root_result {
	ALIOTH_DSU_ROOT_OK = 0,
	ALIOTH_DSU_ROOT_INVALID_ARGUMENT,
	ALIOTH_DSU_ROOT_BAD_TOKEN,
	ALIOTH_DSU_ROOT_OVERFLOW,
	ALIOTH_DSU_ROOT_UNALIGNED,
	ALIOTH_DSU_ROOT_GAP
};

static inline int
alioth_dsu_parse_u64(const char **pp, const char *end, uint64_t *out)
{
	const char *p;
	uint64_t v = 0;
	int digits = 0;

	if (pp == NULL || *pp == NULL || end == NULL || out == NULL) {
		return ALIOTH_DSU_ROOT_INVALID_ARGUMENT;
	}
	p = *pp;
	while (p < end && *p >= '0' && *p <= '9') {
		uint64_t d = (uint64_t)(*p - '0');

		if (v > (UINT64_MAX - d) / 10u) {
			return ALIOTH_DSU_ROOT_OVERFLOW;
		}
		v = v * 10u + d;
		p++;
		digits++;
	}
	if (digits == 0) {
		return ALIOTH_DSU_ROOT_BAD_TOKEN;
	}
	*pp = p;
	*out = v;
	return ALIOTH_DSU_ROOT_OK;
}

/*
 * Parse "dsu_vol=<os off>,<os bytes>,<cryptex off>,<cryptex bytes>" or the
 * four numbers alone. OS offset must be 0. Sizes must be 4096-aligned and
 * non-zero. The cryptex starts at or after the OS container, with a gap of
 * at most ALIOTH_DSU_PAD_MAX.
 */
static inline int
alioth_dsu_parse_vol(const char *s, struct alioth_dsu_volume *os, struct alioth_dsu_volume *cx)
{
	static const char prefix[] = "dsu_vol=";
	const char *p, *end;
	uint64_t v[4];
	unsigned i;
	int r;

	if (s == NULL || os == NULL || cx == NULL) {
		return ALIOTH_DSU_ROOT_INVALID_ARGUMENT;
	}
	p = s;
	end = s;
	while (*end != '\0' && *end != ' ') {
		end++;
	}
	for (i = 0; prefix[i] != '\0'; i++) {
		if (p + i >= end || p[i] != prefix[i]) {
			break;
		}
	}
	if (prefix[i] == '\0') {
		p += i;
	}
	for (i = 0; i < 4; i++) {
		r = alioth_dsu_parse_u64(&p, end, &v[i]);
		if (r != ALIOTH_DSU_ROOT_OK) {
			return r;
		}
		if (i < 3) {
			if (p >= end || *p != ',') {
				return ALIOTH_DSU_ROOT_BAD_TOKEN;
			}
			p++;
		}
	}
	if (p != end) {
		return ALIOTH_DSU_ROOT_BAD_TOKEN;
	}
	if (v[0] != 0) {
		return ALIOTH_DSU_ROOT_BAD_TOKEN;
	}
	if (v[1] == 0 || v[3] == 0 ||
	    (v[1] % ALIOTH_DSU_BLOCK) != 0 || (v[3] % ALIOTH_DSU_BLOCK) != 0 ||
	    (v[2] % ALIOTH_DSU_BLOCK) != 0) {
		return ALIOTH_DSU_ROOT_UNALIGNED;
	}
	if (v[2] < v[1] || v[2] - v[1] > ALIOTH_DSU_PAD_MAX) {
		return ALIOTH_DSU_ROOT_GAP;
	}
	os->offset = v[0];
	os->bytes = v[1];
	cx->offset = v[2];
	cx->bytes = v[3];
	return ALIOTH_DSU_ROOT_OK;
}

/* 1 if the OS container should also be published as darwin. have_darwin is 1 when that name is already taken. */
static inline int
alioth_dsu_want_darwin_alias(int have_darwin)
{
	return have_darwin ? 0 : 1;
}

#endif

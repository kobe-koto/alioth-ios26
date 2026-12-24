/*
	 * Two plaintext APFS containers inside one system_gsi image.
	 *
	 * The OS container starts at logical byte 0. Its NXSB gives its own size, which is
	 * shorter than the file that holds it. The cryptex is the next NXSB after that
	 * container, within ALIOTH_DSU_PAD_MAX bytes — not at a hardcoded file offset.
	 * Nothing here reads the phone or writes storage.
	 */
	#ifndef ALIOTH_DSU_VOLUMES_H
	#define ALIOTH_DSU_VOLUMES_H

	#include <stddef.h>
	#include <stdint.h>

	#define ALIOTH_DSU_BLOCK   4096u
	#define ALIOTH_DSU_PAD_MAX (64u * 1024u * 1024u)

	struct alioth_dsu_volume {
		uint64_t offset;
		uint64_t bytes;
	};

	/* 0 on success. *sector and *count are userdata 512-byte sectors. */
	typedef int (*alioth_dsu_extent_fn)(void *ctx, unsigned index, uint64_t *sector, uint64_t *count);

	/* Read n bytes at a 4096-byte-aligned logical offset. n is a multiple of 4096. 0 on success. */
	typedef int (*alioth_dsu_read_fn)(void *ctx, uint64_t logical, void *dst, uint64_t n);

	static inline uint32_t
	alioth_load_u32(const uint8_t *p)
	{
		return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
	}

	static inline uint64_t
	alioth_load_u64(const uint8_t *p)
	{
		uint64_t v = 0;
		int i;

		for (i = 7; i >= 0; i--) {
			v = (v << 8) | p[i];
		}
		return v;
	}

	/* A linear extent that can be served as 4096-byte blocks. 0 on success, *nbytes = count * 512. */
	static inline int
	alioth_dsu_extent_ok(uint64_t sector, uint64_t count, uint64_t *nbytes)
	{
		if (count == 0 || count > UINT64_MAX / 512 || (count % 8) != 0 || sector > UINT64_MAX / 512 ||
		    (sector % 8) != 0) {
			return -1;
		}
		*nbytes = count * 512;
		return 0;
	}

	/*
	 * logical is inside this extent (return 1), past it (return 0), or the extent is unusable
	 * (return -1). On 1, *piece is how many of `len` bytes this extent still holds.
	 */
	static inline int
	alioth_dsu_in_extent(uint64_t sector, uint64_t extent_bytes, uint64_t base, uint64_t logical, uint64_t len,
	    uint64_t *userdata_off, uint64_t *piece)
	{
		uint64_t end, off, at, avail;

		if (len == 0 || extent_bytes == 0 || base > UINT64_MAX - extent_bytes) {
			return -1;
		}
		end = base + extent_bytes;
		if (logical >= end) {
			return 0;
		}
		if (logical < base) {
			return -1;
		}
		off = logical - base;
		avail = extent_bytes - off;
		if (avail > len) {
			avail = len;
		}
		if (sector > UINT64_MAX / 512) {
			return -1;
		}
		at = sector * 512;
		if (off > UINT64_MAX - at) {
			return -1;
		}
		*userdata_off = at + off;
		*piece = avail;
		return 1;
	}

	/* Sum of a 4K-aligned extent list. 0 on success. Does not compare the sum with the image. */
	static inline int
	alioth_dsu_extents_sum(alioth_dsu_extent_fn nth, void *ctx, unsigned n, uint64_t *sum)
	{
		uint64_t total = 0;
		unsigned i;

		if (nth == 0 || sum == 0 || n == 0) {
			return -1;
		}
		for (i = 0; i < n; i++) {
			uint64_t sector, count, bytes;

			if (nth(ctx, i, &sector, &count) != 0 || alioth_dsu_extent_ok(sector, count, &bytes) != 0 ||
			    total > UINT64_MAX - bytes) {
				return -1;
			}
			total += bytes;
		}
		*sum = total;
		return 0;
	}

	/* One piece of a logical read. 0 on success. A range past the list, or a bad extent, is -1. */
	static inline int
	alioth_dsu_map(alioth_dsu_extent_fn nth, void *ctx, unsigned n, uint64_t logical, uint64_t len,
	    uint64_t *userdata_off, uint64_t *piece)
	{
		uint64_t base = 0;
		unsigned i;

		if (nth == 0 || userdata_off == 0 || piece == 0 || len == 0 || n == 0) {
			return -1;
		}
		for (i = 0; i < n; i++) {
			uint64_t sector, count, bytes;
			int inside;

			if (nth(ctx, i, &sector, &count) != 0 || alioth_dsu_extent_ok(sector, count, &bytes) != 0 ||
			    base > UINT64_MAX - bytes) {
				return -1;
			}
			inside = alioth_dsu_in_extent(sector, bytes, base, logical, len, userdata_off, piece);
			if (inside != 0) {
				return inside < 0 ? -1 : 0;
			}
			base += bytes;
		}
		return -1;
	}

	/* NXSB at byte 32 of a 4096-byte block, block size exactly 4096, size fits in uint64. */
	static inline int
	alioth_nxsb_container(const uint8_t block[ALIOTH_DSU_BLOCK], uint64_t *bytes)
	{
		uint32_t block_size;
		uint64_t count;

		if (block == 0 || bytes == 0 || block[32] != 'N' || block[33] != 'X' || block[34] != 'S' || block[35] != 'B') {
			return -1;
		}
		block_size = alioth_load_u32(block + 36);
		count = alioth_load_u64(block + 40);
		if (block_size != ALIOTH_DSU_BLOCK || count == 0 || count > UINT64_MAX / ALIOTH_DSU_BLOCK) {
			return -1;
		}
		*bytes = count * ALIOTH_DSU_BLOCK;
		return 0;
	}

	/*
	 * First 4096-byte-aligned position >= from, inside this buffer, whose byte 32 is NXSB.
	 * `logical` is the image offset of buf[0]. Both are 4096-byte aligned. Returns 1 and sets *found.
	 */
	static inline int
	alioth_nxsb_find(const uint8_t *buf, uint64_t logical, uint64_t buflen, uint64_t from, uint64_t *found)
	{
		uint64_t p;

		if (buf == 0 || found == 0 || buflen == 0 || (buflen % ALIOTH_DSU_BLOCK) != 0 ||
		    (logical % ALIOTH_DSU_BLOCK) != 0 || (from % ALIOTH_DSU_BLOCK) != 0 || from < logical ||
		    logical > UINT64_MAX - buflen || from > logical + buflen) {
			return 0;
		}
		for (p = from; p <= logical + buflen - 36; p += ALIOTH_DSU_BLOCK) {
			const uint8_t *magic = buf + (p - logical) + 32;

			if (magic[0] == 'N' && magic[1] == 'X' && magic[2] == 'S' && magic[3] == 'B') {
				*found = p;
				return 1;
			}
			if (p > UINT64_MAX - ALIOTH_DSU_BLOCK) {
				break;
			}
		}
		return 0;
	}

	/*
	 * OS container at logical 0, cryptex in the following ALIOTH_DSU_PAD_MAX bytes.
	 * scratch_bytes is a multiple of 4096 and at least 4096. Does not allocate.
	 * Fails closed: no second header, a header that does not fit, or a read error.
	 */
	static inline int
	alioth_dsu_volumes(alioth_dsu_read_fn read_fn, void *ctx, uint64_t image_bytes, uint8_t *scratch,
	    uint64_t scratch_bytes, struct alioth_dsu_volume *os, struct alioth_dsu_volume *cryptex)
	{
		uint64_t os_bytes, end, at;

		if (read_fn == 0 || scratch == 0 || os == 0 || cryptex == 0 || image_bytes < ALIOTH_DSU_BLOCK ||
		    (image_bytes % ALIOTH_DSU_BLOCK) != 0 || scratch_bytes < ALIOTH_DSU_BLOCK ||
		    (scratch_bytes % ALIOTH_DSU_BLOCK) != 0) {
			return -1;
		}
		if (read_fn(ctx, 0, scratch, ALIOTH_DSU_BLOCK) != 0 || alioth_nxsb_container(scratch, &os_bytes) != 0) {
			return -1;
		}
		if ((os_bytes % ALIOTH_DSU_BLOCK) != 0 || os_bytes > image_bytes || image_bytes - os_bytes < ALIOTH_DSU_BLOCK) {
			return -1;
		}
		end = os_bytes + ALIOTH_DSU_PAD_MAX;
		if (end < os_bytes || end > image_bytes) {
			end = image_bytes;
		}
		at = os_bytes;
		while (at <= end - ALIOTH_DSU_BLOCK) {
			uint64_t n = scratch_bytes;
			uint64_t found;

			if (n > end - at) {
				n = end - at;
			}
			n -= n % ALIOTH_DSU_BLOCK;
			if (n < ALIOTH_DSU_BLOCK || read_fn(ctx, at, scratch, n) != 0) {
				return -1;
			}
			if (alioth_nxsb_find(scratch, at, n, at, &found)) {
				uint64_t cx_bytes;

				if (found < os_bytes || read_fn(ctx, found, scratch, ALIOTH_DSU_BLOCK) != 0 ||
				    alioth_nxsb_container(scratch, &cx_bytes) != 0 || cx_bytes > image_bytes - found) {
					return -1;
				}
				os->offset = 0;
				os->bytes = os_bytes;
				cryptex->offset = found;
				cryptex->bytes = cx_bytes;
				return 0;
			}
			if (at > UINT64_MAX - n) {
				return -1;
			}
			at += n;
		}
		return -1;
	}

	#endif

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../kernel/bsd/dev/alioth/alioth_dsu_volumes.h"

/* Installed 23G90 image layout. These are container facts, not userdata sectors.
 * Both NXSB block counts fill the file: the cryptex starts at the OS container's end. */
#define OS_BLOCKS     0x245a00ULL
#define CX_BLOCKS     0x139a00ULL
#define OS_BYTES      (OS_BLOCKS * 4096ULL)
#define CX_BYTES      (CX_BLOCKS * 4096ULL)
#define CX_OFFSET     OS_BYTES

struct planted {
	uint64_t image_bytes;
	uint64_t at[2];
	uint64_t blocks[2];
	unsigned n;
	int fail_at;
	unsigned reads;
};

struct ext_list {
	uint64_t sector[4];
	uint64_t count[4];
	unsigned n;
};

static void
put_u32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static void
put_u64(uint8_t *p, uint64_t v)
{
	int i;

	for (i = 0; i < 8; i++) {
		p[i] = (uint8_t)(v >> (8 * i));
	}
}

static void
plant_nxsb(uint8_t block[4096], uint64_t blocks, uint32_t block_size)
{
	memset(block, 0, 4096);
	block[32] = 'N';
	block[33] = 'X';
	block[34] = 'S';
	block[35] = 'B';
	put_u32(block + 36, block_size);
	put_u64(block + 40, blocks);
}

static int
planted_read(void *ctx, uint64_t logical, void *dst, uint64_t n)
{
	struct planted *image = ctx;
	uint8_t *out = dst;
	unsigned i;

	assert(n % 4096 == 0);
	assert(logical % 4096 == 0);
	assert(logical <= image->image_bytes && n <= image->image_bytes - logical);
	image->reads++;
	if (image->fail_at >= 0 && image->reads == (unsigned)image->fail_at) {
		return -1;
	}
	memset(out, 0, n);
	for (i = 0; i < image->n; i++) {
		if (image->at[i] >= logical && image->at[i] + 4096 <= logical + n) {
			plant_nxsb(out + (image->at[i] - logical), image->blocks[i], 4096);
		}
	}
	return 0;
}

static int
nth_ext(void *ctx, unsigned index, uint64_t *sector, uint64_t *count)
{
	struct ext_list *list = ctx;

	if (index >= list->n) {
		return -1;
	}
	*sector = list->sector[index];
	*count = list->count[index];
	return 0;
}

static void
test_installed_layout(void)
{
	struct planted image;
	struct alioth_dsu_volume os, cx;
	uint8_t scratch[65536];
	uint64_t bytes = 0;

	memset(&image, 0, sizeof(image));
	image.image_bytes = CX_OFFSET + CX_BYTES;
	image.at[0] = 0;
	image.blocks[0] = OS_BLOCKS;
	image.at[1] = CX_OFFSET;
	image.blocks[1] = CX_BLOCKS;
	image.n = 2;
	image.fail_at = -1;
	assert(CX_OFFSET == OS_BYTES);
	assert(CX_OFFSET - OS_BYTES < ALIOTH_DSU_PAD_MAX);
	assert(alioth_dsu_volumes(planted_read, &image, image.image_bytes, scratch, sizeof(scratch), &os, &cx) == 0);
	assert(os.offset == 0 && os.bytes == OS_BYTES);
	assert(cx.offset == CX_OFFSET && cx.bytes == CX_BYTES);
	assert(alioth_nxsb_container(scratch, &bytes) == 0 && bytes == CX_BYTES);
}

static void
test_padded_gap(void)
{
	struct planted image;
	struct alioth_dsu_volume os, cx;
	uint8_t scratch[65536];
	const uint64_t gap = 1048576;

	memset(&image, 0, sizeof(image));
	image.image_bytes = OS_BYTES + gap + CX_BYTES;
	image.at[0] = 0;
	image.blocks[0] = OS_BLOCKS;
	image.at[1] = OS_BYTES + gap;
	image.blocks[1] = CX_BLOCKS;
	image.n = 2;
	image.fail_at = -1;
	assert(alioth_dsu_volumes(planted_read, &image, image.image_bytes, scratch, sizeof(scratch), &os, &cx) == 0);
	assert(os.bytes == OS_BYTES);
	assert(cx.offset == OS_BYTES + gap && cx.bytes == CX_BYTES);
}

static void
test_reject_missing_and_far_cryptex(void)
{
	struct planted image;
	struct alioth_dsu_volume os, cx;
	uint8_t scratch[4096];

	memset(&image, 0, sizeof(image));
	image.image_bytes = OS_BYTES + ALIOTH_DSU_PAD_MAX + CX_BYTES;
	image.at[0] = 0;
	image.blocks[0] = OS_BLOCKS;
	image.n = 1;
	image.fail_at = -1;
	assert(alioth_dsu_volumes(planted_read, &image, image.image_bytes, scratch, sizeof(scratch), &os, &cx) != 0);

	image.at[1] = OS_BYTES + ALIOTH_DSU_PAD_MAX;
	image.blocks[1] = CX_BLOCKS;
	image.n = 2;
	assert(alioth_dsu_volumes(planted_read, &image, image.image_bytes, scratch, sizeof(scratch), &os, &cx) != 0);
}

static void
test_reject_bad_superblock(void)
{
	uint8_t block[4096];
	uint64_t bytes = 1;
	struct planted image;
	struct alioth_dsu_volume os, cx;
	uint8_t scratch[4096];

	memset(block, 0, sizeof(block));
	assert(alioth_nxsb_container(block, &bytes) != 0 && bytes == 1);
	plant_nxsb(block, OS_BLOCKS, 8192);
	assert(alioth_nxsb_container(block, &bytes) != 0);
	plant_nxsb(block, 0, 4096);
	assert(alioth_nxsb_container(block, &bytes) != 0);
	plant_nxsb(block, UINT64_MAX / 4096 + 1, 4096);
	assert(alioth_nxsb_container(block, &bytes) != 0);

	memset(&image, 0, sizeof(image));
	image.image_bytes = 8192;
	image.fail_at = 1;
	assert(alioth_dsu_volumes(planted_read, &image, image.image_bytes, scratch, sizeof(scratch), &os, &cx) != 0);
	assert(alioth_dsu_volumes(0, 0, 0, 0, 0, 0, 0) != 0);
}

static void
test_extents(void)
{
	struct ext_list list;
	uint64_t sum = 0, at = 0, piece = 0;
	uint64_t nbytes = 99;

	memset(&list, 0, sizeof(list));
	list.n = 2;
	list.sector[0] = 16;
	list.count[0] = 8;                 /* 4096 bytes at userdata byte 8192 */
	list.sector[1] = 48;
	list.count[1] = 16;                /* next 8192 bytes */
	assert(alioth_dsu_extents_sum(nth_ext, &list, list.n, &sum) == 0);
	assert(sum == 12288);
	assert(alioth_dsu_map(nth_ext, &list, list.n, 0, 4096, &at, &piece) == 0);
	assert(at == 8192 && piece == 4096);
	assert(alioth_dsu_map(nth_ext, &list, list.n, 4096, 8192, &at, &piece) == 0);
	assert(at == 24576 && piece == 8192);
	assert(alioth_dsu_map(nth_ext, &list, list.n, 2048, 4096, &at, &piece) == 0);
	assert(at == 10240 && piece == 2048);
	assert(alioth_dsu_map(nth_ext, &list, list.n, 12288, 4096, &at, &piece) != 0);
	assert(alioth_dsu_map(nth_ext, &list, list.n, 0, 0, &at, &piece) != 0);

	list.count[1] = 4;                 /* 2048 bytes: not a 4K extent */
	assert(alioth_dsu_extent_ok(list.sector[1], list.count[1], &nbytes) != 0);
	assert(nbytes == 99);
	assert(alioth_dsu_extents_sum(nth_ext, &list, list.n, &sum) != 0);
	assert(alioth_dsu_extent_ok(UINT64_MAX, 8, &nbytes) != 0);
	assert(alioth_dsu_extent_ok(8, UINT64_MAX, &nbytes) != 0);
	assert(alioth_dsu_in_extent(8, 4096, 0, 4096, 1, &at, &piece) == 0);
	assert(alioth_dsu_in_extent(8, 4096, 0, 0, 0, &at, &piece) != 0);
}

int
main(void)
{
	test_installed_layout();
	test_padded_gap();
	test_reject_missing_and_far_cryptex();
	test_reject_bad_superblock();
	test_extents();
	printf("alioth DSU volume test passed\n");
	return 0;
}

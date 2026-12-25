#!/usr/bin/env python3
"""Point IOFindBSDRoot at the redwood UFS bdev instead of IOMedia.

redwood_ufs publishes /dev/ufs_NAME and disk1s1 aliases, not IOMedia
named ufs_ios_os. setconf currently runs before redwood_ufs_init, so
even a lookup would miss. This transform:

- returns from redwood_ufs_init if it already ran
- adds redwood_ufs_find_root(ufs_*/disk1s1 -> makedev)
- calls redwood_ufs_init before setconf
- makes IOFindBSDRoot return that bdev without waitForService

Does not compile, stub IOExtensiblePaniclog, or boot.
"""
from __future__ import annotations

import argparse
import pathlib
import sys

UFS_FN_MARKER = "redwood_ufs_find_root"
UFS_INIT_OLD = """	vm_offset_t base;

	if (!PE_parse_boot_argn("ufs_shared_pa", &pa, sizeof(pa)) || pa == 0) {
"""
UFS_INIT_NEW = """	vm_offset_t base;

	if (ufs_ready) {
		return;
	}
	if (!PE_parse_boot_argn("ufs_shared_pa", &pa, sizeof(pa)) || pa == 0) {
"""
UFS_FN = r'''
int
redwood_ufs_find_root(const char *name, dev_t *out)
{
	const char *p;
	uint32_t i;
	int minor;

	if (!ufs_ready || name == NULL || out == NULL || ufs_bmajor < 0 || ufs_page == NULL) {
		return 0;
	}
	p = name;
	if (p[0] == '*') {
		p++;
	}
	if (p[0] == '/' && p[1] == 'd' && p[2] == 'e' && p[3] == 'v' && p[4] == '/') {
		p += 5;
	}
	if (strcmp(p, "disk1s1") == 0) {
		minor = ufs_darwin_part;
		if (minor < 0) {
			return 0;
		}
		*out = makedev(ufs_bmajor, minor);
		return 1;
	}
	if (strncmp(p, "ufs_", 4) != 0) {
		return 0;
	}
	p += 4;
	for (i = 0; i < ufs_parts; i++) {
		if (ufs_page->part[i].flags & BLOCK_PART_UNIT) {
			continue;
		}
		if (strcmp((const char *)ufs_page->part[i].name, p) == 0) {
			*out = makedev(ufs_bmajor, (int)i);
			return 1;
		}
	}
	return 0;
}

'''
UFS_FN_ANCHOR = "/* ---- bringing it up ---- */\n"

HDR_OLD = (
    "void redwood_ufs_init(void);           "
    "/* ufs=2 to xnuloader: the phone's storage, read only, through the loader (ufs_shared_pa=) */\n"
)
HDR_NEW = (
    "void redwood_ufs_init(void);           "
    "/* ufs=2 to xnuloader: the phone's storage, read only, through the loader (ufs_shared_pa=) */\n"
    "int redwood_ufs_find_root(const char *name, dev_t *out); "
    "/* ufs_* / disk1s1 -> the loader's bdev; no IOMedia */\n"
)

BSD_OLD = '\t\tbsd_init_kprintf("calling setconf\\n");\n\t\tsetconf();\n'
BSD_NEW = (
    '\t\tbsd_init_kprintf("calling setconf\\n");\n'
    "\t\tredwood_ufs_init();\n"
    "\t\tsetconf();\n"
)
BSD_MARKER = "redwood_ufs_init();\n\t\tsetconf();"

IOKIT_DECL_OLD = "extern int mdevgetrange(int devid, uint64_t *base, uint64_t *size);\n"
IOKIT_DECL_NEW = (
    "extern int mdevgetrange(int devid, uint64_t *base, uint64_t *size);\n"
    "extern int redwood_ufs_find_root(const char *name, dev_t *out);\n"
)
IOKIT_STALL_OLD = (
    "\t// stall here for anyone matching on the IOBSD resource to finish (filesystems)\n"
    "\tmatching = IOService::serviceMatching(gIOResourcesKey);\n"
)
IOKIT_STALL_NEW = (
    "\t{\n"
    "\t\tchar rdUfs[kMaxBootVar];\n"
    "\t\tdev_t ufsdev = 0;\n"
    "\n"
    '\t\trdUfs[0] = 0;\n'
    '\t\tif ((PE_parse_boot_argn("rd", rdUfs, sizeof(rdUfs)) ||\n'
    '\t\t    PE_parse_boot_argn("rootdev", rdUfs, sizeof(rdUfs))) &&\n'
    "\t\t    redwood_ufs_find_root(rdUfs, &ufsdev)) {\n"
    "\t\t\tstrlcpy(rootName, rdUfs, rootNameSize);\n"
    "\t\t\t*root = ufsdev;\n"
    "\t\t\t*oflags = 0;\n"
    '\t\t\tIOLog("BSD root: %s via redwood_ufs\\n", rootName);\n'
    "\t\t\treturn kIOReturnSuccess;\n"
    "\t\t}\n"
    "\t}\n"
    "\t// stall here for anyone matching on the IOBSD resource to finish (filesystems)\n"
    "\tmatching = IOService::serviceMatching(gIOResourcesKey);\n"
)


UFS_REQ_OLD = "\tstatus = ufs_page->answer.status;\n\tif (status != 0) {\n"
UFS_REQ_NEW = (
    "\t{\n"
    "\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\tstatic int once;\n"
    "\t\tif (!once) {\n"
    "\t\t\tonce = 1;\n"
    "\t\t\tloader_checkpoint(83);\n"
    "\t\t}\n"
    "\t}\n"
    "\tstatus = ufs_page->answer.status;\n"
    "\tif (status != 0) {\n"
)

STRAT_OLD = "\tint error;\n\n\tif (!ufs_ready || part >= ufs_parts) {\n"
STRAT_NEW = (
    "\tint error;\n\n"
    "\t{\n"
    "\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\tstatic int once;\n"
    "\t\tif (!once) {\n"
    "\t\t\tonce = 1;\n"
    "\t\t\tloader_checkpoint(82);\n"
    "\t\t}\n"
    "\t}\n"
    "\tif (!ufs_ready || part >= ufs_parts) {\n"
)

APFS_OLD = (
    "apfs_mount_common(mount_t mp, vnode_t devvp, vfs_context_t ctx, "
    "uint32_t container, int volume)\n{\n\tstruct apfs_mount *am;\n"
)
APFS_NEW = (
    "apfs_mount_common(mount_t mp, vnode_t devvp, vfs_context_t ctx, "
    "uint32_t container, int volume)\n{\n"
    "\t{\n"
    "\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\tloader_checkpoint(81);\n"
    "\t}\n"
    "\tstruct apfs_mount *am;\n"
)


UFS_WAIT_OLD = """	__asm__ volatile (\"dmb sy\" ::: \"memory\");
	ufs_page->ask.request = seq;
	__asm__ volatile (\"dmb sy\" ::: \"memory\");

	started = mach_absolute_time();
	while (ufs_page->answer.answered != seq) {
		/* spin briefly for a quick answer, then sleep a millisecond at a time */
		uint64_t us;

		absolutetime_to_nanoseconds(mach_absolute_time() - started, &us);
		us /= 1000;
		if (us < 2000) {
"""
UFS_WAIT_NEW = """	__asm__ volatile (\"dmb sy\" ::: \"memory\");
	ufs_page->ask.request = seq;
	__asm__ volatile (\"dsb sy\" ::: \"memory\");
	FlushPoC_DcacheRegion((vm_offset_t)(uintptr_t)(void *)&ufs_page->ask, sizeof(ufs_page->ask));

	started = mach_absolute_time();
	while (ufs_page->answer.answered != seq) {
		FlushPoC_DcacheRegion((vm_offset_t)(uintptr_t)(void *)&ufs_page->answer, sizeof(ufs_page->answer));
		/* spin briefly for a quick answer, then sleep a millisecond at a time */
		uint64_t us;

		absolutetime_to_nanoseconds(mach_absolute_time() - started, &us);
		us /= 1000;
		if (us < 2000) {
"""
UFS_SLEEP_OLD = "\t\tIOSleep(1);\n\t\tif (++waited_ms > UFS_TIMEOUT_MS) {\n"
UFS_SLEEP_NEW = (
    "\t\t{\n"
    "\t\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\t\tstatic int slept;\n"
    "\t\t\tif (!slept) {\n"
    "\t\t\t\tslept = 1;\n"
    "\t\t\t\tloader_checkpoint(85);\n"
    "\t\t\t}\n"
    "\t\t}\n"
    "\t\tIOSleep(1);\n"
    "\t\tif (++waited_ms > UFS_TIMEOUT_MS) {\n"
)


def transform_ufs(source: str) -> str:
    if UFS_FN_MARKER not in source or "if (ufs_ready)" not in source:
        if source.count(UFS_FN_ANCHOR) != 1:
            raise SystemExit("redwood_ufs bring-up marker not found once")
        if source.count(UFS_INIT_OLD) != 1:
            raise SystemExit("redwood_ufs_init shared-page probe not found once")
        source = source.replace(UFS_FN_ANCHOR, UFS_FN_ANCHOR + UFS_FN, 1)
        source = source.replace(UFS_INIT_OLD, UFS_INIT_NEW, 1)
    if "FlushPoC_DcacheRegion((vm_offset_t)(uintptr_t)(void *)&ufs_page->ask" not in source:
        if source.count(UFS_WAIT_OLD) != 1:
            raise SystemExit("ufs_request wait loop not found once")
        source = source.replace(UFS_WAIT_OLD, UFS_WAIT_NEW, 1)
    if "loader_checkpoint(85)" not in source:
        if source.count(UFS_SLEEP_OLD) != 1:
            raise SystemExit("ufs_request IOSleep wait not found once")
        source = source.replace(UFS_SLEEP_OLD, UFS_SLEEP_NEW, 1)
    if "loader_checkpoint(83)" not in source:
        if source.count(UFS_REQ_OLD) != 1:
            raise SystemExit("ufs_request status check not found once")
        source = source.replace(UFS_REQ_OLD, UFS_REQ_NEW, 1)
    if "ml_io_map_unmappable((vm_offset_t)(pa & ~(UFS_PAGE - 1))" in source and "VM_WIMG_WCOMB" in source:
        if source.count("VM_WIMG_WCOMB") != 1:
            raise SystemExit("ufs shared-page WCOMB not found once")
        source = source.replace("VM_WIMG_WCOMB", "VM_WIMG_DEFAULT", 1)
    return source


def transform_strategy(source: str) -> str:
    if "loader_checkpoint(82)" in source:
        return source
    if source.count(STRAT_OLD) != 1:
        raise SystemExit("ufs_strategy not found once")
    return source.replace(STRAT_OLD, STRAT_NEW, 1)


def transform_apfs(source: str) -> str:
    if "loader_checkpoint(81)" in source:
        return source
    if source.count(APFS_OLD) != 1:
        raise SystemExit("apfs_mount_common not found once")
    return source.replace(APFS_OLD, APFS_NEW, 1)


def transform_header(source: str) -> str:
    if UFS_FN_MARKER in source:
        return source
    if source.count(HDR_OLD) != 1:
        raise SystemExit("redwood_ufs_init prototype not found once")
    return source.replace(HDR_OLD, HDR_NEW, 1)


SECURE_OLD = "\tIOSecureBSDRoot(rootdevice);\n"
SECURE_NEW = "\t/* alioth: skip IOSecureBSDRoot; no SecureRootName on this PE */\n"
AUTH_OLD = (
    "\t\t\tint autherr = VNOP_IOCTL(rootvnode, FSIOC_KERNEL_ROOTAUTH, NULL, 0, vfs_context_kernel());\n"
    "\t\t\tif (autherr) {\n"
    '\t\t\t\tpanic("rootvp not authenticated after mounting");\n'
    "\t\t\t}\n"
)
AUTH_NEW = (
    "\t\t\tint autherr = VNOP_IOCTL(rootvnode, FSIOC_KERNEL_ROOTAUTH, NULL, 0, vfs_context_kernel());\n"
    "\t\t\tif (autherr) {\n"
    '\t\t\t\tprintf("alioth: rootauth %d, continuing\\n", autherr);\n'
    "\t\t\t}\n"
    "\t\t\t{\n"
    "\t\t\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\t\t\tloader_checkpoint(89);\n"
    "\t\t\t}\n"
)

AUDIO_OLD = "\t\tredwood_audio_init();           /* /dev/redwood-audio */\n"
AUDIO_NEW = (
    "\t\t/* alioth: skip redwood_audio_init; annibale iris/SMMU/PCIe are not this SoC */\n"
    "\t\t{\n"
    "\t\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\t\tloader_checkpoint(95);\n"
    "\t\t}\n"
)


def transform_bsd_init(source: str) -> str:
    if BSD_MARKER not in source:
        if source.count(BSD_OLD) != 1:
            raise SystemExit("setconf call not found once")
        source = source.replace(BSD_OLD, BSD_NEW, 1)
    if "skip IOSecureBSDRoot" not in source:
        if source.count(SECURE_OLD) != 1:
            raise SystemExit("IOSecureBSDRoot call not found once")
        source = source.replace(SECURE_OLD, SECURE_NEW, 1)
    if "alioth: rootauth" not in source:
        if source.count(AUTH_OLD) != 1:
            raise SystemExit("rootauth panic not found once")
        source = source.replace(AUTH_OLD, AUTH_NEW, 1)
    if "skip redwood_audio_init" not in source:
        if source.count(AUDIO_OLD) != 1:
            raise SystemExit("redwood_audio_init call not found once")
        source = source.replace(AUDIO_OLD, AUDIO_NEW, 1)
    return source


def transform_iokit(source: str) -> str:
    if UFS_FN_MARKER in source and "via redwood_ufs" in source:
        return source
    if source.count(IOKIT_DECL_OLD) != 1:
        raise SystemExit("mdevgetrange prototype not found once")
    if source.count(IOKIT_STALL_OLD) != 1:
        raise SystemExit("IOBSD stall not found once")
    source = source.replace(IOKIT_DECL_OLD, IOKIT_DECL_NEW, 1)
    return source.replace(IOKIT_STALL_OLD, IOKIT_STALL_NEW, 1)


def transform(path: pathlib.Path, source: str) -> str:
    name = path.name
    if name == "redwood_ufs.c":
        return transform_ufs(source)
    if name == "redwood_ufs_rw.inc":
        return transform_strategy(source)
    if name == "apfs_vfsops.c":
        return transform_apfs(source)
    if name == "redwood_input.h":
        return transform_header(source)
    if name == "bsd_init.c":
        return transform_bsd_init(source)
    if name == "IOKitBSDInit.cpp":
        return transform_iokit(source)
    raise SystemExit(f"unknown file {name}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path)
    parser.add_argument("--in-place", action="store_true")
    args = parser.parse_args()
    out = transform(args.path, args.path.read_text())
    dest = args.path if args.in_place else args.output
    if dest is None:
        sys.stdout.write(out)
        return 0
    dest.write_text(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

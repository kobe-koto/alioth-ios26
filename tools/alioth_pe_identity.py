#!/usr/bin/env python3
"""Insert the locked Alioth identity apply into pexpert/arm/pe_init.c.

This is a source transform for the applied xnu-12377 tree. It does not
compile the kernel, stub IOExtensiblePaniclog, or boot anything. It does
not write MG6K4 / A3258 / iPhone17 extras. Run it on a copy of pe_init.c.
"""
from __future__ import annotations

import argparse
import pathlib
import sys

MARKER = "alioth_identity_apply("
DT_INIT = "\t\tSecureDTInit(PE_state.deviceTreeHead, PE_state.deviceTreeSize);\n\t\tpe_identify_machine(boot_args_ptr);"
DT_INIT_PATCHED = (
    "\t\tSecureDTInit(PE_state.deviceTreeHead, PE_state.deviceTreeSize);\n"
    "\t\t(void)alioth_identity_apply(NULL, alioth_identity_dt_get);\n"
    "\t\tpe_identify_machine(boot_args_ptr);"
)
HELPER = r'''
#include "alioth_identity.h"

static int
alioth_identity_dt_get(void *ctx, const char *node, const char *name, void **val, unsigned *len)
{
	DTEntry entry;
	void const *prop = NULL;
	unsigned int size = 0;

	(void)ctx;
	if (node == NULL || name == NULL || val == NULL || len == NULL) {
		return -1;
	}
	if (strcmp(node, "device-tree") == 0) {
		if (kSuccess != SecureDTFindEntry("name", "device-tree", &entry)) {
			return -1;
		}
	} else if (kSuccess != SecureDTLookupEntry(NULL, node, &entry)) {
		return -1;
	}
	if (kSuccess != SecureDTGetProperty(entry, name, &prop, &size) || prop == NULL) {
		return -1;
	}
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wcast-qual"
	*val = (void *)prop;
#pragma clang diagnostic pop
	*len = size;
	return 0;
}

'''

PE_FN = "void\nPE_init_platform(boolean_t vm_initialized, void *args)"


def transform(source: str) -> str:
    if MARKER in source:
        return source
    if source.count(PE_FN) != 1:
        raise SystemExit("PE_init_platform not found once")
    if source.count(DT_INIT) != 1:
        raise SystemExit("SecureDTInit/pe_identify_machine pair not found once")
    source = source.replace(PE_FN, HELPER + PE_FN, 1)
    source = source.replace(DT_INIT, DT_INIT_PATCHED, 1)
    return source


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pe_init", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path)
    parser.add_argument("--in-place", action="store_true")
    parser.add_argument(
        "--header",
        type=pathlib.Path,
        help="Copy alioth_identity.h next to the output pe_init.c as alioth_identity.h",
    )
    args = parser.parse_args()
    text = args.pe_init.read_text()
    out = transform(text)
    dest = args.pe_init if args.in_place else args.output
    if dest is None:
        sys.stdout.write(out)
        return 0
    dest.write_text(out)
    if args.header is not None:
        header_dest = dest.parent / "alioth_identity.h"
        header_dest.write_text(args.header.read_text())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

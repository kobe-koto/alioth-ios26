#!/usr/bin/env python3
"""Make the k60pro redwood legacy-driver guard treat Alioth as Alioth.

Alioth's GIC relative pair is the same as that tree's redwood detect, so
platform_blocks_legacy_drivers() would otherwise take redwood Adreno/Goodix.
This insert returns true (block) when /chosen chip-id is 0x8150 or /arm-io
alioth=1. It does not compile or boot a kernel.
"""
from __future__ import annotations

import argparse
import pathlib
import sys

MARKER = "platform_is_alioth("
HELPER = r'''
/* Alioth (SM8250-AC): GIC relative regs collide with redwood. Discriminate
 * with the loader's chip-id 0x8150 or /arm-io alioth=1. */
static bool
platform_is_alioth(void)
{
	DTEntry entry;
	const void *property;
	unsigned int size;
	uint32_t chip = 0, alioth = 0;

	if (SecureDTLookupEntry(NULL, "/chosen", &entry) == kSuccess &&
	    SecureDTGetProperty(entry, "chip-id", &property, &size) == kSuccess &&
	    size >= sizeof(uint32_t) && property != NULL) {
		chip = *(const uint32_t *)property;
	}
	if (SecureDTLookupEntry(NULL, "/arm-io", &entry) == kSuccess &&
	    SecureDTGetProperty(entry, "alioth", &property, &size) == kSuccess &&
	    size >= sizeof(uint32_t) && property != NULL) {
		alioth = *(const uint32_t *)property;
	}
	return chip == 0x8150u || alioth == 1u;
}

'''

OLD_RETURN = """\tbool redwood = base == 0x00400000 && reg[0] == 0x17600000 && reg[2] == 0x17660000;
	bool qemu = base == 0x08000000 && reg[0] == 0 && reg[2] == 0xa0000;
	return !redwood && !qemu;
"""

NEW_RETURN = """\tbool redwood = base == 0x00400000 && reg[0] == 0x17600000 && reg[2] == 0x17660000;
	bool qemu = base == 0x08000000 && reg[0] == 0 && reg[2] == 0xa0000;
	if (platform_is_alioth()) {
		return true;
	}
	return !redwood && !qemu;
"""

ANCHOR = "static bool\nplatform_blocks_legacy_drivers(void)\n"


def transform(source: str) -> str:
    if MARKER in source:
        return source
    if source.count(ANCHOR) != 1:
        raise SystemExit("platform_blocks_legacy_drivers not found once")
    if OLD_RETURN not in source:
        raise SystemExit("redwood/qemu return not found")
    source = source.replace(ANCHOR, HELPER + ANCHOR, 1)
    source = source.replace(OLD_RETURN, NEW_RETURN, 1)
    return source


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("redwood_input", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path)
    parser.add_argument("--in-place", action="store_true")
    args = parser.parse_args()
    out = transform(args.redwood_input.read_text())
    dest = args.redwood_input if args.in_place else args.output
    if dest is None:
        sys.stdout.write(out)
        return 0
    dest.write_text(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Do not sit out the 30s IOBSD kext wait for a ufs_ rootdev.

k60pro already shortens that wait for md RAM disks. Alioth's root is
ufs_ios_os from the loader, which also has no filesystem kext.
Does not compile or boot.
"""
from __future__ import annotations

import argparse
import pathlib
import sys

MARKER = "rdEarly[3] == '_'"
OLD = """	if ((PE_parse_boot_argn("rd", rdEarly, sizeof(rdEarly)) || PE_parse_boot_argn("rootdev", rdEarly, sizeof(rdEarly))) &&
	    rdEarly[0] == 'm' && rdEarly[1] == 'd') {
		bsdWait = kSecondScale / 10;
	}
"""
NEW = """	if ((PE_parse_boot_argn("rd", rdEarly, sizeof(rdEarly)) || PE_parse_boot_argn("rootdev", rdEarly, sizeof(rdEarly))) &&
	    ((rdEarly[0] == 'm' && rdEarly[1] == 'd') ||
	     (rdEarly[0] == 'u' && rdEarly[1] == 'f' && rdEarly[2] == 's' && rdEarly[3] == '_'))) {
		bsdWait = kSecondScale / 10;
	}
"""


def transform(source: str) -> str:
    if MARKER in source:
        return source
    if source.count(OLD) != 1:
        raise SystemExit("md IOBSD wait not found once")
    return source.replace(OLD, NEW, 1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path)
    parser.add_argument("--in-place", action="store_true")
    args = parser.parse_args()
    out = transform(args.path.read_text())
    dest = args.path if args.in_place else args.output
    if dest is None:
        sys.stdout.write(out)
        return 0
    dest.write_text(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Re-hash the code pages of an ad-hoc signed thin arm64 Mach-O after an in-place patch.

Every CodeDirectory in the LC_CODE_SIGNATURE blob gets its code-slot hashes recomputed
(SHA-1 or SHA-256, whatever the directory declares). Nothing else changes: the file keeps
its size and layout, and an ad-hoc signature carries no CMS blob that would need redoing.

  alioth_macho_rehash.py FILE            rewrite the hashes that differ
  alioth_macho_rehash.py --check FILE    only report how many differ (exit 1 if any)
"""
import hashlib
import struct
import sys

LC_CODE_SIGNATURE = 0x1D
CSMAGIC_EMBEDDED_SIGNATURE = 0xFADE0CC0
CSMAGIC_CODEDIRECTORY = 0xFADE0C02
HASHES = {1: hashlib.sha1, 2: hashlib.sha256, 3: hashlib.sha256}


def main(argv):
    check = argv[1:2] == ["--check"]
    path = argv[-1]
    data = bytearray(open(path, "rb").read())
    magic, _, _, _, ncmds = struct.unpack_from("<IiiII", data, 0)
    if magic != 0xFEEDFACF:
        sys.exit("not a thin 64-bit Mach-O: %#x" % magic)
    off = 32
    sig = None
    for _ in range(ncmds):
        cmd, size = struct.unpack_from("<II", data, off)
        if cmd == LC_CODE_SIGNATURE:
            sig = struct.unpack_from("<II", data, off + 8)
        off += size
    if not sig:
        sys.exit("no LC_CODE_SIGNATURE")
    base = sig[0]
    smagic, _, count = struct.unpack_from(">III", data, base)
    if smagic != CSMAGIC_EMBEDDED_SIGNATURE:
        sys.exit("signature superblob magic %#x" % smagic)
    changed = 0
    for i in range(count):
        _, boff = struct.unpack_from(">II", data, base + 12 + 8 * i)
        cd = base + boff
        if struct.unpack_from(">I", data, cd)[0] != CSMAGIC_CODEDIRECTORY:
            continue
        (_, _, _, flags, hash_off, _, _, ncode, code_limit, hsize, htype, _, pshift) = \
            struct.unpack_from(">IIIIIIIIIBBBB", data, cd)
        page = 1 << pshift
        algo = HASHES[htype]
        for slot in range(ncode):
            lo = slot * page
            hi = min(lo + page, code_limit)
            want = algo(bytes(data[lo:hi])).digest()[:hsize]
            at = cd + hash_off + slot * hsize
            if data[at:at + hsize] != want:
                changed += 1
                print("cd type %d slot %d (file %#x-%#x) re-hashed" % (htype, slot, lo, hi))
                data[at:at + hsize] = want
    if check:
        print("%d slot(s) out of date" % changed)
        return 1 if changed else 0
    open(path, "wb").write(data)
    print("%d slot(s) rewritten in %s" % (changed, path))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

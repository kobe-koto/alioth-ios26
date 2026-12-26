#!/usr/bin/env python3
"""Keep PIPE_BIND_SHARED off softpipe buffers in the shipped libannibaleair.dylib.

rwa_buffer_create() asks for PIPE_BIND_SHARED once a buffer reaches a page. softpipe reads that
bit as "display target" and asks its winsys for one; the null winsys used under rwa_software=1
answers NULL, so every buffer of 4 KB or more fails -- backboardd's 1125x2436 framebuffer copy
(11239424 bytes) first, and the screen stays black. The star port fixed the same thing (its P24,
then source-level in P26); here the shipped K90 build is patched the P24 way: the

    mov w8,#0x4060 ; mov w9,#0x4060 ; movk w9,#0x10,lsl #16 ; csel w8,w9,w8,hi

sequence keeps w8 = 0x4060 (shader | constant | index buffer) by turning the csel into a nop.
Same length, so nothing moves; the page hashes are then redone by alioth_macho_rehash.py.
"""
import sys

SEQ = bytes.fromhex("080c8852" "090c8852" "0902a072" "2881881a")
NOP = bytes.fromhex("1f2003d5")

path = sys.argv[1]
data = bytearray(open(path, "rb").read())
done = data.count(SEQ[:12] + NOP)
hits = data.count(SEQ)
if hits == 0 and done == 1:
    print("already patched")
    sys.exit(0)
if hits != 1:
    sys.exit("expected the sequence once, found it %d times (%d patched)" % (hits, done))
at = data.find(SEQ) + 12
data[at:at + 4] = NOP
open(path, "wb").write(data)
print("csel at %#x -> nop" % at)

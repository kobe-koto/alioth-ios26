#!/usr/bin/env python3
"""Sample where PAC emulation traps come from (star tree osfmk/arm64/sleh.c).

Every 2^20 emulated PAuth instructions the kernel logs one of them: pc, encoding, the process,
and whether pac_pc_is_patchable() would let the rewrite touch it. Run 11-13 (2026-12-26) showed
the trap rate staying at ~2M/s however many instructions were rewritten (49k, 117k, 440k), so
the hot ones are being missed; this says which.

usage: alioth_pac_sample.py STAR_TREE
"""
import sys
from pathlib import Path

p = Path(sys.argv[1]) / "osfmk/arm64/sleh.c"
s = p.read_text()
if "pac: sample pc" in s:
    sys.exit(0)
old = ("\tpac_emu_hits++;\n"
       "\t/* The semantics for this occurrence are done; make sure it is the last\n")
if s.count(old) != 1:
    sys.exit("sleh.c: pac_emu_hits++ anchor found %d times" % s.count(old))
new = ("\tpac_emu_hits++;\n"
       "\tif (__improbable((pac_emu_hits & 0xfffffu) == 0)) {\n"
       "\t\textern void proc_selfname(char *buf, int size);\n"
       "\t\tchar comm[32], line[160];\n"
       "\n"
       "\t\tproc_selfname(comm, sizeof(comm));\n"
       "\t\tsnprintf(line, sizeof(line), \"\\npac: sample pc 0x%llx instr 0x%08x %s patchable=%d\\n\",\n"
       "\t\t    (unsigned long long)pc, instr, comm, pac_pc_is_patchable(pc) ? 1 : 0);\n"
       "\t\tloader_log_line(line);\n"
       "\t}\n"
       "\t/* The semantics for this occurrence are done; make sure it is the last\n")
p.write_text(s.replace(old, new, 1))
print("pac sampler in", p)

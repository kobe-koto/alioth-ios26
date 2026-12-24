#!/usr/bin/env python3
"""Insert loader_checkpoint 48-52 around machine_startup/kernel_bootstrap.

The overlay kernel returns from arm_init checkpoint 21 and then hangs in
machine_startup → kernel_bootstrap with no further numbered stops. This
transform does not compile, stub IOExtensiblePaniclog, or boot anything.
"""
from __future__ import annotations

import argparse
import pathlib
import sys

MS_MARKER = "loader_checkpoint(48)"
MS_OLD = "\tmachine_conf();\n\n\n\t/*\n\t * Kick off the kernel bootstrap.\n\t */\n\tkernel_bootstrap();\n"
MS_NEW = (
    "\t{\n"
    "\t\textern void loader_checkpoint(uint64_t n);\n"
    "\t\tloader_checkpoint(48);\n"
    "\t\tmachine_conf();\n"
    "\t\tloader_checkpoint(49);\n"
    "\t}\n"
    "\t/*\n"
    "\t * Kick off the kernel bootstrap.\n"
    "\t */\n"
    "\tkernel_bootstrap();\n"
)

KB_MARKER = "loader_checkpoint(50)"
KB_HEAD_OLD = "void\nkernel_bootstrap(void)\n{\n\tkern_return_t   result;\n"
KB_HEAD_NEW = (
    "void\nkernel_bootstrap(void)\n{\n"
    "\textern void loader_checkpoint(uint64_t n);\n"
    "\tkern_return_t   result;\n"
)
KB_PRINTF_OLD = '\tprintf("%s\\n", version); /* log kernel version */\n'
KB_PRINTF_NEW = (
    "\tloader_checkpoint(50);\n"
    '\tprintf("%s\\n", version); /* log kernel version */\n'
    "\tloader_checkpoint(51);\n"
)
KB_VM_OLD = "\tvm_mem_bootstrap();\n"
KB_VM_NEW = "\tvm_mem_bootstrap();\n\tloader_checkpoint(52);\n"


def transform_machine_startup(source: str) -> str:
    if MS_MARKER in source:
        return source
    if source.count(MS_OLD) != 1:
        raise SystemExit("machine_conf/kernel_bootstrap pair not found once")
    return source.replace(MS_OLD, MS_NEW, 1)


def transform_kernel_bootstrap(source: str) -> str:
    if KB_MARKER in source:
        return source
    if source.count(KB_HEAD_OLD) != 1:
        raise SystemExit("kernel_bootstrap head not found once")
    if source.count(KB_PRINTF_OLD) != 1:
        raise SystemExit("kernel version printf not found once")
    if source.count(KB_VM_OLD) != 1:
        raise SystemExit("vm_mem_bootstrap not found once")
    source = source.replace(KB_HEAD_OLD, KB_HEAD_NEW, 1)
    source = source.replace(KB_PRINTF_OLD, KB_PRINTF_NEW, 1)
    source = source.replace(KB_VM_OLD, KB_VM_NEW, 1)
    return source


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=pathlib.Path)
    parser.add_argument("-o", "--output", type=pathlib.Path)
    parser.add_argument("--in-place", action="store_true")
    args = parser.parse_args()
    text = args.path.read_text()
    name = args.path.name
    if name == "machine_routines.c":
        out = transform_machine_startup(text)
    elif name == "startup.c":
        out = transform_kernel_bootstrap(text)
    else:
        raise SystemExit(f"unknown file {name}")
    dest = args.path if args.in_place else args.output
    if dest is None:
        sys.stdout.write(out)
        return 0
    dest.write_text(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

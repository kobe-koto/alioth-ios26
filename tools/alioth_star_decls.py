#!/usr/bin/env python3
"""Add declarations that star's Linux clang let through and Xcode's clang rejects.

Each line goes after the file's first #include. Idempotent. Usage: alioth_star_decls.py STAR_TREE
"""
import pathlib
import sys

WANT = {
    "bsd/kern/kern_cs.c": "extern void IOLog(const char *format, ...);",
    "bsd/kern/kern_minimac.c": "extern void IOLog(const char *format, ...);",
    "bsd/kern/kern_exec.c": "extern void IOLog(const char *format, ...);",
    "bsd/kern/kern_xxx.c": "#include <pexpert/pexpert.h>",
    "bsd/dev/star/star_msgprobe.c": "extern kern_return_t thread_terminate(thread_t);",
}
# a declaration that needs types must follow the includes that define them
AFTER_LAST_INCLUDE = {"bsd/dev/star/star_msgprobe.c"}


def main() -> int:
    src = pathlib.Path(sys.argv[1])
    for rel, line in WANT.items():
        p = src / rel
        lines = p.read_text().split("\n")
        if line in lines:
            continue
        idx = [i for i, l in enumerate(lines) if l.startswith("#include")]
        if not idx:
            sys.exit(f"{rel}: no #include")
        at = idx[-1] if rel in AFTER_LAST_INCLUDE else idx[0]
        lines.insert(at + 1, line)
        p.write_text("\n".join(lines))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

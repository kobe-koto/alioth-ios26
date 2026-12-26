#!/usr/bin/env python3
"""Drop the xnuloader's own "rd=md0" when the payload names its root with "rootdev=".

The loader puts rd=md0 at the front of the boot-args whenever a ramdisk is present. With it,
iOS 26's launchd treats the boot as a restore environment and skips its boot tasks (fips,
usermanagerd's personas, ...). The K90 port boots with rootdev=md0 alone. Edits the boot-args
in place in PE_init_platform, before anything parses them. Usage: alioth_pe_rdmd0.py pe_init.c
"""
import pathlib
import sys

ANCHOR = "\t\tPE_state.bootArgs = boot_args_ptr;\n"
CODE = ANCHOR + (
    "\t\t/* alioth: the loader's rd=md0 makes launchd skip its boot tasks; rootdev= names the root.\n"
    "\t\t * (no string library in this file: plain loops) */\n"
    "\t\t{\n"
    "\t\t\tchar *cl = boot_args_ptr->CommandLine;\n"
    "\t\t\tchar *rd = NULL;\n"
    "\t\t\tint has_rootdev = 0;\n"
    "\t\t\tfor (char *c = cl; *c; c++) {\n"
    "\t\t\t\tif (c != cl && c[-1] != ' ') continue;\n"
    "\t\t\t\tif (rd == NULL && c[0] == 'r' && c[1] == 'd' && c[2] == '=' && c[3] == 'm' && c[4] == 'd' &&\n"
    "\t\t\t\t    c[5] == '0' && c[6] == ' ') rd = c;\n"
    "\t\t\t\tif (c[0] == 'r' && c[1] == 'o' && c[2] == 'o' && c[3] == 't' && c[4] == 'd' && c[5] == 'e' &&\n"
    "\t\t\t\t    c[6] == 'v' && c[7] == '=') has_rootdev = 1;\n"
    "\t\t\t}\n"
    "\t\t\tif (rd != NULL && has_rootdev) {\n"
    "\t\t\t\tchar *d = rd, *s = rd + 7;\n"
    "\t\t\t\twhile ((*d++ = *s++) != 0) {}\n"
    "\t\t\t}\n"
    "\t\t}\n"
)


def main() -> int:
    p = pathlib.Path(sys.argv[1])
    s = p.read_text()
    if "alioth: the loader's rd=md0" in s:
        return 0
    if s.count(ANCHOR) != 1:
        sys.exit("alioth_pe_rdmd0: PE_state.bootArgs anchor not found once")
    p.write_text(s.replace(ANCHOR, CODE, 1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

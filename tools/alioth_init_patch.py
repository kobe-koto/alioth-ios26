#!/usr/bin/env python3
"""Alioth changes to the K90 iOS 26 init (anarhiangoodman/hackios-xnu-userland, userland/src/boot).

  - The App cryptex: Alioth's DSU holds OS + SystemOS cryptex (containers 0 and 1) and nothing
    after them, so AppOS travels in md0 as its second container (md0 = Boot + AppOS): try ",c=1"
    of md0 for App.
  - /private/var: Alioth has no darwin_var partition and none may be made. Without one, fall
    back to ramfs instead of stopping before launchd.
Usage: alioth_init_patch.py USERLAND_SRC_BOOT_DIR
"""
import pathlib
import sys


def sub(text, old, new, what):
    if text.count(old) != 1:
        sys.exit(f"alioth_init_patch: {what} not found once")
    return text.replace(old, new, 1)


def main() -> int:
    d = pathlib.Path(sys.argv[1])
    p = d / "init_mount.inc"
    s = p.read_text()
    if "alioth:" in s:
        return 0
    s = sub(s, '    mount_cryptex("OS", ",c=1", devpath);\n    mount_cryptex("App", ",c=2", devpath);\n',
            '    /* alioth: the OS cryptex is container 1 of the flash device; md0 is Boot + AppOS,\n'
            '     * so App is md0 container 1 and OS must not be looked for in md0 */\n'
            '    {\n'
            '        const char *how = "";\n'
            '        char spec[128];\n'
            '        strcpy(spec, join(devpath, ",c=1", ""));\n'
            '        int e = attach_cryptex("/private/preboot/Cryptexes/OS", spec, &how);\n'
            '        if (e != 0) printf("  the OS cryptex from %s: %s\\n", spec, strerror(errno));\n'
            '        os_cryptex_grafted |= e == 0 && strcmp(how, "grafted") == 0;\n'
            '        check(e == 0, "the OS cryptex from the flash (alioth)");\n'
            '    }\n'
            '    mount_cryptex("App", ",c=1", devpath);\n', "cryptex mounts")
    s = sub(s, '\t\treturn boot_arg("root_apfs") != NULL ? -1 : 0;\n',
            '\t\treturn 0;  /* alioth: no darwin_var partition: /private/var on ramfs */\n',
            "darwin_var absence check")
    p.write_text(s)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

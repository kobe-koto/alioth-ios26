#!/usr/bin/env python3
"""Add an opt-in lsd target to star_msgprobe in a star-ios26-port tree.

The diagnostic remains read-only. lsd is sampled only when the kernel is booted
with star_msgprobe=1 star_msgprobe_lsd=1; ordinary probe boots keep the original
three targets and log volume. Usage: alioth_msgprobe_lsd.py STAR_TREE
"""
from __future__ import annotations

import pathlib
import sys


REL = pathlib.Path("bsd/dev/star/star_msgprobe.c")


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one source anchor, found {count}")
    return text.replace(old, new, 1)


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: alioth_msgprobe_lsd.py STAR_TREE")
    path = pathlib.Path(sys.argv[1]) / REL
    text = path.read_text()

    text = replace_once(
        text,
        " *   star_msgprobe=1      enable (default off)\n *\n",
        " *   star_msgprobe=1      enable (default off)\n"
        " *   star_msgprobe_lsd=1 include lsd in the target list (default off)\n *\n",
        "lsd boot argument documentation",
    )
    text = replace_once(
        text,
        "static int star_tdump_only = 0;",
        "static int star_tdump_only = 0;\nstatic int star_msgprobe_lsd = 0;",
        "lsd probe switch",
    )
    text = replace_once(
        text,
        '\t"launchd",\n};',
        '\t"launchd",\n\t"lsd",\n};',
        "lsd probe target",
    )
    text = replace_once(
        text,
        "\t\tvoid *task;\n\t} found[3];",
        "\t\tvoid *task;\n\t} found[4];",
        "lsd target capacity",
    )
    text = replace_once(
        text,
        "\t\tfor (unsigned i = 0; i < sizeof(star_msgprobe_targets) /\n"
        "\t\t    sizeof(star_msgprobe_targets[0]); i++) {\n",
        "\t\tfor (unsigned i = 0; i < sizeof(star_msgprobe_targets) /\n"
        "\t\t    sizeof(star_msgprobe_targets[0]); i++) {\n"
        "\t\t\tif (i == 3 && !star_msgprobe_lsd) {\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n",
        "lsd target opt-in",
    )
    text = replace_once(
        text,
        "\tuint32_t ask = 0;\n\tthread_t th;",
        "\tuint32_t ask = 0;\n\tuint32_t lsd_ask = 0;\n\tthread_t th;",
        "lsd boot argument storage",
    )
    text = replace_once(
        text,
        "\t(void)PE_parse_boot_argn(\"star_tdump\", &star_tdump_only,\n"
        "\t    sizeof(star_tdump_only));\n",
        "\t(void)PE_parse_boot_argn(\"star_tdump\", &star_tdump_only,\n"
        "\t    sizeof(star_tdump_only));\n"
        "\t(void)PE_parse_boot_argn(\"star_msgprobe_lsd\", &lsd_ask,\n"
        "\t    sizeof(lsd_ask));\n"
        "\tstar_msgprobe_lsd = lsd_ask != 0;\n",
        "lsd boot argument",
    )

    required = (
        '"lsd",',
        "} found[4];",
        "if (i == 3 && !star_msgprobe_lsd)",
        '"star_msgprobe_lsd"',
    )
    missing = [needle for needle in required if needle not in text]
    if missing:
        raise SystemExit(f"{REL}: lsd patch incomplete: {missing}")
    path.write_text(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

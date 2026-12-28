#!/usr/bin/env python3
"""Add opt-in lsd and MobileInstallation-helper-prefix targets.

The diagnostic remains read-only. lsd and the MobileInstallation helper are
sampled only when their respective boot arguments are set; ordinary probe boots
keep the original three targets and log volume. Usage: alioth_msgprobe_lsd.py STAR_TREE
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
        " *   star_msgprobe_lsd=1 include lsd in the target list (default off)\n"
        " *   star_msgprobe_mi=1 include MobileInstallation helper (default off)\n *\n",
        "lsd boot argument documentation",
    )
    text = replace_once(
        text,
        "static int star_tdump_only = 0;",
        "static int star_tdump_only = 0;\nstatic int star_msgprobe_lsd = 0;\nstatic int star_msgprobe_mi = 0;",
        "probe switches",
    )
    text = replace_once(
        text,
        '\t"launchd",\n};',
        '\t"launchd",\n\t"lsd",\n\t"com.apple.Mobil",\n};',
        "lsd and MobileInstallation targets",
    )
    text = replace_once(
        text,
        "\t\tvoid *task;\n\t} found[3];",
        "\t\tvoid *task;\n\t} found[5];",
        "probe target capacity",
    )
    text = replace_once(
        text,
        "\tint nfound = 0;\n\n\t/* Snapshot comm + task under the list lock, do the heavy work after. */",
        "\tint nfound = 0;\n"
        "\tvoid *exec_scan[256];\n"
        "\tint nexec_scan = 0;\n\n"
        "\t/* Snapshot comm + task under the list lock, do the heavy work after. */",
        "exec-image scan storage",
    )
    text = replace_once(
        text,
        "\tLIST_FOREACH(p, &allproc, p_list) {\n",
        "\tLIST_FOREACH(p, &allproc, p_list) {\n"
        "\t\tif (nexec_scan < (int)(sizeof(exec_scan) /\n"
        "\t\t    sizeof(exec_scan[0]))) {\n"
        "\t\t\texec_scan[nexec_scan++] = proc_task(p);\n"
        "\t\t}\n",
        "exec-image task snapshot",
    )
    text = replace_once(
        text,
        "\t\tfor (unsigned i = 0; i < sizeof(star_msgprobe_targets) /\n"
        "\t\t    sizeof(star_msgprobe_targets[0]); i++) {\n",
        "\t\tfor (unsigned i = 0; i < sizeof(star_msgprobe_targets) /\n"
        "\t\t    sizeof(star_msgprobe_targets[0]); i++) {\n"
        "\t\t\tif (i == 3 && !star_msgprobe_lsd) {\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n"
        "\t\t\tif (i == 4 && !star_msgprobe_mi) {\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n",
        "optional target gates",
    )
    text = replace_once(
        text,
        "\t\t\tif (strncmp(p->p_comm, star_msgprobe_targets[i],\n"
        "\t\t\t    MAXCOMLEN) == 0) {\n",
        "\t\t\t/* p_comm may be shorter than MAXCOMLEN even when the\n"
        "\t\t\t * launchd label has a longer suffix; compare the requested\n"
        "\t\t\t * diagnostic prefix only. */\n"
        "\t\t\tif (strncmp(p->p_comm, star_msgprobe_targets[i],\n"
        "\t\t\t    strlen(star_msgprobe_targets[i])) == 0) {\n",
        "target prefix matching",
    )
    text = replace_once(
        text,
        "\tproc_list_unlock();\n\n\tfor (int i = 0; i < nfound; i++) {",
        "\tproc_list_unlock();\n\n"
        "\t/* Some XPC services keep xpcproxy in p_comm after exec. Resolve\n"
        "\t * those snapshots by exec image outside proc_list_lock, then add\n"
        "\t * only the MobileInstallation image to the read-only probe. */\n"
        "\tif (star_msgprobe_mi && nfound < (int)(sizeof(found) /\n"
        "\t    sizeof(found[0]))) {\n"
        "\t\tfor (int j = 0; j < nexec_scan && nfound <\n"
        "\t\t    (int)(sizeof(found) / sizeof(found[0])); j++) {\n"
        "\t\t\tchar exec_image[64];\n"
        "\t\t\tint duplicate = 0;\n"
        "\t\t\texec_image[0] = '\\0';\n"
        "\t\t\tif (exec_scan[j] == NULL) {\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n"
        "\t\t\t(void)annibale_task_exec_image(exec_scan[j], exec_image,\n"
        "\t\t\t    sizeof(exec_image));\n"
        "\t\t\tif (strnstr(exec_image, \"MobileInstallation\",\n"
        "\t\t\t    sizeof(exec_image)) == NULL) {\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n"
        "\t\t\tfor (int k = 0; k < nfound; k++) {\n"
        "\t\t\t\tif (found[k].task == exec_scan[j]) {\n"
        "\t\t\t\t\tduplicate = 1;\n"
        "\t\t\t\t\tbreak;\n"
        "\t\t\t\t}\n"
        "\t\t\t}\n"
        "\t\t\tif (duplicate) {\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n"
        "\t\t\tfound[nfound].comm = star_msgprobe_targets[4];\n"
        "\t\t\tfound[nfound].task = exec_scan[j];\n"
        "\t\t\tIOLog(\"StarMsgProbe: MobileInstallation exec fallback image=%s\",\n"
        "\t\t\t    exec_image);\n"
        "\t\t\tnfound++;\n"
        "\t\t}\n"
        "\t}\n\n\tfor (int i = 0; i < nfound; i++) {",
        "MobileInstallation exec-image fallback",
    )
    text = replace_once(
        text,
        "\tuint32_t ask = 0;\n\tthread_t th;",
        "\tuint32_t ask = 0;\n\tuint32_t lsd_ask = 0;\n\tuint32_t mi_ask = 0;\n\tthread_t th;",
        "target boot argument storage",
    )
    text = replace_once(
        text,
        "\t(void)PE_parse_boot_argn(\"star_tdump\", &star_tdump_only,\n"
        "\t    sizeof(star_tdump_only));\n",
        "\t(void)PE_parse_boot_argn(\"star_tdump\", &star_tdump_only,\n"
        "\t    sizeof(star_tdump_only));\n"
        "\t(void)PE_parse_boot_argn(\"star_msgprobe_lsd\", &lsd_ask,\n"
        "\t    sizeof(lsd_ask));\n"
        "\tstar_msgprobe_lsd = lsd_ask != 0;\n"
        "\t(void)PE_parse_boot_argn(\"star_msgprobe_mi\", &mi_ask,\n"
        "\t    sizeof(mi_ask));\n"
        "\tstar_msgprobe_mi = mi_ask != 0;\n",
        "target boot arguments",
    )

    required = (
        '"lsd",',
        '"com.apple.Mobil",',
        "} found[5];",
        "if (i == 3 && !star_msgprobe_lsd)",
        "if (i == 4 && !star_msgprobe_mi)",
        '"star_msgprobe_lsd"',
        '"star_msgprobe_mi"',
        "MobileInstallation exec fallback image=%s",
    )
    missing = [needle for needle in required if needle not in text]
    if missing:
        raise SystemExit(f"{REL}: lsd patch incomplete: {missing}")
    path.write_text(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Add guarded SpringBoard user-lock owner reporting to the opt-in probe."""
from __future__ import annotations

import pathlib
import sys


BSD_REL = pathlib.Path("bsd/dev/star/star_msgprobe.c")
KERN_REL = pathlib.Path("osfmk/kern/star_msgprobe_k.c")


def replace_once(text: str, old: str, new: str, label: str) -> str:
    if new in text:
        return text
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one source anchor, found {count}")
    return text.replace(old, new, 1)


def insert_before(text: str, anchor: str, new: str, label: str) -> str:
    if new in text:
        return text
    count = text.count(anchor)
    if count != 1:
        raise SystemExit(f"{label}: expected one source anchor, found {count}")
    return text.replace(anchor, new + anchor, 1)


def patch_bsd(path: pathlib.Path) -> None:
    text = path.read_text()
    text = replace_once(
        text,
        " *   star_msgprobe_mi=1 include MobileInstallation helper (default off)\n *\n",
        " *   star_msgprobe_mi=1 include MobileInstallation helper (default off)\n"
        " *\n"
        " *   star_msgprobe_ulock=1 with star_tdump, report SpringBoard wait type\n"
        " *                         and resolve user-lock owner (default off)\n",
        "ulock boot argument documentation",
    )
    text = replace_once(
        text,
        "#define STAR_TH_WAIT 0x01\n",
        "#define STAR_TH_WAIT 0x01\n#define STAR_BLOCK_HINT_USERLOCK 0x0a\n",
        "user-lock block hint constant",
    )
    text = replace_once(
        text,
        "extern int star_msgprobe_thread_diag(void *thread, uint64_t *out);\n",
        "extern int star_msgprobe_thread_diag(void *thread, uint64_t *out);\n"
        "extern int star_msgprobe_ulock_owner(void *thread, uint64_t *out);\n",
        "ulock owner helper declaration",
    )
    text = replace_once(
        text,
        "static int star_tdump_only = 0;\n",
        "static int star_tdump_only = 0;\nstatic int star_msgprobe_ulock = 0;\n",
        "ulock probe switch",
    )
    text = replace_once(
        text,
        "\t\tif (star_tdump_only) {\n\t\t\tcontinue;\n\t\t}\n",
        "\t\tif (star_tdump_only && !star_msgprobe_ulock) {\n\t\t\tcontinue;\n\t\t}\n",
        "tdump-only ulock gate",
    )
    text = replace_once(
        text,
        "\t\t\tuint64_t dg[6];\n",
        "\t\t\tuint64_t dg[8];\n",
        "thread diagnostic result size",
    )
    text = replace_once(
        text,
        "\t\t\tIOLog(\"StarMsgProbe:   T#%d st=%llx we=%llx wr=%lu \"\n"
        "\t\t\t    \"wq=%p zid=%lu susp=%lu\",\n"
        "\t\t\t    t, (unsigned long long)dg[0],\n"
        "\t\t\t    (unsigned long long)dg[1],\n"
        "\t\t\t    (unsigned long)dg[2],\n"
        "\t\t\t    (void *)(unsigned long)dg[3],\n"
        "\t\t\t    (unsigned long)dg[4],\n"
        "\t\t\t    (unsigned long)dg[5]);\n",
        "\t\t\tIOLog(\"StarMsgProbe:   T#%d tid=%llu st=%llx we=%llx wr=%lu \"\n"
        "\t\t\t    \"wq=%p zid=%lu susp=%lu bh=%llu\",\n"
        "\t\t\t    t, (unsigned long long)dg[7],\n"
        "\t\t\t    (unsigned long long)dg[0],\n"
        "\t\t\t    (unsigned long long)dg[1],\n"
        "\t\t\t    (unsigned long)dg[2],\n"
        "\t\t\t    (void *)(unsigned long)dg[3],\n"
        "\t\t\t    (unsigned long)dg[4],\n"
        "\t\t\t    (unsigned long)dg[5],\n"
        "\t\t\t    (unsigned long long)dg[6]);\n",
        "thread diagnostic log format",
    )
    text = replace_once(
        text,
        "\t\t\tif (star_msgprobe_wait_regs(thr[t], regs) != 0) {\n",
        "\t\t\tif (star_tdump_only) {\n"
        "\t\t\t\tif (star_msgprobe_ulock &&\n"
        "\t\t\t\t    dg[6] == STAR_BLOCK_HINT_USERLOCK) {\n"
        "\t\t\t\t\tuint64_t ulock[2] = { 0, 0 };\n"
        "\t\t\t\t\tint ukr = star_msgprobe_ulock_owner(thr[t], ulock);\n"
        "\t\t\t\t\tIOLog(\"StarMsgProbe:     ulock-owner kr=%d waiter=%llu \"\n"
        "\t\t\t\t\t    \"owner=%llu context=%p\",\n"
        "\t\t\t\t\t    ukr, (unsigned long long)dg[7],\n"
        "\t\t\t\t\t    (unsigned long long)ulock[0],\n"
        "\t\t\t\t\t    (void *)(unsigned long)ulock[1]);\n"
        "\t\t\t\t}\n"
        "\t\t\t\tprinted++;\n"
        "\t\t\t\tcontinue;\n"
        "\t\t\t}\n\n"
        "\t\t\tif (star_msgprobe_wait_regs(thr[t], regs) != 0) {\n",
        "tdump-only ulock owner report",
    )
    text = replace_once(
        text,
        "\tuint32_t mi_ask = 0;\n\tthread_t th;\n",
        "\tuint32_t mi_ask = 0;\n\tuint32_t ulock_ask = 0;\n\tthread_t th;\n",
        "ulock boot argument storage",
    )
    text = replace_once(
        text,
        "\tstar_msgprobe_mi = mi_ask != 0;\n",
        "\tstar_msgprobe_mi = mi_ask != 0;\n"
        "\t(void)PE_parse_boot_argn(\"star_msgprobe_ulock\", &ulock_ask,\n"
        "\t    sizeof(ulock_ask));\n"
        "\tstar_msgprobe_ulock = ulock_ask != 0;\n",
        "ulock boot argument parsing",
    )
    path.write_text(text)


def patch_kernel(path: pathlib.Path) -> None:
    text = path.read_text()
    text = replace_once(
        text,
        "#include <kern/thread.h>\n",
        "#include <kern/thread.h>\n#include <kern/kcdata.h>\n",
        "stackshot waitinfo type include",
    )
    text = insert_before(
        text,
        "/*\n * s74: decode the syscall a blocked thread is sitting in.",
        "/*\n"
        " * Resolve a SpringBoard user-lock wait with the same XNU owner resolver\n"
        " * used by stackshot. The block hint and turnstile waitq are checked\n"
        " * while the thread mutex keeps the waiter in its observed wait; the\n"
        " * resolver validates the event's ulock zone before reading its owner.\n"
        " *\n"
        " * out[0] = owner TID (0 for compare-and-wait)\n"
        " * out[1] = user address of the lock/wait object\n"
        " */\n"
        "int\n"
        "star_msgprobe_ulock_owner(void *vth, uint64_t *out)\n"
        "{\n"
        "\tthread_t th = (thread_t)vth;\n"
        "\tthread_waitinfo_t wi = { 0 };\n"
        "\tint ret = -1;\n"
        "\n"
        "\tif (th == NULL || out == NULL) {\n"
        "\t\treturn -1;\n"
        "\t}\n"
        "\tout[0] = 0;\n"
        "\tout[1] = 0;\n"
        "\tthread_mtx_lock(th);\n"
        "\tif (!(th->state & TH_WAIT)) {\n"
        "\t\tret = -1;\n"
        "\t\tgoto out;\n"
        "\t}\n"
        "\tif (th->block_hint != kThreadWaitUserLock) {\n"
        "\t\tret = -2;\n"
        "\t\tgoto out;\n"
        "\t}\n"
        "\tif (th->waitq.wq_q == NULL ||\n"
        "\t    zone_id_for_element(th->waitq.wq_q, sizeof(struct waitq)) !=\n"
        "\t    ZONE_ID_TURNSTILE) {\n"
        "\t\tret = -3;\n"
        "\t\tgoto out;\n"
        "\t}\n"
        "\tif (th->wait_event == 0) {\n"
        "\t\tret = -4;\n"
        "\t\tgoto out;\n"
        "\t}\n"
        "\twi.waiter = thread_tid(th);\n"
        "\tkdp_ulock_find_owner(th->waitq.wq_q, th->wait_event, &wi);\n"
        "\tout[0] = wi.owner;\n"
        "\tout[1] = wi.context;\n"
        "\tret = 0;\n"
        "out:\n"
        "\tthread_mtx_unlock(th);\n"
        "\treturn ret;\n"
        "}\n\n",
        "guarded ulock owner resolver",
    )
    text = replace_once(
        text,
        "\tout[5] = (uint64_t)(int)th->suspend_count;\n\tthread_mtx_unlock(th);\n",
        "\tout[5] = (uint64_t)(int)th->suspend_count;\n"
        "\tout[6] = (uint64_t)th->block_hint;\n"
        "\tout[7] = (uint64_t)thread_tid(th);\n"
        "\tthread_mtx_unlock(th);\n",
        "thread wait type and id snapshot",
    )
    path.write_text(text)


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: alioth_msgprobe_ulock.py STAR_TREE")
    root = pathlib.Path(sys.argv[1])
    patch_bsd(root / BSD_REL)
    patch_kernel(root / KERN_REL)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

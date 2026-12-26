#!/usr/bin/env python3
"""Insert loader_checkpoint 48-59 around machine_startup/kernel_bootstrap.

The overlay kernel returns through vm_mem_bootstrap (52) with a Darwin
banner in the loader log. Later stops bisect console/machine/task init.
This transform does not compile, stub IOExtensiblePaniclog, or boot.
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
    "extern void loader_checkpoint(uint64_t n);\n"
    "void\nkernel_bootstrap(void)\n{\n"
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
KB_MORE = (
    (
        "\tkernel_startup_initialize_upto(STARTUP_SUB_OSLOG);\n",
        "\tkernel_startup_initialize_upto(STARTUP_SUB_OSLOG);\n\tloader_checkpoint(53);\n",
    ),
    (
        "\tconsole_init();\n",
        "\tconsole_init();\n\tloader_checkpoint(54);\n",
    ),
    (
        "\tPMAP_ACTIVATE_KERNEL(boot_cpu_id);\n",
        "\tPMAP_ACTIVATE_KERNEL(boot_cpu_id);\n\tloader_checkpoint(55);\n",
    ),
    (
        "\tmachine_init();\n",
        "\tmachine_init();\n\tloader_checkpoint(56);\n",
    ),
    (
        "\ttask_init();\n",
        "\ttask_init();\n\tloader_checkpoint(57);\n",
    ),
    (
        "\tresult = kernel_thread_create((thread_continue_t)kernel_bootstrap_thread, NULL, MAXPRI_KERNEL, &thread);\n",
        "\tresult = kernel_thread_create((thread_continue_t)kernel_bootstrap_thread, NULL, MAXPRI_KERNEL, &thread);\n"
        "\tloader_checkpoint(58);\n",
    ),
    (
        '\tkernel_bootstrap_log("load_context - done");\n\tload_context(thread);\n',
        '\tkernel_bootstrap_log("load_context - done");\n\tloader_checkpoint(59);\n\tload_context(thread);\n',
    ),
    (
        "static void\nkernel_bootstrap_thread(void)\n{\n\tprocessor_t processor = current_processor();\n",
        "static void\n"
        "alioth_init_continue(void *param, wait_result_t w)\n"
        "{\n"
        "\textern void bsdinit_task(void);\n"
        "\t(void)param;\n"
        "\t(void)w;\n"
        "\tloader_checkpoint(110);\n"
        "\tprintf(\"alioth: init continue\\n\");\n"
        "\tbsdinit_task();\n"
        "\tloader_checkpoint(108);\n"
        "\tfor (;;) {\n"
        "\t\t__asm__ volatile (\"wfi\" ::: \"memory\");\n"
        "\t}\n"
        "}\n"
        "static void\nkernel_bootstrap_thread(void)\n{\n\tprocessor_t processor = current_processor();\n"
        "\tloader_checkpoint(60);\n",
    ),
    (
        "\tidle_thread_create(processor, idle_thread);\n",
        "\tidle_thread_create(processor, idle_thread);\n\tloader_checkpoint(61);\n",
    ),
    (
        "\tsched_startup();\n",
        "\tsched_startup();\n\tloader_checkpoint(62);\n",
    ),
    (
        "\t(void) spllo();         /* Allow interruptions */\n",
        "\t(void) spllo();         /* Allow interruptions */\n\tloader_checkpoint(63);\n",
    ),
    (
        "\tinitialize_screen(NULL, kPEAcquireScreen);\n",
        "\tinitialize_screen(NULL, kPEAcquireScreen);\n\tloader_checkpoint(64);\n",
    ),
    (
        "\tPE_init_iokit();\n",
        "\tPE_init_iokit();\n\tloader_checkpoint(65);\n",
    ),
    (
        "\tbsd_init();\n",
        "\tbsd_init();\n\tloader_checkpoint(66);\n",
    ),
    (
        "\tkdebug_free_early_buf();\n",
        "\tkdebug_free_early_buf();\n\tloader_checkpoint(99);\n",
    ),
    (
        "\tserial_keyboard_init();         /* Start serial keyboard if wanted */\n",
        "\tserial_keyboard_init();         /* Start serial keyboard if wanted */\n\tloader_checkpoint(100);\n",
    ),
    (
        "\tvm_page_init_local_q(machine_info.max_cpus);\n",
        "\tvm_page_init_local_q(1); /* alioth: cpus=1; skip per-CPU page queues */\n\tloader_checkpoint(101);\n",
    ),
    (
        "\tthread_bind(PROCESSOR_NULL);\n",
        "\tthread_bind(PROCESSOR_NULL);\n\tloader_checkpoint(103);\n",
    ),
    (
        "\tresume_cluster_powerdown();\n",
        "\t/* alioth: skip resume_cluster_powerdown; other cores are not up */\n"
        "\tloader_checkpoint(104);\n",
    ),
    (
        "\tvm_pages_array_finalize();\n",
        "\t/* alioth: skip vm_pages_array_finalize; ARM has no delayed pages */\n"
        "\tloader_checkpoint(102);\n",
    ),
    (
        "\tvm_free_delayed_pages();\n",
        "\t/* alioth: skip vm_free_delayed_pages; ml_static_mfree can unmap loader USB */\n"
        "\tloader_checkpoint(106);\n",
    ),
    (
        "\tvm_pageout();\n",
        "\tloader_checkpoint(105);\n"
        "\t/* alioth: open thread_block lets IOKit kill USB; directed handoff to initproc */\n"
        "\t{\n"
        "\t\textern thread_t alioth_init_thread;\n"
        "\t\tthread_t self = current_thread();\n"
        "\t\tthread_t pulled;\n"
        "\t\tspl_t s;\n"
        "\t\tprintf(\"alioth: directed handoff to initproc\\n\");\n"
        "\t\tif (alioth_init_thread == THREAD_NULL) {\n"
        "\t\t\tprintf(\"alioth: init thread missing\\n\");\n"
        "\t\t} else {\n"
        "\t\t\ts = splsched();\n"
        "\t\t\tpulled = thread_run_queue_remove_for_handoff(alioth_init_thread);\n"
        "\t\t\tif (pulled == THREAD_NULL) {\n"
        "\t\t\t\tprintf(\"alioth: init thread not pullable\\n\");\n"
        "\t\t\t\tsplx(s);\n"
        "\t\t\t} else {\n"
        "\t\t\t\tprintf(\"alioth: pulled init thread\\n\");\n"
        "\t\t\t\tpulled->continuation = alioth_init_continue;\n"
        "\t\t\t\tpulled->parameter = NULL;\n"
        "\t\t\t\tloader_checkpoint(112);\n"
        "\t\t\t\tthread_run(self, THREAD_CONTINUE_NULL, NULL, pulled);\n"
        "\t\t\t\tprintf(\"alioth: thread_run returned\\n\");\n"
        "\t\t\t\tsplx(s);\n"
        "\t\t\t}\n"
        "\t\t}\n"
        "\t\tloader_checkpoint(109);\n"
        "\t}\n"
        "\t{\n"
        "\t\tspl_t s = splhigh();\n"
        "\t\t(void)s;\n"
        "\t\tfor (;;) {\n"
        "\t\t\t__asm__ volatile (\"wfi\" ::: \"memory\");\n"
        "\t\t}\n"
        "\t}\n",
    ),
)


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
    for old, new in KB_MORE:
        if source.count(old) != 1:
            raise SystemExit(f"bootstrap anchor not found once: {old.strip()[:48]}")
    source = source.replace(KB_HEAD_OLD, KB_HEAD_NEW, 1)
    source = source.replace(KB_PRINTF_OLD, KB_PRINTF_NEW, 1)
    source = source.replace(KB_VM_OLD, KB_VM_NEW, 1)
    for old, new in KB_MORE:
        source = source.replace(old, new, 1)
    return source


BSD_MARKER = "loader_checkpoint(67)"
BSD_HEAD_OLD = "void\nbsd_init(void)\n{\n"
BSD_HEAD_NEW = (
    "extern void loader_checkpoint(uint64_t n);\n"
    "thread_t alioth_init_thread;\n"
    "void\n"
    "bsd_init(void)\n"
    "{\n"
)
BSD_MORE = (
    (
        "\tthrottle_init();\n",
        "\tloader_checkpoint(67);\n\tthrottle_init();\n\tloader_checkpoint(68);\n",
    ),
    ("\tkauth_init();\n", "\tkauth_init();\n\tloader_checkpoint(69);\n"),
    (
        '\tprocess_name("kernel_task", kernproc);\n',
        '\tprocess_name("kernel_task", kernproc);\n\tloader_checkpoint(70);\n',
    ),
    (
        "\tfdt_init(kernproc);\n",
        "\tfdt_init(kernproc);\n\tloader_checkpoint(72);\n",
    ),
    (
        "\tmac_policy_initbsd();\n",
        "\tmac_policy_initbsd();\n\tloader_checkpoint(73);\n",
    ),
    (
        "\tbsd_bufferinit();\n",
        "\tbsd_bufferinit();\n\tloader_checkpoint(74);\n",
    ),
    (
        "\tvfsinit();\n",
        "\tvfsinit();\n\tloader_checkpoint(75);\n",
    ),
    (
        "\tbsd_autoconf();\n",
        "\tbsd_autoconf();\n\tloader_checkpoint(76);\n",
    ),
    (
        "\tsetconf();\n",
        "\tsetconf();\n\tloader_checkpoint(77);\n",
    ),
    (
        '\tbsd_init_kprintf("vfs_mountroot\\n");\n',
        '\tloader_checkpoint(71);\n\tbsd_init_kprintf("vfs_mountroot\\n");\n',
    ),
    (
        "if (0 == (err = vfs_mountroot())) {\n",
        "if (0 == (err = vfs_mountroot())) {\n\t\t\tloader_checkpoint(78);\n",
    ),
    (
        "\tIOSecureBSDRoot(rootdevice);\n",
        "\tIOSecureBSDRoot(rootdevice);\n\tloader_checkpoint(79);\n",
    ),
    (
        '\tbsd_init_kprintf("calling VFS_ROOT\\n");\n',
        '\tbsd_init_kprintf("calling VFS_ROOT\\n");\n\tloader_checkpoint(80);\n',
    ),
    (
        '\t\tprintf("cannot mount root, errno = %d\\n", err);\n',
        '\t\tloader_checkpoint(84);\n\t\tprintf("cannot mount root, errno = %d\\n", err);\n',
    ),
    (
        '\t}\n\t(void)vnode_ref(init_rootvnode);\n',
        '\t}\n\tloader_checkpoint(87);\n\t(void)vnode_ref(init_rootvnode);\n',
    ),
    (
        '\tset_rootvnode(init_rootvnode);\n',
        '\tset_rootvnode(init_rootvnode);\n\tloader_checkpoint(88);\n',
    ),
    (
        '\timageboot_type_t imageboot_type = imageboot_needed();\n',
        '\tloader_checkpoint(90);\n\timageboot_type_t imageboot_type = imageboot_needed();\n\tloader_checkpoint(91);\n',
    ),
    (
        '\t\tbsd_init_kprintf("calling devfs_kernel_mount\\n");\n',
        '\t\tbsd_init_kprintf("calling devfs_kernel_mount\\n");\n\t\tloader_checkpoint(92);\n',
    ),
    (
        '\t\tredwood_input_init();           /* /dev/redwood-touch */\n',
        '\t\tredwood_input_init();           /* /dev/redwood-touch */\n\t\tloader_checkpoint(93);\n',
    ),
    (
        '\tbsd_init_kprintf("calling bsd_utaskbootstrap\\n");\n',
        '\tbsd_init_kprintf("calling bsd_utaskbootstrap\\n");\n\tloader_checkpoint(94);\n',
    ),
    (
        '\t\tredwood_virtio_blk_init();      /* /dev/rvblk0, a disk image of the host (QEMU) */\n',
        '\t\tredwood_virtio_blk_init();      /* /dev/rvblk0, a disk image of the host (QEMU) */\n'
        '\t\tloader_checkpoint(96);\n',
    ),
    (
        '\t\tredwood_apfs_check_init();\n',
        '\t\tredwood_apfs_check_init();\n\t\tloader_checkpoint(97);\n',
    ),
    (
        '\tsiginit(kernproc);\n',
        '\tsiginit(kernproc);\n\tloader_checkpoint(98);\n',
    ),
    (
        'void\nbsdinit_task(void)\n{\n\tproc_t p = current_proc();\n',
        'void\nbsdinit_task(void)\n{\n\tproc_t p = current_proc();\n'
        '\tprintf("alioth: bsdinit_task\\n");\n'
        '\tloader_checkpoint(107);\n',
    ),
    (
        '\tprocess_name("init", p);\n',
        '\tprocess_name("init", p);\n\tloader_checkpoint(113);\n',
    ),
    (
        '\tux_handler_setup();\n',
        '\tux_handler_setup();\n\tloader_checkpoint(114);\n',
    ),
    (
        '\tvm_init_before_launchd();\n',
        '\tvm_init_before_launchd();\n\tloader_checkpoint(115);\n',
    ),
    (
        '\tload_init_program(p);\n',
        '\tprintf("alioth: load_init_program\\n");\n'
        '\tload_init_program(p);\n\tloader_checkpoint(108);\n',
    ),
    (
        '\ttask_clear_return_wait(task, TCRW_CLEAR_ALL_WAIT);\n',
        '\ttask_clear_return_wait(task, TCRW_CLEAR_ALL_WAIT);\n'
        '\talioth_init_thread = thread;\n',
    ),
)


def transform_bsd_init(source: str) -> str:
    if BSD_MARKER in source:
        return source
    if source.count(BSD_HEAD_OLD) != 1:
        raise SystemExit("bsd_init head not found once")
    for old, new in BSD_MORE:
        if source.count(old) != 1:
            raise SystemExit(f"bsd_init anchor not found once: {old.strip()[:48]}")
    source = source.replace(BSD_HEAD_OLD, BSD_HEAD_NEW, 1)
    for old, new in BSD_MORE:
        source = source.replace(old, new, 1)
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
    elif name == "bsd_init.c":
        out = transform_bsd_init(text)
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

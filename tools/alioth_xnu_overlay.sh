#!/bin/bash
# Overlay Alioth identity and the legacy-driver guard onto an applied
# xnu-12377.121.6 tree. Does not compile, stub IOExtensiblePaniclog, or boot.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:?applied xnu-12377.121.6 tree}
REPO=${2:-}
test -f "$SRC/pexpert/arm/pe_init.c"
test -f "$SRC/bsd/dev/redwood_input.c"
test -f "$SRC/osfmk/arm64/machine_routines.c"
test -f "$SRC/osfmk/kern/startup.c"
test -f "$SRC/bsd/kern/bsd_init.c"
test -f "$SRC/iokit/bsddev/IOKitBSDInit.cpp"
test -f "$SRC/bsd/dev/redwood_ufs.c"
test -f "$SRC/bsd/sys/redwood_input.h"
test -f "$SRC/bsd/dev/redwood_ufs_rw.inc"
test -f "$SRC/bsd/miscfs/apfs/apfs_vfsops.c"
mkdir -p "$SRC/bsd/dev/alioth"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_platform.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_dsu_root.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_dsu_volumes.h" "$SRC/bsd/dev/alioth/"
python3 "$ROOT/tools/alioth_pe_identity.py" --in-place --header "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/pexpert/arm/pe_init.c"
python3 "$ROOT/tools/alioth_block_legacy.py" --in-place "$SRC/bsd/dev/redwood_input.c"
python3 "$ROOT/tools/alioth_bootstrap_cp.py" --in-place "$SRC/osfmk/arm64/machine_routines.c"
python3 "$ROOT/tools/alioth_bootstrap_cp.py" --in-place "$SRC/osfmk/kern/startup.c"
python3 "$ROOT/tools/alioth_bootstrap_cp.py" --in-place "$SRC/bsd/kern/bsd_init.c"
python3 "$ROOT/tools/alioth_ufs_rootwait.py" --in-place "$SRC/iokit/bsddev/IOKitBSDInit.cpp"
python3 "$ROOT/tools/alioth_ufs_findroot.py" --in-place "$SRC/bsd/dev/redwood_ufs.c"
python3 "$ROOT/tools/alioth_ufs_findroot.py" --in-place "$SRC/bsd/sys/redwood_input.h"
python3 "$ROOT/tools/alioth_ufs_findroot.py" --in-place "$SRC/iokit/bsddev/IOKitBSDInit.cpp"
python3 "$ROOT/tools/alioth_ufs_findroot.py" --in-place "$SRC/bsd/kern/bsd_init.c"
python3 "$ROOT/tools/alioth_ufs_findroot.py" --in-place "$SRC/bsd/dev/redwood_ufs_rw.inc"
python3 "$ROOT/tools/alioth_ufs_findroot.py" --in-place "$SRC/bsd/miscfs/apfs/apfs_vfsops.c"
grep -q alioth_identity_apply "$SRC/pexpert/arm/pe_init.c"
grep -q platform_is_alioth "$SRC/bsd/dev/redwood_input.c"
grep -q 'loader_checkpoint(48)' "$SRC/osfmk/arm64/machine_routines.c"
grep -q 'loader_checkpoint(50)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(99)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(100)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(101)' "$SRC/osfmk/kern/startup.c"
grep -q 'vm_page_init_local_q(1)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(102)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(103)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(104)' "$SRC/osfmk/kern/startup.c"
grep -q 'skip resume_cluster_powerdown' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(105)' "$SRC/osfmk/kern/startup.c"
grep -q 'directed handoff to initproc' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(109)' "$SRC/osfmk/kern/startup.c"
grep -q 'thread_run_queue_remove_for_handoff' "$SRC/osfmk/kern/startup.c"
grep -q 'alioth_init_continue' "$SRC/osfmk/kern/startup.c"
grep -q 'pulled->continuation' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(110)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(112)' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(113)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(114)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(115)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(106)' "$SRC/osfmk/kern/startup.c"
grep -q 'skip vm_free_delayed_pages' "$SRC/osfmk/kern/startup.c"
grep -q 'skip vm_pages_array_finalize' "$SRC/osfmk/kern/startup.c"
grep -q 'loader_checkpoint(67)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(78)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(81)' "$SRC/bsd/miscfs/apfs/apfs_vfsops.c"
grep -q 'loader_checkpoint(82)' "$SRC/bsd/dev/redwood_ufs_rw.inc"
grep -q 'loader_checkpoint(83)' "$SRC/bsd/dev/redwood_ufs.c"
grep -q 'loader_checkpoint(84)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(85)' "$SRC/bsd/dev/redwood_ufs.c"
grep -q 'loader_checkpoint(87)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(88)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(89)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(90)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(91)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(92)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(93)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(94)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(95)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(96)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(97)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(98)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'alioth: bsdinit_task' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(107)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'loader_checkpoint(108)' "$SRC/bsd/kern/bsd_init.c"
grep -q 'alioth_init_thread = thread' "$SRC/bsd/kern/bsd_init.c"
grep -q 'thread_t alioth_init_thread' "$SRC/bsd/kern/bsd_init.c"
grep -q 'skip redwood_audio_init' "$SRC/bsd/kern/bsd_init.c"
grep -q 'ufs_page->ask' "$SRC/bsd/dev/redwood_ufs.c"
grep -q 'struct loader_block) + UFS_PAGE - 1) \& ~(UFS_PAGE - 1), VM_WIMG_DEFAULT' "$SRC/bsd/dev/redwood_ufs.c"
grep -q "rdEarly\\[3\\] == '_'" "$SRC/iokit/bsddev/IOKitBSDInit.cpp"
grep -q redwood_ufs_find_root "$SRC/bsd/dev/redwood_ufs.c"
grep -q redwood_ufs_find_root "$SRC/iokit/bsddev/IOKitBSDInit.cpp"
grep -q 'redwood_ufs_init();' "$SRC/bsd/kern/bsd_init.c"
grep -q 'skip IOSecureBSDRoot' "$SRC/bsd/kern/bsd_init.c"
grep -q 'alioth: rootauth' "$SRC/bsd/kern/bsd_init.c"
# k60pro build-macos.sh compares the applied tree to xnu26/files. Keep those copies
# identical after the overlay or provenance refuses to compile.
if [ -n "$REPO" ]; then
  for base in "$REPO/xnu26/files" "$REPO/xnu/files"; do
    for rel in bsd/dev/redwood_input.c bsd/dev/redwood_ufs.c \
        bsd/sys/redwood_input.h pexpert/arm/pe_init.c \
        osfmk/arm64/machine_routines.c osfmk/kern/startup.c bsd/kern/bsd_init.c \
        iokit/bsddev/IOKitBSDInit.cpp bsd/dev/redwood_ufs_rw.inc \
        bsd/miscfs/apfs/apfs_vfsops.c; do
      if [ -f "$base/$rel" ]; then
        cp "$SRC/$rel" "$base/$rel"
      fi
    done
  done
  python3 -B "$REPO/tools/k60pro/prepare_kernel_provenance.py" --repo "$REPO" --tree "$SRC" --record-tree
fi
echo "alioth_xnu_overlay.sh: identity, legacy guard, bootstrap checkpoints, ufs find_root applied in $SRC"

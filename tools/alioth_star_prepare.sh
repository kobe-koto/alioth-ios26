#!/bin/bash
# Prepare g11930/star-ios26-port (xnu-12377.121.6) for an Alioth build with Xcode.
#
#   alioth_star_prepare.sh STAR_TREE UPSTREAM_XNU LMI_PORT [ALIOTH_16_5]
#
# STAR_TREE     g11930/star-ios26-port checkout (modified in place)
# UPSTREAM_XNU  apple-oss-distributions/xnu at xnu-12377.121.6
# LMI_PORT      luuu20309/k30pro-ios26-port (only its board-independent kernel fixes are used)
# ALIOTH_16_5   xiongnemo/hakios-alioth (optional): its FocalTech touch driver replaces star's
#               (tools/alioth_star_touch.py; still needs boot-arg touchscreen=1)
#
# What it does:
#  - puts back Apple's kalloc.c and IOExtensiblePaniclog.h: star rewrote them for an iig-less
#    Linux toolchain. This build uses Xcode's real iig; no paniclog stub is kept.
#  - applies only lmi's sleh.c (PAC JIT) hunk. Left out: apfs_vnops.c (needs apfs_mount fields
#    lmi's tree adds), vfs_syscalls.c (lmi's ramfs /private/var persistence, ramfs_disk_* is not
#    in this tree), and annibale_input / star_platform_stubs / kern_exec (K30 Pro drivers).
#  - the locked V57 identity in pe_init.c
#  - star's UFS client accepts this loader's "RDWBLOCK" page (same v3 layout as "ANNBLOCK")
# It does not compile, flash or boot anything.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:?star tree}
UP=${2:?upstream xnu-12377.121.6}
LMI=${3:?k30pro-ios26-port}
ALIOTH16=${4:-}

test -f "$SRC/bsd/dev/star/annibale_ufs.c"
test -f "$UP/osfmk/kern/kalloc.c"
test -f "$LMI/patches/kernel/k30pro-ios26-core-fixes.patch"

cp "$UP/osfmk/kern/kalloc.c" "$SRC/osfmk/kern/kalloc.c"
cp "$UP/iokit/IOKit/IOExtensiblePaniclog.h" "$SRC/iokit/IOKit/IOExtensiblePaniclog.h"

(cd "$SRC" && git apply \
	--include='osfmk/arm64/sleh.c' \
	"$LMI/patches/kernel/k30pro-ios26-core-fixes.patch")
grep -q pac_register_annibale_images "$SRC/osfmk/arm64/sleh.c"

mkdir -p "$SRC/bsd/dev/alioth"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/pexpert/arm/"
python3 "$ROOT/tools/alioth_pe_identity.py" --in-place \
	--header "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/pexpert/arm/pe_init.c"
grep -q alioth_identity_apply "$SRC/pexpert/arm/pe_init.c"
python3 "$ROOT/tools/alioth_pe_rdmd0.py" "$SRC/pexpert/arm/pe_init.c"
grep -q "alioth: the loader's rd=md0" "$SRC/pexpert/arm/pe_init.c"

python3 - "$SRC/bsd/dev/star/annibale_ufs.c" <<'PY'
import sys, pathlib
p = pathlib.Path(sys.argv[1])
s = p.read_text()
old = "\tif (ufs_page->magic != BLOCK_MAGIC || ufs_page->version != BLOCK_VERSION ||"
new = ("\t/* alioth: the k60pro xnuloader names the same v3 page \"RDWBLOCK\" */\n"
       "\tif ((ufs_page->magic != BLOCK_MAGIC && ufs_page->magic != 0x4b434f4c42574452ULL) ||\n"
       "\t    ufs_page->version != BLOCK_VERSION ||")
if s.count(old) != 1:
    sys.exit("annibale_ufs.c: page check not found once")
p.write_text(s.replace(old, new, 1))
PY
grep -q 0x4b434f4c42574452ULL "$SRC/bsd/dev/star/annibale_ufs.c"

# star commented out IOKit's test services for want of iig; their iig-generated dispatch is still
# linked (TestDextRematch::Start_Impl ...). With real iig they build, as upstream and k60pro do.
sed -i.bak 's/^# \[star build\] test-only, needs generated DriverKit test headers: //' "$SRC/iokit/conf/files"
rm -f "$SRC/iokit/conf/files.bak"
grep -q '^iokit/Tests/TestServices/TestDextRematchKernel.cpp' "$SRC/iokit/conf/files"

# star built with a clang that let implicit declarations through; Xcode's does not.
python3 "$ROOT/tools/alioth_star_decls.py" "$SRC"

# where PAC emulation traps come from: one sampled every 2^20 (pc, instruction, process)
python3 "$ROOT/tools/alioth_pac_sample.py" "$SRC"

# lsd, MobileInstallation helper, and SpringBoard ulock-owner probes are
# opt-in at boot, so ordinary boots retain the original targets and log volume.
python3 "$ROOT/tools/alioth_msgprobe_lsd.py" "$SRC"
python3 "$ROOT/tools/alioth_msgprobe_ulock.py" "$SRC"

if grep -q 'XNU26_IIG_PLACEHOLDER\|star build\] plain structors' "$SRC/iokit/IOKit/IOExtensiblePaniclog.h"; then
	echo "IOExtensiblePaniclog.h still carries the iig-less edit" >&2
	exit 1
fi
if [ -n "$ALIOTH16" ]; then
	python3 "$ROOT/tools/alioth_star_touch.py" "$SRC" "$ALIOTH16"
fi

echo "alioth_star_prepare.sh: star tree ready in $SRC"

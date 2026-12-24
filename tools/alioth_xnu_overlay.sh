#!/bin/bash
# Overlay Alioth identity and the legacy-driver guard onto an applied
# xnu-12377.121.6 tree. Does not compile, stub IOExtensiblePaniclog, or boot.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${1:?applied xnu-12377.121.6 tree}
test -f "$SRC/pexpert/arm/pe_init.c"
test -f "$SRC/bsd/dev/redwood_input.c"
mkdir -p "$SRC/bsd/dev/alioth"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_platform.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_dsu_root.h" "$SRC/bsd/dev/alioth/"
cp "$ROOT/kernel/bsd/dev/alioth/alioth_dsu_volumes.h" "$SRC/bsd/dev/alioth/"
python3 "$ROOT/tools/alioth_pe_identity.py" --in-place --header "$ROOT/kernel/bsd/dev/alioth/alioth_identity.h" "$SRC/pexpert/arm/pe_init.c"
python3 "$ROOT/tools/alioth_block_legacy.py" --in-place "$SRC/bsd/dev/redwood_input.c"
grep -q alioth_identity_apply "$SRC/pexpert/arm/pe_init.c"
grep -q platform_is_alioth "$SRC/bsd/dev/redwood_input.c"
echo "alioth_xnu_overlay.sh: identity and legacy guard applied in $SRC"

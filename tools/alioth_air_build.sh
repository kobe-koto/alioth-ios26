#!/bin/bash
# Build /annibale/lib/libannibaleair.dylib (arm64e, Mesa 26.2.5) for rwa_software=1 on Linux.
#
# Source: K90 userland d2b9ab3 (PREPARE=1 REBASE=26 tools/mk-mesa.sh), plus the four fixes the star
# port needed to draw on softpipe (star-tools/scripts/patch-air26-{shared,lowering,halfalu,halfalu2}.py):
#   shared    no PIPE_BIND_SHARED on softpipe buffers (null winsys refuses display targets)
#   lowering  half texture results fetched as fp32 and narrowed (was: "instruction type 3" refusal)
#   halfalu   half float ALU run in fp32 and rounded back (was: "does not support ALU fmax")
#   halfalu2  that pass rebuilds the instruction instead of swapping sources by hand
# Toolchain as star's build-air26.sh: system clang -target arm64e-apple-ios16.5, theos ld64 and
# iPhoneOS16.5.sdk, meson 1.12.1 in a venv. Output is ad-hoc signed with theos ldid.
#
# usage: alioth_air_build.sh USERLAND_CHECKOUT STAR_CHECKOUT OUT_DIR   (THEOS defaults to /opt/theos)
set -euo pipefail
UL=$(readlink -f "$1") STAR=$(readlink -f "$2") OUT=$(readlink -f "$3")
THEOS=${THEOS:-/opt/theos}
SDK=$THEOS/sdks/iPhoneOS16.5.sdk
TC=$THEOS/toolchain/linux/iphone/bin
B=$UL/xnu-deps/build/mesa
M=$B/mesa-26.2.5
BIN=$B/alioth-bin
[ "$(git -C "$UL" rev-parse HEAD)" = d2b9ab37b490637f56324c19242b09f3fca2c081 ] || { echo "userland is not d2b9ab3" >&2; exit 1; }
mkdir -p "$UL/xnu-deps/host/bin" "$OUT" "$BIN"

echo "== prepare (mk-mesa.sh PREPARE=1 REBASE=26)"
(cd "$UL" && PREPARE=1 VERSION=26.2.5 REBASE=26 \
	SHA256=794b3d1729075dae7ebd47c7283b7ca0cdb5dec668f7f11cc0a5d82f6138a0a5 bash tools/mk-mesa.sh)

echo "== star's softpipe fixes"
for p in shared lowering halfalu halfalu2; do
	sed -e "s#/root/star26/hackios-xnu-kernel/xnu-deps/build/mesa/mesa-26.2.5/#$M/#" \
	    -e "s#\"/root/star26/hackios-xnu-kernel/xnu-deps/build/mesa/\"#\"$B/\"#" \
	    "$STAR/star-tools/scripts/patch-air26-$p.py" > "$BIN/patch-$p.py"
	grep -q "/root/star26" "$BIN/patch-$p.py" && { echo "patch-$p.py: path not rewritten" >&2; exit 1; }
	python3 -I "$BIN/patch-$p.py"
done

echo "== toolchain"
for pair in "cc-arm64e clang" "cxx-arm64e clang++"; do
	set -- $pair
	extra=; [ "$2" = clang++ ] && extra="-include type_traits"   # SDK 16.5 libc++ vs freedreno_common.h
	cat > "$BIN/$1" <<EOF
#!/bin/bash
out=(); skip=0; link=1
for a in "\$@"; do
	if [ "\$skip" = 1 ]; then skip=0; continue; fi
	if [ "\$a" = "-arch" ]; then skip=1; continue; fi
	case "\$a" in -c|-S|-E) link=0;; esac
	out+=("\$a")
done
if [ "\$link" = 1 ]; then exec /usr/bin/$2 -target arm64e-apple-ios16.5 --ld-path=$TC/ld "\${out[@]}"; fi
exec /usr/bin/$2 -target arm64e-apple-ios16.5 $extra "\${out[@]}"
EOF
	chmod +x "$BIN/$1"
done
cat > "$B/cross-alioth.ini" <<INI
[binaries]
c = ['$BIN/cc-arm64e', '-isysroot', '$SDK']
cpp = ['$BIN/cxx-arm64e', '-isysroot', '$SDK', '-fuse-cxa-atexit']
objc = ['$BIN/cc-arm64e', '-isysroot', '$SDK']
ar = 'llvm-ar'
ranlib = 'llvm-ranlib'
strip = 'llvm-strip'
pkg-config = 'false'

[host_machine]
system = 'darwin'
subsystem = 'ios'
cpu_family = 'aarch64'
cpu = 'arm64e'
endian = 'little'

[properties]
needs_exe_wrapper = true
INI
[ -x "$B/venv/bin/meson" ] || { python3 -m venv "$B/venv"; "$B/venv/bin/pip" -q install mako pyyaml packaging "meson==1.12.1"; }

echo "== meson setup + ninja"
cd "$B"
rm -rf build-alioth
PATH="$B/venv/bin:$PATH" meson setup build-alioth "$M" --cross-file cross-alioth.ini --wrap-mode=nofallback \
	--prefix=/annibale --libdir=lib --buildtype=release -Db_ndebug=true \
	-Dplatforms= -Dgallium-drivers=softpipe,freedreno -Dfreedreno-kmds=msm -Dvulkan-drivers= \
	-Dglx=disabled -Degl=disabled -Dgbm=disabled -Dosmesa=true -Dllvm=disabled \
	-Dshared-glapi=enabled -Dgles1=disabled -Dgles2=enabled -Dopengl=true \
	-Dzstd=disabled -Dxmlconfig=disabled -Dexpat=disabled -Dshader-cache=disabled -Dvalgrind=disabled \
	-Dlibunwind=disabled -Dglvnd=disabled -Dvideo-codecs= -Dtools= -Dgallium-va=disabled \
	-Dlmsensors=disabled -Dbuild-tests=false > meson-setup-alioth.log 2>&1 || { tail -30 meson-setup-alioth.log; exit 1; }
PYTHONHASHSEED=0 PATH="$B/venv/bin:$PATH" ninja -C build-alioth src/gallium/drivers/freedreno/libannibaleair.dylib \
	> ninja-alioth.log 2>&1 || { grep -n "error:" ninja-alioth.log | head -20; exit 1; }

echo "== strip, install name, ad-hoc sign"
L=$OUT/libannibaleair.dylib
llvm-strip -x -o "$L" build-alioth/src/gallium/drivers/freedreno/libannibaleair.dylib
"$TC/install_name_tool" -id /annibale/lib/libannibaleair.dylib "$L"
"$TC/ldid" -S "$L"
for s in rwa_device_open rwa_compute_create rwa_dispatch rwa_texture_create rwa_sampler_create; do
	llvm-nm -gU "$L" | grep -q " _$s\$" || { echo "missing required export _$s" >&2; exit 1; }
done
sha256sum "$L"

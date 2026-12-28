#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${1:-/work/workspace}"
ROOT=$(cd "$ROOT" && pwd)
K60="$ROOT/k60pro"
STAR="$ROOT/star"
TOOLS=/tmp/alioth-xnu-tools
SRC=/tmp/alioth-xnu-tool-src
NCPU=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)

export K60 STAR
export XNU26_SRC="$STAR"
export XNU26_DEPS="$K60/xnu-deps/26"

mkdir -p "$TOOLS/bin" "$SRC"
cat >"$TOOLS/bin/nproc" <<'EOF'
#!/bin/sh
sysctl -n hw.ncpu
EOF
chmod +x "$TOOLS/bin/nproc"

if ! command -v gmake >/dev/null 2>&1; then
	if make --version 2>/dev/null | grep -q 'GNU Make'; then
		ln -sf "$(command -v make)" "$TOOLS/bin/gmake"
	else
		MAKE_TAR="$SRC/make-4.4.1.tar.gz"
		curl --fail --location --retry 3 --silent --show-error \
			-o "$MAKE_TAR" https://ftp.gnu.org/gnu/make/make-4.4.1.tar.gz
		echo 'dd16fb1d67bfab79a72f5e8390735c49e3e8e70b4945a15ab1f81ddb78658fb3  '"$MAKE_TAR" | shasum -a 256 -c -
		tar -xzf "$MAKE_TAR" -C "$SRC"
		(
			cd "$SRC/make-4.4.1"
			./configure --prefix="$TOOLS/gnu-make"
			make -j "$NCPU"
			make install
		)
		ln -sf "$TOOLS/gnu-make/bin/make" "$TOOLS/bin/gmake"
	fi
fi

if ! command -v unifdef >/dev/null 2>&1; then
	UNIFDEF_TAR="$SRC/unifdef-2.12.tar.gz"
	curl --fail --location --retry 3 --silent --show-error \
		-o "$UNIFDEF_TAR" https://github.com/fanf2/unifdef/archive/refs/tags/unifdef-2.12.tar.gz
		echo '030369db9ff917acfae7fa4e90bcc1dff8a8dc534d82d1c72c12ef698d2f20e4  '"$UNIFDEF_TAR" | shasum -a 256 -c -
	tar -xzf "$UNIFDEF_TAR" -C "$SRC"
	(
		cd "$SRC/unifdef-unifdef-2.12"
		make
	)
	cp "$SRC/unifdef-unifdef-2.12/unifdef" "$TOOLS/bin/unifdef"
fi

export PATH="$TOOLS/bin:$PATH"
export MAKE="$TOOLS/bin/gmake"

xcodebuild -version
xcrun --sdk iphoneos --show-sdk-path
xcrun --sdk iphoneos -find iig

bash "$ROOT/alioth/tools/alioth_star_prepare.sh" \
	"$STAR" "$ROOT/upstream" "$ROOT/lmi" "$ROOT/alioth16"
bash "$K60/xnu26/deps-macos.sh" --stage1

cd "$STAR"
bash "$ROOT/alioth/tools/alioth_star_make.sh" exporthdrs installhdrs
mkdir -p "$K60/xnu-deps/build/pthread/inc"
cp "$(xcrun --sdk iphoneos --show-sdk-path)/usr/include/TargetConditionals.h" \
	"$K60/xnu-deps/build/pthread/inc/"

bash "$K60/xnu26/deps-macos.sh" --stage2
bash "$ROOT/alioth/tools/alioth_star_make.sh" -k

K="$STAR/BUILD/obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837"
test -f "$K"
strings "$K" | grep -F V57AP
strings "$K" | grep -F iPhone18,3
strings "$K" | grep -F t8150
strings "$K" | grep -F star_msgprobe_ulock
nm "$K" | grep -F IOExtensiblePaniclog | sed -n '1,3p'
nm "$K" | grep -F _pac_register_annibale_images
! strings "$K" | grep -F iPhone10,3

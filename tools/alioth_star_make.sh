#!/bin/bash
# make for the Alioth star tree with Xcode (run from the tree). The same make line as
# k60pro's xnu26/build-macos.sh, without its k60pro provenance gate. Extra args go to make.
# env: XNU26_SRC, XNU26_DEPS, K60 (the k60pro checkout: its xcrun wrapper)
set -euo pipefail
: "${K60:?k60pro checkout}"
export XNU26_SDK=${XNU26_SDK:-$XNU26_DEPS/sdk/iPhoneOS.sdk}
export RC_DARWIN_KERNEL_VERSION=${RC_DARWIN_KERNEL_VERSION:-25.6.0}
exec ${MAKE:-gmake} XCRUN="$K60/xnu26/xcrun" SDKROOT="$XNU26_SDK" \
	ARCH_CONFIGS=ARM64 MACHINE_CONFIGS=BCM2837 KERNEL_CONFIGS=DEVELOPMENT \
	ARCH_STRING_FOR_CURRENT_MACHINE_CONFIG=arm64 BUILD_WERROR=0 BUILD_LTO=0 DO_CTFMERGE=0 \
	LOGCOLORS=n KEXT_CREATE_SYMBOL_SET=/usr/bin/true "$@"

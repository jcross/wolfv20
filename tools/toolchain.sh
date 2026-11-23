#!/bin/sh
# tools/toolchain.sh DIR: install the pinned toolchain into DIR and print the make variables for it.
#
#   Open Watcom v2, snapshot 2026-11-01-Build (ow-snapshot.tar.xz from the project's GitHub releases)
#   NASM 2.14.02 (the release tarball from nasm.us, built from source)
#
# Each archive is checked against its sha256 before use; one that is already in DIR/dl is not
# downloaded again. Other versions of either tool build a working game with other bytes, so the
# EXEs would not match HASHES. Needs curl, xz, a C compiler and make.
#
#   eval "$(tools/toolchain.sh "$HOME/wolfv20-tools")" && make WATCOM=$WATCOM NASM=$NASM
set -eu

OW_URL=https://github.com/open-watcom/open-watcom-v2/releases/download/2026-11-01-Build/ow-snapshot.tar.xz
OW_SHA256=89e90b7544cf3ea4a38124ec4c104a5027f31101405d7115c3f833daa465bb48
NASM_URL=https://www.nasm.us/pub/nasm/releasebuilds/2.14.02/nasm-2.14.02.tar.xz
NASM_SHA256=e24ade3e928f7253aa8c14aa44726d1edf3f98643f87c9d72ec1df44b26be8f5

[ $# -eq 1 ] || { echo "usage: $0 DIR" >&2; exit 2; }
mkdir -p "$1/dl"
dir=$(cd "$1" && pwd)

fetch() {    # url file sha256
	[ -f "$dir/dl/$2" ] || curl -fsSL --retry 3 -o "$dir/dl/$2" "$1"
	echo "$3  $dir/dl/$2" | sha256sum -c --quiet - >&2
}
fetch "$OW_URL" ow-snapshot.tar.xz "$OW_SHA256"
fetch "$NASM_URL" nasm-2.14.02.tar.xz "$NASM_SHA256"

if [ ! -x "$dir/watcom/binl64/wcc" ]; then
	rm -rf "$dir/watcom" && mkdir -p "$dir/watcom"
	tar -xJf "$dir/dl/ow-snapshot.tar.xz" -C "$dir/watcom"
fi
if [ ! -x "$dir/nasm-2.14.02/nasm" ]; then
	rm -rf "$dir/nasm-2.14.02"
	tar -xJf "$dir/dl/nasm-2.14.02.tar.xz" -C "$dir"
	# gnu11: NASM 2.14's headers predate C23, which newer compilers default to
	(cd "$dir/nasm-2.14.02" && { ./configure CC="${CC:-cc} -std=gnu11" && make -j"$(nproc)" nasm; } > build.log 2>&1) \
		|| { tail -30 "$dir/nasm-2.14.02/build.log" >&2; exit 1; }
fi
"$dir/nasm-2.14.02/nasm" -v | grep -q 'version 2\.14\.02' || { echo "nasm: not 2.14.02" >&2; exit 1; }

echo "WATCOM=$dir/watcom"
echo "NASM=$dir/nasm-2.14.02/nasm"

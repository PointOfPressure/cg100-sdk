#!/usr/bin/env bash
# tools/get-toolchain.sh [DIR]
# Downloads the prebuilt CG100 toolchain (Linux x86_64: sh-elf-gcc 16.2, fxSDK, the CG100 gint fork) into
# DIR (default $CG100_TOOLCHAIN, else ~/.local/share/cg100-toolchain) and checks its SHA-256.
# Host needs: curl, xz, cmake, make, python3 with Pillow, libpng. Other systems: build it (README.md).
set -euo pipefail
TAG=toolchain-1
SHA=b0617cbe7f02f896f7d8b0014b5b53818a5fd108aada6886b7bbdc0edcfe4ee6
URL=https://github.com/PointOfPressure/cg100-sdk/releases/download/$TAG/cg100-toolchain-linux-x86_64.tar.xz
dest="${1:-${CG100_TOOLCHAIN:-$HOME/.local/share/cg100-toolchain}}"
[ "$(uname -sm)" = "Linux x86_64" ] || { echo "The prebuilt toolchain is Linux x86_64 only. Build it instead (README.md)." >&2; exit 1; }
if [ -x "$dest/bin/fxsdk" ]; then echo "Already there: $dest"; exit 0; fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
curl -fL --retry 3 -o "$tmp/tc.tar.xz" "$URL"
echo "$SHA  $tmp/tc.tar.xz" | sha256sum -c --quiet -
mkdir -p "$dest"
tar -xJf "$tmp/tc.tar.xz" -C "$dest" --strip-components=1
"$dest/bin/sh-elf-gcc" --version | head -1
echo "Toolchain in $dest"
[ "$dest" = "$HOME/.local/share/cg100-toolchain" ] || echo "Not the default folder: export CG100_TOOLCHAIN=$dest in every shell (or ~/.bashrc), so build.sh and check.sh find it."

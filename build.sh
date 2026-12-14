#!/usr/bin/env bash
# ./build.sh <addin-folder> [extra fxsdk args]     e.g. ./build.sh hello
# Builds <folder>/<Name>.g3a. Toolchain: $CG100_TOOLCHAIN, else ~/.local/share/cg100-toolchain
# (where tools/get-toolchain.sh puts it); tools/toolchain.sh decides.
set -e
tc="$("$(dirname "$0")/tools/toolchain.sh")" || {
    echo "Get it: tools/get-toolchain.sh (Linux x86_64). Elsewhere already: export CG100_TOOLCHAIN=<its folder>." >&2; exit 1; }
export PATH="$tc/bin:$PATH"
dir="${1:?usage: ./build.sh <addin-folder>}"
shift
if [ -d "$dir" ]; then cd "$dir"; else cd "$(dirname "$0")/$dir"; fi
fxsdk build-cg "$@"
ls -la *.g3a

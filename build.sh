#!/usr/bin/env bash
# ./build.sh <addin-folder> [extra fxsdk args]     e.g. ./build.sh hello
# Builds <folder>/<Name>.g3a. Toolchain: $CG100_TOOLCHAIN, else the first of ~/.local/share/cg100-toolchain
# (tools/get-toolchain.sh), ~/cgdoom-cg100/toolchain, ~/dev/cgdoom-cg100/toolchain.
set -e
tc="${CG100_TOOLCHAIN:-}"
if [ -z "$tc" ]; then
    for d in "$HOME/.local/share/cg100-toolchain" "$HOME/cgdoom-cg100/toolchain" "$HOME/dev/cgdoom-cg100/toolchain"; do
        [ -x "$d/bin/fxsdk" ] && { tc=$d; break; }
    done
fi
[ -n "$tc" ] && [ -x "$tc/bin/fxsdk" ] || { echo "No toolchain. Run tools/get-toolchain.sh (Linux x86_64), or build one (README.md) and set CG100_TOOLCHAIN." >&2; exit 1; }
export PATH="$tc/bin:$PATH"
dir="${1:?usage: ./build.sh <addin-folder>}"
shift
if [ -d "$dir" ]; then cd "$dir"; else cd "$(dirname "$0")/$dir"; fi
fxsdk build-cg "$@"
ls -la *.g3a

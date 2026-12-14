#!/usr/bin/env bash
# tools/toolchain.sh: prints the calculator toolchain's folder, or explains where it looked (exit 1).
# The one place that decides it (build.sh, check.sh and tools/mk-calc-libc.sh ask here):
#   $CG100_TOOLCHAIN if set, else the first of ~/.local/share/cg100-toolchain (where
#   tools/get-toolchain.sh puts it), ~/cgdoom-cg100/toolchain, ~/dev/cgdoom-cg100/toolchain.
if [ -n "${CG100_TOOLCHAIN:-}" ]; then
    [ -x "$CG100_TOOLCHAIN/bin/fxsdk" ] && { echo "$CG100_TOOLCHAIN"; exit 0; }
    echo "CG100_TOOLCHAIN=$CG100_TOOLCHAIN has no bin/fxsdk: not a toolchain folder." >&2
    exit 1
fi
for d in "$HOME/.local/share/cg100-toolchain" "$HOME/cgdoom-cg100/toolchain" "$HOME/dev/cgdoom-cg100/toolchain"; do
    [ -x "$d/bin/fxsdk" ] && { echo "$d"; exit 0; }
done
echo "No toolchain in $HOME/.local/share/cg100-toolchain (CG100_TOOLCHAIN is not set)." >&2
exit 1

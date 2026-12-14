#!/usr/bin/env bash
# tools/mk-calc-libc.sh: writes sim/calc-libc.txt, the C library functions the calculator has
# (fxlibc's libc.a and OpenLibm's libm.a from the toolchain). sim.sh fails an add-in that calls
# anything else, which would link on a PC but not for the calculator. Run after a toolchain update.
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
tc="$("$root/tools/toolchain.sh")"
lib="$tc/share/fxsdk/sysroot/sh3eb-elf/lib"
out="$root/sim/calc-libc.txt"
{
    echo "# The calculator's C library: every function in the toolchain's fxlibc (libc.a) and"
    echo "# OpenLibm (libm.a). Made by tools/mk-calc-libc.sh; sim.sh fails an add-in calling"
    echo "# anything not here (or in lib/ and gint's drawing)."
    for a in libc.a libm.a; do
        "$tc/bin/sh-elf-nm" -g --defined-only "$lib/$a" | awk 'NF==3 {print $3}' | sed 's/^_//'
    done | grep -v '^_' | sort -u
} > "$out"
echo "wrote $out ($(grep -vc '^#' "$out") names)"

#!/usr/bin/env bash
# ./sim.sh <addin-folder> [--keys "RIGHT RIGHT EXE"] [--out DIR] [more, below]
#
# Builds the add-in's own C for this PC (no calculator toolchain needed) and
# runs it headless against a virtual clock. Writes to DIR (default
# <addin>/sim-out/): a PNG of the screen after each key step (00-start.png,
# 01-RIGHT.png, ..., final.png) and log.txt (what text and images are on each
# screen, keys, file calls, warnings). Built with AddressSanitizer and UBSan,
# so a crash the calculator would get (overflow, odd-address read) stops it
# with the file and line.
#
# Keys: names from cg.h without K_ (UP DOWN LEFT RIGHT EXE OK BACK AC DEL
# SHIFT ALPHA 0-9 PLUS MINUS MUL DIV DOT SIN X ...), separated by spaces.
#   RIGHT:1500   held 1.5 s        RIGHTx5   five presses
#   SHIFT+7      together          wait:2000 two seconds, no key
#   gap:150      from here on, 150 ms after each key (300 at first)
#   hold:50      from here on, keys held 50 ms (100 at first)
#   type:CuSO4   the key for each character (A = X, B = FRAC ...: llms-full.txt section 10)
# Without --keys, <addin>/test/keys.txt is used if there is one.
#
# More: --final-only (one picture), --files DIR (the calculator's storage;
# default DIR/files, emptied each run unless --files is given), --hold MS
# (key down time, 100), --gap MS (after a key, 300), --start MS (800),
# --tail MS (1000), --window (a live window, needs SDL2), --clean (rebuild).
#
# Exit status: 0 fine, 2 warnings, 3 stuck, 4 bad printf, 5 bad arguments,
# 6 didn't build, 1 crashed (sanitizer report on stderr). Simulated only: not a calculator test.
set -e
root="$(cd "$(dirname "$0")" && pwd)"
addin="${1:?usage: ./sim.sh <addin-folder> [--keys \"RIGHT EXE\"] [--out DIR]}"
shift
[ -f "$addin/CMakeLists.txt" ] || { echo "$addin/CMakeLists.txt not found: give the add-in's folder"; exit 5; }
addin="$(cd "$addin" && pwd)"

args=(); out=""; have_keys=""; clean=""; files=""
while [ $# -gt 0 ]; do
    case "$1" in
        --out) out="$2"; shift 2;;
        --keys|--keyfile) have_keys=1; args+=("$1" "$2"); shift 2;;
        --files) files="$2"; args+=("$1" "$2"); shift 2;;
        --clean) clean=1; shift;;
        *) args+=("$1"); shift;;
    esac
done
[ -n "$out" ] || out="$addin/sim-out"
if [ -z "$have_keys" ] && [ -f "$addin/test/keys.txt" ]; then args+=(--keyfile "$addin/test/keys.txt"); fi

b="$addin/build-sim"
[ -n "$clean" ] && rm -rf "$b"
mkdir -p "$b"
CC="${CC:-gcc}"
SAN="-fsanitize=address,undefined,alignment -fno-sanitize-recover=all -fno-omit-frame-pointer"
DEFS=""; LIBS="-lm"
if echo '#include <zlib.h>' | $CC -E - >/dev/null 2>&1; then DEFS="$DEFS -DSIM_ZLIB"; LIBS="$LIBS -lz"; fi
if pkg-config --exists sdl2 2>/dev/null; then DEFS="$DEFS -DSIM_SDL $(pkg-config --cflags sdl2)"; LIBS="$LIBS $(pkg-config --libs sdl2)"; fi

# Fonts (once) and the add-in's images
if [ ! -f "$b/fonts.o" ] || [ -n "$(find "$root/lib/fonts" "$root/sim/mkhost.py" "$root/lib/cg100.cmake" -newer "$b/fonts.o" 2>/dev/null | head -1)" ]; then
    python3 "$root/sim/mkhost.py" fonts "$root/lib" "$b/fonts.c"
    $CC -w -O0 -c -I "$root/sim/include" "$b/fonts.c" -o "$b/fonts.o"
fi
python3 "$root/sim/mkhost.py" assets "$addin" "$b/assets.c"

# The add-in's sources, from SOURCES in its CMakeLists.txt
srcs=$(python3 - "$addin/CMakeLists.txt" <<'EOF'
import re, sys
m = re.search(r'SOURCES\s+(.*?)(?:\s+(?:ASSETS|ICON_UNS|ICON_SEL|NAME|FILE|TARGET)\b|\))', open(sys.argv[1]).read(), re.S)
print(' '.join(s for s in (m.group(1).split() if m else []) if s.endswith('.c')))
EOF
)
[ -n "$srcs" ] || { echo "No .c files under SOURCES in $addin/CMakeLists.txt"; exit 5; }

CFLAGS="-std=gnu11 -g -O1 -Wall -Wextra -Werror=implicit-function-declaration -Werror=int-conversion -Werror=incompatible-pointer-types $SAN -I $root/sim/include -I $root/lib -I $addin/src -DCG_SIM"
objs=()
log="$b/build.log"
: > "$log"
build_one() {   # src obj extra-flags...
    local src="$1" obj="$2"; shift 2
    if ! $CC $CFLAGS "$@" -c "$src" -o "$obj" 2>>"$log"; then
        grep -E "error|warning" "$log" | head -20
        if grep -q "gint/[a-z/_-]*\.h: No such file" "$log"; then
            echo "The simulator has <gint/display.h> only (and cg.h's own headers). Draw with gint/display.h,"
            echo "and use cg.h for keys, time and files."
        fi
        if grep -q "M_[A-Z0-9_]*. undeclared" "$log"; then
            echo "The calculator's math.h has no M_PI, M_E ...: define your own (#define PI 3.14159265358979323846)."
        fi
        echo "Build for the simulator failed (all of it: $log)."
        exit 6
    fi
}
# -D__NO_INLINE__: a PC's headers inline some calls (bsearch); then libccheck.py can't see them
for s in $srcs; do
    o="$b/$(echo "$s" | tr '/' '_').o"
    build_one "$addin/$s" "$o" -include "$root/sim/fxprintf.h" -Dmain=cg_addin_main -D__NO_INLINE__
    objs+=("$o")
done
build_one "$root/lib/text.c" "$b/text.o" -include "$root/sim/fxprintf.h"
build_one "$root/lib/keys.c" "$b/keys.o" -DKEYS_HOST
build_one "$b/assets.c" "$b/assets.o" -w
build_one "$root/sim/sim.c" "$b/sim.o" $DEFS -Wno-unused-function -Wno-format-truncation
# C functions the calculator's library doesn't have (they would link on the PC)
if command -v nm >/dev/null && ! python3 "$root/sim/libccheck.py" "$root/sim/calc-libc.txt" "${objs[@]}" -- \
        "$b/text.o" "$b/keys.o" "$b/assets.o" "$b/fonts.o" "$b/sim.o"; then
    echo "Build for the simulator stopped: the calculator can't link this."
    exit 6
fi
warns=$(grep -c "warning:" "$log" || true)
[ "$warns" -gt 0 ] && { grep -E "warning:" "$log" | head -20; echo "($warns compiler warning(s), all in $log)"; }
if ! $CC $SAN -o "$b/sim" "${objs[@]}" "$b/text.o" "$b/keys.o" "$b/assets.o" "$b/fonts.o" "$b/sim.o" \
        -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free $LIBS 2>>"$log"; then
    grep -E "undefined reference" "$log" | sed -E 's/.*undefined reference to `([^'"'"']*)'"'"'.*/\1/' | sort -u | while read -r f; do
        echo "Not in the simulator: $f(). Use the functions in lib/cg.h and gint/display.h."
    done
    echo "Link for the simulator failed (all of it: $log)."
    exit 6
fi

mkdir -p "$out"
[ -z "$files" ] && rm -rf "$out/files"
set +e
"$b/sim" --out "$out" "${args[@]}"
rc=$?
exit $rc

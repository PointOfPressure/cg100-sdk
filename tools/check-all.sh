#!/usr/bin/env bash
# tools/check-all.sh: ./check.sh every add-in in the repository (folders with a CMakeLists.txt that
# uses lib/cg100.cmake: the root's, examples/*, sim/tests/*). The SDK's own (hello, examples,
# sim/tests) are checked with --strict (their screens must match test/final.png).
# Collects the .g3a files and the simulator's pictures in release/ci/. Exit 1 if any check fails.
# Writes a table to $GITHUB_STEP_SUMMARY when it is set (GitHub Actions).
cd "$(dirname "$0")/.."
out=release/ci
rm -rf "$out"; mkdir -p "$out/g3a" "$out/screens"
fail=0
rows=""
for cm in */CMakeLists.txt examples/*/CMakeLists.txt sim/tests/*/CMakeLists.txt; do
    [ -f "$cm" ] || continue
    grep -q "cg100.cmake" "$cm" || continue
    d=$(dirname "$cm")
    case "$d" in lib|release*) continue;; esac
    strict=""
    case "$d" in hello|examples/*|sim/tests/*) strict="--strict";; esac
    echo "=== $d"
    if ./check.sh "$d" $strict > "$out/$(echo "$d" | tr / _).log" 2>&1; then res=OK; else res=FAIL; fail=1; fi
    grep -E "^(FAIL|WARN|      fix:)|^check:" "$out/$(echo "$d" | tr / _).log"
    g=$(ls "$d"/*.g3a 2>/dev/null | head -1)
    size=""
    [ -n "$g" ] && { cp "$g" "$out/g3a/"; size=$(stat -c %s "$g"); }
    if [ -d "$d/build-sim/check" ]; then
        mkdir -p "$out/screens/$d"
        cp "$d"/build-sim/check/*.png "$d/build-sim/check/log.txt" "$out/screens/$d/" 2>/dev/null
    fi
    rows="$rows| $d | $res | ${g:+$(basename "$g") }${size:+$size B} |\n"
done
python3 tools/sync-llms.py --check || fail=1
if [ -n "$GITHUB_STEP_SUMMARY" ]; then
    { echo "| Add-in | check.sh | .g3a |"; echo "|---|---|---|"; printf "$rows"
      echo; echo "Download the .g3a files and the simulator's pictures from this run's Artifacts (below)."
      echo "Built and simulated only: not run on a calculator."; } >> "$GITHUB_STEP_SUMMARY"
fi
printf "\n$rows"
exit $fail

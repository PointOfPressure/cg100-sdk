#!/usr/bin/env bash
# ./check.sh <addin-folder> [--strict] [--no-build] [--keys "..."]
# Builds the .g3a and checks it against the CG100's rules (forbidden calls,
# cg_init, printf "%.*s", static data, size, stack, file calls per frame,
# icons, warnings), then runs it in the simulator under AddressSanitizer and
# UBSan (test/keys.txt, or a few keys and BACK). One line per problem, each
# with a fix. Exit 1 if anything fails. Details: tools/check.py.
exec python3 "$(dirname "$0")/tools/check.py" "$@"

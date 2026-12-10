#!/bin/bash
# AMIGAAGA bompApplyMask()/bompApplyShadow() against the original ones, built
# for the 68020 and run under vamos.
# usage: run_bomp_line_test.sh <scummvm source> [cases]
# <scummvm source> is the patched tree.
# needs m68k-amigaos-g++ in PATH and vamos (amitools)
set -e
SRC=$1; CASES=${2:-100000}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
B="$SRC/engines/scumm/bomp.cpp"
# the AMIGAAGA functions and, after #else, the original ones
awk '/^\/\/ Run once per line of every BOMP/{p=1} p && /^#else/{exit} p' "$B" > "$OUT/bomp_new.inc"
awk 'f && /^#endif/{exit} f; /^\/\/ Run once per line of every BOMP/{n=1} n && /^#else/{f=1}' "$B" > "$OUT/bomp_ref.inc"
for F in bomp_new bomp_ref; do
	[ "$(grep -c '^void bompApply' "$OUT/$F.inc")" = 5 ] || { echo "$F: functions not cut out cleanly"; exit 1; }
done
m68k-amigaos-g++ -m68020 -msoft-float -mcrt=nix20 -Os -fomit-frame-pointer -std=gnu++11 -I"$OUT" \
	"$HERE/bomp_line_test.cpp" -o "$OUT/bomp_line_test"
(cd "$OUT" && vamos -C 68020 -m 8192 bomp_line_test "$CASES")

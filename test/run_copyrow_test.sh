#!/bin/bash
# amigaCopyRectTiles_020 (the per tile copy of copyRectToScreen) against
# its C logic, under vamos. usage: run_copyrow_test.sh [rects]
# needs m68k-amigaos-g++ in PATH and vamos (amitools)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
m68k-amigaos-gcc -m68020 -c "$HERE/../src/backends/graphics/amigaaga/amigaaga-copy-020.S" -o "$OUT/copy.o"
m68k-amigaos-g++ -m68020 -msoft-float -mcrt=nix20 -O2 "$HERE/copyrow_test.cpp" "$OUT/copy.o" -o "$OUT/copyrow"
(cd "$OUT" && vamos -C 68020 -m 4096 copyrow "${1:-5000}")

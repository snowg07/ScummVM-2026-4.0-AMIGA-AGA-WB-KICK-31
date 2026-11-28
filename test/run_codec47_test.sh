#!/bin/bash
# AMIGAAGA codec47 vs the original one, under vamos.
# usage: run_codec47_test.sh <scummvm source> <amigaaga build dir> [file.san...]
# synthetic frames always, .san files (full The Dig, COMI) add real ones
# needs m68k-amigaos-g++ in PATH and vamos (amitools)
set -e
SRC=$1; BUILD=$2; shift 2
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
FLAGS="-m68020 -msoft-float -mcrt=nix20 -O2 -std=gnu++11 -DHAVE_CONFIG_H -I$BUILD -I$SRC -I$SRC/engines"
m68k-amigaos-g++ $FLAGS -DScumm=C47Ref -c "$SRC/engines/scumm/smush/codec47.cpp" -o "$OUT/ref.o"
m68k-amigaos-g++ $FLAGS -DAMIGAAGA -DScumm=C47New -c "$SRC/engines/scumm/smush/codec47.cpp" -o "$OUT/new.o"
m68k-amigaos-g++ $FLAGS "$HERE/codec47_test.cpp" "$OUT/ref.o" "$OUT/new.o" -o "$OUT/codec47test"
# vamos resolves paths from the cwd, so link the movies into $OUT
for f in "$@"; do ln -sf "$(readlink -f "$f")" "$OUT/$(basename "$f")"; done
cd "$OUT"
NAMES=""; for f in "$@"; do NAMES="$NAMES $(basename "$f")"; done
vamos -C 68020 -m 8192 codec47test $NAMES

#!/bin/bash
# Compares the Amiga codec47 (AMIGAAGA) with the original one on real movies.
# Usage: run_codec47_test.sh <scummvm source> <amigaaga build dir> [file.san...]
# Synthetic streams are always tested; .san files (full The Dig, COMI) add real frames.
# Needs m68k-amigaos-g++ in PATH and vamos (amitools).
set -e
SRC=$1; BUILD=$2; shift 2
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
FLAGS="-m68020 -msoft-float -mcrt=nix20 -O2 -std=gnu++11 -DHAVE_CONFIG_H -I$BUILD -I$SRC -I$SRC/engines"
m68k-amigaos-g++ $FLAGS -DScumm=C47Ref -c "$SRC/engines/scumm/smush/codec47.cpp" -o "$OUT/ref.o"
m68k-amigaos-g++ $FLAGS -DAMIGAAGA -DScumm=C47New -c "$SRC/engines/scumm/smush/codec47.cpp" -o "$OUT/new.o"
m68k-amigaos-g++ $FLAGS "$HERE/codec47_test.cpp" "$OUT/ref.o" "$OUT/new.o" -o "$OUT/codec47test"
# vamos sees the host file system relative to the current directory
for f in "$@"; do ln -sf "$(readlink -f "$f")" "$OUT/$(basename "$f")"; done
cd "$OUT"
NAMES=""; for f in "$@"; do NAMES="$NAMES $(basename "$f")"; done
vamos -C 68020 -m 8192 codec47test $NAMES

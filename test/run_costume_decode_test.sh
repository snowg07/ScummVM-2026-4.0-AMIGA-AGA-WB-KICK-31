#!/bin/bash
# AMIGAAGA costume decoding (limbs scaled or not, inside the clip or over its
# top or bottom) against the original code, under vamos.
# usage: run_costume_decode_test.sh <scummvm source> <amigaaga build dir> [cases] [speed loops]
# <scummvm source> is the patched tree.
# Builds the test twice: 68020 with amigaaga-costume.S, 68000 with the C
# version of the column loop.
# needs m68k-amigaos-g++ in PATH and vamos (amitools)
# 400 cases take about ten minutes
set -e
SRC=$1; BUILD=$2; CASES=${3:-400}; LOOPS=${4:-20}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
# the original decoders and byleRLEDecodeFast(), without the AMIGAAGA parts,
# the latter as a method of the test's renderer
awk '/^void ByleRLEDecode_Mode0\(/{p=1} /^} \/\/ End of namespace Scumm/{p=0} p{print}' \
	"$SRC/engines/scumm/base-costume-optimised.cpp" |
	awk '/^#ifdef AMIGAAGA/{skip=1; next} skip && /^#endif/{skip=0; next} !skip{print}' |
	grep -v -e '^#ifndef USE_M68K_COSTUME_ASM' -e '^#endif' |
	sed 's/^void BaseCostumeRenderer::byleRLEDecodeFast(/void TestRenderer::refDecode(/' > "$OUT/costume_ref.inc"
grep -c "^void ByleRLEDecode_" "$OUT/costume_ref.inc"
grep -c "^void TestRenderer::refDecode" "$OUT/costume_ref.inc"
if grep -q "AmigaAGACostume\|^#" "$OUT/costume_ref.inc"; then
	echo "the original code was not cut out cleanly"; exit 1
fi
# skipCelLines(), the only thing base-costume-optimised.cpp needs from base-costume.cpp
awk '/^void BaseCostumeRenderer::skipCelLines\(/{p=1} p{print} p && /^}/{exit}' \
	"$SRC/engines/scumm/base-costume.cpp" > "$OUT/costume_skip.inc"
grep -c "skipCelLines" "$OUT/costume_skip.inc"
for CPU in 68020 68000; do
	# same defines and optimisation as the release build
	FLAGS="-m$CPU -msoft-float -mcrt=nix20 -Os -fomit-frame-pointer -std=gnu++11 -DHAVE_CONFIG_H -DAMIGAAGA -DENABLE_SCUMM=STATIC_PLUGIN -DSCUMM_OPTIMISED_CODE -DRELEASE_BUILD -DNDEBUG -I$OUT -I$BUILD -I$SRC -I$SRC/engines"
	if [ $CPU = 68020 ]; then
		m68k-amigaos-gcc -m68020 -c "$SRC/engines/scumm/amigaaga-costume.S" -o "$OUT/column.o"
		m68k-amigaos-g++ $FLAGS "$HERE/costume_decode_test.cpp" \
			"$SRC/engines/scumm/base-costume-optimised.cpp" "$OUT/column.o" -o "$OUT/decode$CPU"
	else
		m68k-amigaos-g++ $FLAGS -DAMIGAAGA_COSTUME_C_ONLY "$HERE/costume_decode_test.cpp" \
			"$SRC/engines/scumm/base-costume-optimised.cpp" -o "$OUT/decode$CPU"
	fi
	echo "== $CPU"
	(cd "$OUT" && vamos -C 68020 -m 8192 decode$CPU "$CASES" "$LOOPS")
done

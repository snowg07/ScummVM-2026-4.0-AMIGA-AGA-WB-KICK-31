#!/bin/bash
# AMIGAAGA partial actor redraw: costume limbs clipped to strips against the
# same limbs drawn whole, under vamos.
# usage: run_costume_clip_test.sh <scummvm source> <amigaaga build dir> [limbs]
# <scummvm source> is the patched tree.
# Builds the test twice: 68020 with amigaaga-costume.S, 68000 with the C
# version of the column loop.
# needs m68k-amigaos-g++ in PATH and vamos (amitools)
set -e
SRC=$1; BUILD=$2; LIMBS=${3:-3000}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
# the scale table of the classic costumes
awk '/^const byte smallCostumeScaleTable\[256\]/{p=1} p{print} p && /^};/{exit}' \
	"$SRC/engines/scumm/costume.cpp" > "$OUT/costume_scaletable.inc"
grep -c "smallCostumeScaleTable" "$OUT/costume_scaletable.inc"
# and skipCelLines(), the only thing needed from base-costume.cpp
awk '/^void BaseCostumeRenderer::skipCelLines\(/{p=1} p{print} p && /^}/{exit}' \
	"$SRC/engines/scumm/base-costume.cpp" > "$OUT/costume_skip.inc"
grep -c "skipCelLines" "$OUT/costume_skip.inc"
for CPU in 68020 68000; do
	# same defines and optimisation as the release build
	FLAGS="-m$CPU -msoft-float -mcrt=nix20 -Os -fomit-frame-pointer -std=gnu++11 -DHAVE_CONFIG_H -DAMIGAAGA -DENABLE_SCUMM=STATIC_PLUGIN -DSCUMM_OPTIMISED_CODE -DRELEASE_BUILD -DNDEBUG -I$OUT -I$BUILD -I$SRC -I$SRC/engines"
	if [ $CPU = 68020 ]; then
		m68k-amigaos-gcc -m68020 -c "$SRC/engines/scumm/amigaaga-costume.S" -o "$OUT/column.o"
		m68k-amigaos-g++ $FLAGS "$HERE/costume_clip_test.cpp" \
			"$SRC/engines/scumm/base-costume-optimised.cpp" "$OUT/column.o" -o "$OUT/clip$CPU"
	else
		m68k-amigaos-g++ $FLAGS -DAMIGAAGA_COSTUME_C_ONLY "$HERE/costume_clip_test.cpp" \
			"$SRC/engines/scumm/base-costume-optimised.cpp" -o "$OUT/clip$CPU"
	fi
	echo "== $CPU"
	(cd "$OUT" && vamos -C 68020 -m 8192 clip$CPU "$LIMBS") || FAILED=1
done
exit ${FAILED:-0}

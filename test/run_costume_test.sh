#!/bin/bash
# AMIGAAGA scaled costume decoding vs the original one, under vamos.
# usage: run_costume_test.sh <scummvm source> <amigaaga build dir> [cases] [speed loops]
# <scummvm source> is the patched tree (amigaaga-costume-scaled.h from src/).
# Builds the test twice: 68020 with amigaaga-costume.S, 68000 with the C
# version of the column loop.
# needs m68k-amigaos-g++ in PATH and vamos (amitools)
set -e
SRC=$1; BUILD=$2; CASES=${3:-2000}; LOOPS=${4:-200}
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
# the four original functions, from Scaled_Mode0 to the end of Scaled_Mode1_SMask,
# without the AMIGAAGA shortcut
awk '/^void ByleRLEDecode_Scaled_Mode0\(/{p=1} p{print} p && /^void ByleRLEDecode_Scaled_Mode3\(/{exit}' \
	"$SRC/engines/scumm/base-costume-optimised.cpp" |
	sed '/^void ByleRLEDecode_Scaled_Mode3(/d' |
	awk '/^#ifdef AMIGAAGA/{skip=1; next} skip && /^#endif/{skip=0; next} !skip{print}' |
	grep -v -e '^#ifndef USE_M68K_COSTUME_ASM' -e '^#endif' > "$OUT/costume_ref.inc"
grep -c "^void ByleRLEDecode_Scaled" "$OUT/costume_ref.inc"
for CPU in 68020 68000; do
	# same defines and optimisation as the release build
	FLAGS="-m$CPU -msoft-float -mcrt=nix20 -Os -fomit-frame-pointer -std=gnu++11 -DHAVE_CONFIG_H -DAMIGAAGA -DENABLE_SCUMM=STATIC_PLUGIN -DSCUMM_OPTIMISED_CODE -DRELEASE_BUILD -DNDEBUG -I$OUT -I$BUILD -I$SRC -I$SRC/engines"
	if [ $CPU = 68020 ]; then
		m68k-amigaos-gcc -m68020 -c "$SRC/engines/scumm/amigaaga-costume.S" -o "$OUT/column.o"
		m68k-amigaos-g++ $FLAGS -DUSE_AMIGAAGA_COSTUME_ASM "$HERE/costume_test.cpp" "$OUT/column.o" -o "$OUT/costume$CPU"
	else
		m68k-amigaos-g++ $FLAGS -DAMIGAAGA_COSTUME_C_ONLY "$HERE/costume_test.cpp" -o "$OUT/costume$CPU"
	fi
	echo "== $CPU"
	(cd "$OUT" && vamos -C 68020 -m 8192 costume$CPU "$CASES" "$LOOPS")
done

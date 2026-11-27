#!/bin/bash
# Builds ScummVM 2026.4.0 for classic AmigaOS 3.x / AGA (68020, no FPU).
#
# Usage: ./build.sh [WORKDIR]     (default: ./work)
# Needs: the toolchain from ./toolchain.sh, curl, unzip, make, python3, g++ (C++17).
# Result: WORKDIR/dist/ScummVM-AGA/ (the executables of varianti.txt, data/,
# docs, sources), WORKDIR/dist/ScummVM-AGA-2026.4.0.lha (the same with
# Workbench icons), WORKDIR/dist/ScummVM-AGA-2026.4.0-ADF.zip (installation
# floppies of ScummVM and ScummVM-v7) and one ScummVM-AGA-2026.4.0-<set>-ADF.zip
# per add-on executable (ScummVM-Sierra, ScummVM-Fantasy, ...)
set -euo pipefail

HERE=$(dirname "$(realpath "$0")")
WORK=$(realpath -m "${1:-./work}")
VERSION=2026.4.0
URL=https://downloads.scummvm.org/frs/scummvm/$VERSION/scummvm-$VERSION.zip
SHA256=575fef37a3358c09c7a54d6a585de51bc306ede7232bdf7139911f1a2a7c99ad
TC=${TOOLCHAIN:-$WORK/toolchain/opt/m68k-amigaos}
SRC=$WORK/scummvm-$VERSION
BUILD=$WORK/build-aga
JOBS=${JOBS:-$(nproc)}

[ -x "$TC/bin/m68k-amigaos-g++" ] || "$HERE/toolchain.sh" "$WORK"
export PATH=$TC/bin:$PATH

# 1. Sources: official release + our backend + core patch
if [ ! -d "$SRC" ]; then
	mkdir -p "$WORK"
	[ -f "$WORK/scummvm-$VERSION.zip" ] || curl -fL -o "$WORK/scummvm-$VERSION.zip" "$URL"
	# the official sources, exactly those of the release (NOTICE.md)
	echo "$SHA256  $WORK/scummvm-$VERSION.zip" | sha256sum -c --quiet || {
		echo "scummvm-$VERSION.zip: checksum SHA-256 diverso da quello dei sorgenti ufficiali" >&2
		exit 1
	}
	unzip -q "$WORK/scummvm-$VERSION.zip" -d "$WORK"
	cp -r "$HERE/src/." "$SRC/"
	(cd "$SRC" && patch -p1 < "$HERE/patches/scummvm-$VERSION-amigaaga.patch")
fi

# 2. Configure and build the executables of varianti.txt (68020 soft-float,
#    libnix): build-aga: SCUMM v0-v6 (ScummVM), build-v7: + v7 (ScummVM-v7,
#    FT/The Dig), build-sierra: SCI, AGI, DGDS (ScummVM-Sierra), ...
export CXXFLAGS="-m68020 -msoft-float -mcrt=nix20 -Uamiga -Uamigaos -Uamigaos3 -Umc68000 -Umc68020"
export LDFLAGS="-m68020 -msoft-float -mcrt=nix20"
export ASFLAGS="-m68020"

build_variant() {
	local dir="$WORK/build-$1" engines="$2"
	mkdir -p "$dir"
	cd "$dir"
	if [ ! -f config.mk ] || [ "$(cat engines.stamp 2>/dev/null)" != "$engines" ]; then
		"$SRC/configure" --host=m68k-amigaos --backend=amigaaga --enable-release \
			--disable-all-engines --enable-engine="$engines" \
			--disable-highres --disable-16bit --disable-mt32emu --disable-fluidsynth \
			--disable-translation --disable-detection-full --disable-cloud --disable-libcurl \
			--disable-sdlnet --disable-tts --disable-bink --disable-png --disable-jpeg --disable-gif \
			--disable-freetype2 --disable-mad --disable-vorbis --disable-flac --disable-theoradec \
			--disable-mpeg2 --disable-faad --opengl-mode=none --disable-system-dialogs \
			--disable-eventrecorder --disable-zlib
		echo "$engines" > engines.stamp
	fi
	make -j"$JOBS"
}

# varianti.txt: <dir> <executable> <floppy set> <engines> <data files> <description>
variants() { grep -v '^[[:space:]]*\(#\|$\)' "$HERE/varianti.txt"; }
while read -r dir exe set engines data desc; do
	build_variant "$dir" "$engines"
done < <(variants)

# 3. Package: the executables, the engines' data files, docs and the
#    corresponding sources (GPL)
cd "$WORK/build-aga"
make amigaagadist
rm -rf "$WORK/dist"
mkdir -p "$WORK/dist"
cp -r ScummVM-AGA "$WORK/dist/"
DIST="$WORK/dist/ScummVM-AGA"
mkdir -p "$DIST/data"
while read -r dir exe set engines data desc; do
	if [ "$dir" != aga ]; then
		m68k-amigaos-strip -o "$DIST/$exe" "$WORK/build-$dir/scummvm"
		chmod +x "$DIST/$exe"
	fi
	[ "$data" = - ] && continue
	for f in ${data//,/ }; do
		cp "$SRC/dists/engine-data/$f" "$DIST/data/"
	done
done < <(variants)
# LEGGIMI in ISO-8859-1 (the Amiga character set)
if [ -f "$HERE/dist-files/LEGGIMI.txt" ]; then
	iconv -f UTF-8 -t ISO-8859-1 "$HERE/dist-files/LEGGIMI.txt" > "$DIST/LEGGIMI.txt"
fi
cp "$HERE/tools/ogg2wav.sh" "$DIST/"
mkdir -p "$DIST/Sorgenti" "$DIST/Sorgenti/convertitore"
cp -r "$HERE/patches" "$HERE/src" "$HERE/installer" "$HERE/build.sh" "$HERE/toolchain.sh" "$HERE/varianti.txt" "$HERE/README.md" \
	"$HERE/LICENSE" "$HERE/NOTICE.md" "$DIST/Sorgenti/"
cp -r "$HERE/convertitore/src" "$HERE/convertitore/tools" "$HERE/convertitore/win32" "$HERE/convertitore/third_party" \
	"$HERE/convertitore/build.sh" "$HERE/convertitore/README.md" "$DIST/Sorgenti/convertitore/"

# 4. Release files: LHA archive with Workbench icons and installation
#    floppies (ADF) with the "Installa" program (installer/installa.c)
m68k-amigaos-gcc -mcrt=nix20 -Os -Wall -fomit-frame-pointer -Wl,-u,___stkswap -s \
	-o "$WORK/Installa" "$HERE/installer/installa.c"
S="$HERE/convertitore/src"
g++ -std=c++17 -O2 -o "$WORK/scummvm-aga-dist" "$S/util.cpp" "$S/lha.cpp" "$S/ffs.cpp" "$S/icon.cpp" "$S/dist.cpp"
"$WORK/scummvm-aga-dist" "$DIST" "$WORK/dist" --version "$VERSION" --installer "$WORK/Installa" --variants "$HERE/varianti.txt"
python3 -I - "$WORK/dist" "$VERSION" <<'PYEOF'
import collections, glob, os, re, sys, zipfile
out, version = sys.argv[1], sys.argv[2]
# ScummVM-AGA-V-discoN.adf (base set), ScummVM-AGA-V-<set>-discoN.adf (add-ons)
sets = collections.defaultdict(list)
for a in sorted(glob.glob(os.path.join(out, 'ScummVM-AGA-%s-*disco*.adf' % version))):
	m = re.match(r'ScummVM-AGA-%s-(?:(.+)-)?disco\d+\.adf$' % re.escape(version), os.path.basename(a))
	if m:
		sets[m.group(1)].append(a)
for name, adfs in sets.items():
	zname = 'ScummVM-AGA-%s%s-ADF.zip' % (version, '-' + name if name else '')
	with zipfile.ZipFile(os.path.join(out, zname), 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
		for a in sorted(adfs, key=lambda p: int(re.search(r'disco(\d+)', p).group(1))):
			z.write(a, os.path.basename(a))
PYEOF
ls -la "$WORK/dist" "$DIST"

#!/bin/bash
# ScummVM 2026.4.0 for AmigaOS 3.x AGA, 68020 without FPU.
#
# usage: ./build.sh [WORKDIR]          (default ./work)
# needs curl, unzip, make, python3, a C++17 g++ and the toolchain
# (./toolchain.sh, run if it's missing; TOOLCHAIN=<m68k-amigaos prefix> to
# use another one).  JOBS=n for make -j, default nproc.
# gives, in WORKDIR/dist:
#   ScummVM-AGA/                         variants.txt executables, data/, docs, sources
#   ScummVM-AGA-2026.4.0.lha             the same with WB icons
#   ScummVM-AGA-2026.4.0-ADF.zip         install floppies, ScummVM + ScummVM-v7
#   ScummVM-AGA-2026.4.0-<set>-ADF.zip   one per add-on (ScummVM-Sierra, ScummVM-Fantasy, ...)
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

# 1. sources: release zip, our backend (src/) on top, then the core patch
if [ ! -d "$SRC" ]; then
	mkdir -p "$WORK"
	[ -f "$WORK/scummvm-$VERSION.zip" ] || curl -fL -o "$WORK/scummvm-$VERSION.zip" "$URL"
	# has to be the untouched release zip, see NOTICE.md
	echo "$SHA256  $WORK/scummvm-$VERSION.zip" | sha256sum -c --quiet || {
		echo "scummvm-$VERSION.zip: SHA-256 checksum differs from the official sources" >&2
		exit 1
	}
	unzip -q "$WORK/scummvm-$VERSION.zip" -d "$WORK"
	cp -r "$HERE/src/." "$SRC/"
	(cd "$SRC" && patch -p1 < "$HERE/patches/scummvm-$VERSION-amigaaga.patch")
fi

# 2. one configure + make per variants.txt line, in WORK/build-<dir>
#    (build-aga = ScummVM, build-v7 = ScummVM-v7, ...), 68020 soft-float, libnix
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

# variants.txt: <dir> <executable> <floppy set> <engines> <data files> <description>
variants() { grep -v '^[[:space:]]*\(#\|$\)' "$HERE/variants.txt"; }

# what the About dialog shows of this port, in amigaaga-release.h: the release
# number, from the first heading of CHANGELOG.md ("## 2026.4.0-aga8 (2026-12-12)";
# "(not released yet)" there makes it a test build), and the executables with
# their games, from variants.txt
REL_LINE=$(grep -m 1 '^## ' "$HERE/CHANGELOG.md" | tr -d '\r' || true)
REL=$(printf '%s\n' "$REL_LINE" | sed -n "s/^## $VERSION-aga\([0-9][0-9]*\(\.[0-9][0-9]*\)\{0,1\}\) (\(.*\)) *\$/\1 \3/p")
[ -n "$REL" ] || { echo "CHANGELOG.md: the first heading is '$REL_LINE', not '## $VERSION-agaN (date)' or '## $VERSION-agaN.M (date)'" >&2; exit 1; }
REL_NUM=${REL%% *}
REL_NOTE=""
if [ "${REL#* }" = "not released yet" ]; then REL_NOTE=" (test build)"; fi
REL_EXES=$(variants | while read -r dir exe set engines data desc; do printf '%s - %s\\n' "$exe" "$desc"; done | sed 's/"/\\"/g')
REL_H=$SRC/backends/platform/amigaaga/amigaaga-release.h
REL_TEXT=$(printf '/* written by build.sh from CHANGELOG.md and variants.txt */\n#define AMIGAAGA_RELEASE "%s"\n#define AMIGAAGA_RELEASE_NOTE "%s"\n#define AMIGAAGA_EXECUTABLES "%s"' \
	"$REL_NUM" "$REL_NOTE" "${REL_EXES%\\n}")
# rewritten only when it changes, so that make rebuilds the About only then
if [ "$(cat "$REL_H" 2>/dev/null)" != "$REL_TEXT" ]; then printf '%s\n' "$REL_TEXT" > "$REL_H"; fi
echo "About dialog: release $REL_NUM$REL_NOTE"

while read -r dir exe set engines data desc; do
	build_variant "$dir" "$engines"
done < <(variants)

# 3. dist drawer: executables, engine data files, docs and the sources (GPL)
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
# README as ISO-8859-1 for the Amiga
iconv -f UTF-8 -t ISO-8859-1 "$HERE/dist-files/README-AGA.txt" > "$DIST/README-AGA.txt"
cp "$HERE/tools/ogg2wav.sh" "$DIST/"
mkdir -p "$DIST/Source" "$DIST/Source/converter"
cp -r "$HERE/patches" "$HERE/src" "$HERE/installer" "$HERE/dist-files" "$HERE/tools" "$HERE/build.sh" "$HERE/toolchain.sh" \
	"$HERE/variants.txt" "$HERE/README.md" "$HERE/CHANGELOG.md" "$HERE/LICENSE" "$HERE/NOTICE.md" "$DIST/Source/"
cp -r "$HERE/converter/src" "$HERE/converter/tools" "$HERE/converter/win32" "$HERE/converter/third_party" \
	"$HERE/converter/build.sh" "$HERE/converter/README.md" "$DIST/Source/converter/"

# 4. release files.  scummvm-aga-dist writes the .lha with WB icons and the
#    ADFs (Install-ScummVM from installer/install.c on disk 1), the python
#    below zips the ADFs, one zip per floppy set
m68k-amigaos-gcc -mcrt=nix20 -Os -Wall -fomit-frame-pointer -Wl,-u,___stkswap -s \
	-o "$WORK/Install-ScummVM" "$HERE/installer/install.c"
S="$HERE/converter/src"
g++ -std=c++17 -O2 -o "$WORK/scummvm-aga-dist" "$S/util.cpp" "$S/lha.cpp" "$S/ffs.cpp" "$S/icon.cpp" "$S/dist.cpp"
"$WORK/scummvm-aga-dist" "$DIST" "$WORK/dist" --version "$VERSION" --installer "$WORK/Install-ScummVM" --variants "$HERE/variants.txt"
python3 -I - "$WORK/dist" "$VERSION" <<'PYEOF'
import collections, glob, os, re, sys, zipfile
out, version = sys.argv[1], sys.argv[2]
# ScummVM-AGA-V-diskN.adf (base set), ScummVM-AGA-V-<set>-diskN.adf (add-ons)
sets = collections.defaultdict(list)
for a in sorted(glob.glob(os.path.join(out, 'ScummVM-AGA-%s-*disk*.adf' % version))):
	m = re.match(r'ScummVM-AGA-%s-(?:(.+)-)?disk\d+\.adf$' % re.escape(version), os.path.basename(a))
	if m:
		sets[m.group(1)].append(a)
for name, adfs in sets.items():
	zname = 'ScummVM-AGA-%s%s-ADF.zip' % (version, '-' + name if name else '')
	with zipfile.ZipFile(os.path.join(out, zname), 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
		for a in sorted(adfs, key=lambda p: int(re.search(r'disk(\d+)', p).group(1))):
			z.write(a, os.path.basename(a))
PYEOF
ls -la "$WORK/dist" "$DIST"

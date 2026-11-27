#!/bin/bash
# Builds ScummVM-AGA Convertitore.
#
# Usage: ./build.sh <ScummVM-AGA folder> [outdir]
#   <ScummVM-AGA folder>: the package made by ../build.sh (work/dist/ScummVM-AGA),
#   embedded in the program and copied onto the HDF disks.
# Result: outdir/ScummVM-AGA-Convertitore.exe (Windows, mingw-w64)
#         outdir/scummvm-aga-conv (Linux, used by the tests)
# Needs: g++, x86_64-w64-mingw32-g++, zlib (zlib1g-dev, libz-mingw-w64-dev), python3.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
PKG=$(realpath "${1:?cartella ScummVM-AGA}")
OUT=$(realpath -m "${2:-$HERE/out}")
mkdir -p "$OUT"
OBJ=$(mktemp -d)
trap 'rm -rf "$OBJ"' EXIT

# Package zip (deflate), with the ScummVM-AGA folder at the top. Without the
# sources (Sorgenti/, not copied onto the HDF disks: the converter's own
# sources are in its distribution) and the shell scripts.
python3 -I - "$PKG" "$OBJ/payload.zip" <<'EOF'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(dst, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for root, dirs, files in os.walk(src):
        if root == src:
            dirs[:] = [d for d in dirs if d != 'Sorgenti']
        dirs.sort()
        for f in sorted(files):
            if f.endswith('.sh'):
                continue
            p = os.path.join(root, f)
            z.write(p, os.path.join('ScummVM-AGA', os.path.relpath(p, src)))
EOF

SRCS="util source audio sou rebuild kapl lha ffs icon games convert payload"
build() {	# build <cxx> <cc> <suffix> <extra flags> <output> <main sources...>
	local cxx=$1 cc=$2 sfx=$3 flags=$4 out=$5; shift 5
	local objs=""
	for s in $SRCS; do
		$cxx -std=c++17 -O2 -Wall -Wextra $flags -c "$HERE/src/$s.cpp" -o "$OBJ/$s$sfx.o"
		objs="$objs $OBJ/$s$sfx.o"
	done
	$cc -O2 $flags -c "$HERE/src/third_party_impl.c" -o "$OBJ/tp$sfx.o"
	$cxx $flags -c -DPAYLOAD_ZIP="\"$OBJ/payload.zip\"" "$HERE/src/payload.S" -o "$OBJ/payloadbin$sfx.o"
	local mains=""
	for m in "$@"; do
		$cxx -std=c++17 -O2 -Wall -Wextra $flags -c "$m" -o "$OBJ/$(basename "$m" .cpp)$sfx.o"
		mains="$mains $OBJ/$(basename "$m" .cpp)$sfx.o"
	done
	echo "$objs $OBJ/tp$sfx.o $OBJ/payloadbin$sfx.o $mains"
}

# Linux command line version (tests)
objs=$(build g++ gcc .lx "" "$OUT/scummvm-aga-conv" "$HERE/src/cli.cpp")
g++ -o "$OUT/scummvm-aga-conv" $objs -lz

# Windows: window (default) and command line in the same exe
if command -v x86_64-w64-mingw32-g++ >/dev/null && [ -f "$HERE/win32/gui.cpp" ]; then
	x86_64-w64-mingw32-windres -I "$HERE/win32" "$HERE/win32/app.rc" -O coff -o "$OBJ/app.res.o"
	objs=$(build x86_64-w64-mingw32-g++ x86_64-w64-mingw32-gcc .w "-DUNICODE -D_UNICODE" "$OUT/x.exe" "$HERE/win32/gui.cpp")
	x86_64-w64-mingw32-g++ -static -mwindows -municode -o "$OUT/ScummVM-AGA-Convertitore.exe" $objs "$OBJ/app.res.o" \
		-lz -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid
	x86_64-w64-mingw32-strip "$OUT/ScummVM-AGA-Convertitore.exe"
fi
ls -la "$OUT"

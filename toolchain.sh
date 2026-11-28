#!/bin/bash
# m68k-amigaos cross toolchain (GCC 16, NDK 3.2, libnix) out of the
# amigadev/crosstools:m68k-amigaos Docker image.  No container is run, the
# image is only pulled, saved and unpacked.  Binaries run on recent x86_64
# Linux (tested on Ubuntu 24.04).
#
# usage: ./toolchain.sh [WORKDIR]     (default ./work)
# IMAGE=<image@sha256:...> picks another or a pinned image.
# needs a running docker daemon and python3
# gives WORKDIR/toolchain/opt/m68k-amigaos/bin/m68k-amigaos-g++
set -euo pipefail

WORK=$(realpath -m "${1:-./work}")
IMAGE=${IMAGE:-amigadev/crosstools:m68k-amigaos}
DEST="$WORK/toolchain"

if [ -x "$DEST/opt/m68k-amigaos/bin/m68k-amigaos-g++" ]; then
	echo "Toolchain already present in $DEST"
	exit 0
fi

mkdir -p "$WORK/image" "$DEST"
docker info >/dev/null 2>&1 || { echo "The Docker daemon is not running (try: sudo dockerd &)"; exit 1; }
docker pull "$IMAGE"
# saved through a local tag, so that a pinned image@digest works too
docker tag "$IMAGE" scummvm-aga-toolchain:tmp
docker save scummvm-aga-toolchain:tmp -o "$WORK/image/image.tar"
docker rmi scummvm-aga-toolchain:tmp >/dev/null
tar -xf "$WORK/image/image.tar" -C "$WORK/image"

# all layers in manifest order, only opt/m68k-amigaos out of each
python3 -I - "$WORK/image" "$DEST" <<'PY'
import json, sys, tarfile, os
img, dest = sys.argv[1], sys.argv[2]
manifest = json.load(open(os.path.join(img, "manifest.json")))
for layer in manifest[0]["Layers"]:
    with tarfile.open(os.path.join(img, layer)) as t:
        members = [m for m in t.getmembers() if m.name.startswith(("opt/m68k-amigaos", "./opt/m68k-amigaos"))]
        t.extractall(dest, members=members, filter="tar")
PY

"$DEST/opt/m68k-amigaos/bin/m68k-amigaos-g++" --version | head -1
rm -rf "$WORK/image"

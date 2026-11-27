#!/bin/bash
# Host unit test of the C chunky-to-planar converter (see c2p_test.cpp).
# The backend header is replaced by a stub so that the file builds without
# the ScummVM tree.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
TMP=$(mktemp -d)
mkdir -p "$TMP/backends/graphics/amigaaga"
cat > "$TMP/backends/graphics/amigaaga/amigaaga-c2p.h" <<'H'
#include <cstdint>
typedef uint8_t byte;
typedef uint32_t uint32;
namespace AmigaAGA {
void c2pRect(const byte *, int, byte *const[8], int, int, int, int, int);
void c2pBlock(const byte *, int, byte *const[8], int, int, int, int, int);
}
H
g++ -O2 -I"$TMP" -o "$TMP/c2p_test" "$HERE/c2p_test.cpp" \
	"$HERE/../src/backends/graphics/amigaaga/amigaaga-c2p.cpp"
"$TMP/c2p_test"
rm -rf "$TMP"

#!/bin/bash
# host test: the soft IEEE single mul/div (KS 3.1 mathieeesingbas bug
# workaround) has to match the host FPU bit for bit
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
TMP=$(mktemp -d)
sed -e 's|#include "backends/platform/amigaaga/amigaaga-mathfix.h"||' \
	"$HERE/../src/backends/platform/amigaaga/amigaaga-mathfix.cpp" > "$TMP/mathfix.cpp"
g++ -O2 -o "$TMP/sfmath_test" "$HERE/sfmath_test.cpp" "$TMP/mathfix.cpp"
"$TMP/sfmath_test"
rm -rf "$TMP"

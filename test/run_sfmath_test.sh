#!/bin/bash
# Host test: the software IEEE single precision mul/div used to work around
# the Kickstart 3.1 mathieeesingbas bug must match the host FPU bit for bit.
set -euo pipefail
HERE=$(dirname "$(realpath "$0")")
TMP=$(mktemp -d)
sed -e 's|#include "backends/platform/amigaaga/amigaaga-mathfix.h"||' \
	"$HERE/../src/backends/platform/amigaaga/amigaaga-mathfix.cpp" > "$TMP/mathfix.cpp"
g++ -O2 -o "$TMP/sfmath_test" "$HERE/sfmath_test.cpp" "$TMP/mathfix.cpp"
"$TMP/sfmath_test"
rm -rf "$TMP"

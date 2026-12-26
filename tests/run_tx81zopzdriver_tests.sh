#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="${TMPDIR:-/tmp}/tx81zopzdriver_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/src/tx81zvoice.cpp" "$ROOT/src/tx81zvoiceext.cpp" "$ROOT/src/tx81zperformance.cpp" \
    "$ROOT/src/tx81zopzdriver.cpp" "$ROOT/tests/tx81zopzdriver_test.cpp" \
    -o "$BIN"
"$BIN"
echo "TX81Z OPZ driver tests passed"

#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="${TMPDIR:-/tmp}/tx81zvoice_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/src/tx81zvoice.cpp" "$ROOT/src/tx81zvoiceext.cpp" "$ROOT/tests/tx81zvoice_test.cpp" \
    -o "$BIN"
"$BIN"
echo "TX81Z voice tests passed"

#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="${TMPDIR:-/tmp}/tx81zvoiceext_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/src/tx81zvoiceext.cpp" "$ROOT/tests/tx81zvoiceext_test.cpp" \
    -o "$BIN"
"$BIN"
echo "TX81Z extended voice tests passed"

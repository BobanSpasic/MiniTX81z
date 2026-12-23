#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="${TMPDIR:-/tmp}/tx81zperformance_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/src/tx81zperformance.cpp" "$ROOT/tests/tx81zperformance_test.cpp" \
    -o "$BIN"
"$BIN"
echo "TX81Z performance tests passed"

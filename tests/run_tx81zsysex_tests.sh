#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="${TMPDIR:-/tmp}/tx81zsysex_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/src/tx81zsysex.cpp" "$ROOT/tests/tx81zsysex_test.cpp" \
    -o "$BIN"
"$BIN"
echo "TX81Z SysEx tests passed"

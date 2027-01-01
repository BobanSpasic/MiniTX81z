#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN=$(mktemp)
trap 'rm -f "$BIN"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror -I"$ROOT/src" \
    "$ROOT/tests/tx81zdelayrefreshbank_test.cpp" -o "$BIN"
"$BIN"
echo "Firmware Delay per-chip refresh bank tests passed"

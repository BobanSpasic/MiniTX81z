#!/bin/sh
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
BIN="$(mktemp)"
trap 'rm -f "$BIN"' EXIT
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror "$ROOT/tests/tx81zdelayopzregister_test.cpp" -o "$BIN"
"$BIN"
echo "Firmware Delay OPZ register tests passed"

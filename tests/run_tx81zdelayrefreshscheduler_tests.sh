#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/tests/tx81zdelayrefreshscheduler_test.cpp" \
  -o "$TMPDIR/tx81zdelayrefreshscheduler_test"
"$TMPDIR/tx81zdelayrefreshscheduler_test"

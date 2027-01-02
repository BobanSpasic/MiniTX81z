#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror -I"$ROOT/src" \
  "$ROOT/src/tx81zvoice.cpp" "$ROOT/src/tx81zvoiceext.cpp" \
  "$ROOT/src/tx81zperformance.cpp" \
  "$ROOT/tests/tx81zdelayvoicesnapshot_test.cpp" \
  -o "$TMPDIR/tx81zdelayvoicesnapshot_test"
"$TMPDIR/tx81zdelayvoicesnapshot_test"

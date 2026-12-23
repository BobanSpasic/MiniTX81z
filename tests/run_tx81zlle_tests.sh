#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
LLE="$ROOT/YM2414-LLE"
if [ ! -f "$LLE/opz_lle.c" ] || [ ! -f "$LLE/opz_lle.h" ]; then
    echo "YM2414-LLE submodule is missing; run git submodule update --init YM2414-LLE" >&2
    exit 1
fi
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
${CC:-cc} -std=c99 -Wall -Wextra -I"$LLE" -c "$LLE/opz_lle.c" -o "$TMP/opz_lle.o"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    -I"$ROOT/tests/mocks" -I"$LLE" -I"$ROOT/src" \
    -c "$ROOT/src/tx81zlle.cpp" -o "$TMP/tx81zlle.o"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    -I"$ROOT/tests/mocks" -I"$LLE" -I"$ROOT/src" \
    -c "$ROOT/tests/tx81zlle_test.cpp" -o "$TMP/test.o"
${CXX:-c++} "$TMP/opz_lle.o" "$TMP/tx81zlle.o" "$TMP/test.o" -o "$TMP/test"
"$TMP/test"
echo "TX81Z LLE wrapper smoke test passed"

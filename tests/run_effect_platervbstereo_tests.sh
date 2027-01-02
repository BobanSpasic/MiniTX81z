#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
${CXX:-c++} -std=c++11 -Wall -Wextra \
    -I"$ROOT/tests/mocks" -I"$ROOT/src" \
    "$ROOT/src/effect_platervbstereo.cpp" \
    "$ROOT/tests/effect_platervbstereo_test.cpp" -o "$TMP/effect_test"
"$TMP/effect_test"
echo "Stereo plate reverb tests passed"

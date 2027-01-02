#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
${CXX:-c++} -std=c++11 -Wall -Wextra \
    -I"$ROOT/tests/mixer_mocks" -I"$ROOT/src" \
    "$ROOT/tests/effect_mixer_stereo_test.cpp" -o "$TMP/mixer_test"
"$TMP/mixer_test"
echo "Stereo mixer tests passed"

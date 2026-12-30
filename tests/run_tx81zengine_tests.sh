#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="${TMPDIR:-/tmp}/tx81zengine_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror -I"$ROOT/tests/mocks" \
    "$ROOT/src/tx81zsysex.cpp" "$ROOT/src/tx81zvoice.cpp" \
    "$ROOT/src/tx81zvoiceext.cpp" \
    "$ROOT/src/tx81zperformance.cpp" \
    "$ROOT/src/tx81zopzdriver.cpp" "$ROOT/src/tx81zengine.cpp" \
    "$ROOT/tests/tx81zengine_test.cpp" -o "$BIN"
"$BIN"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zmonohistory_test.cpp" -o "${TMPDIR:-/tmp}/tx81zmonohistory_test"
"${TMPDIR:-/tmp}/tx81zmonohistory_test"
${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zalloccontext_test.cpp" -o "${TMPDIR:-/tmp}/tx81zalloccontext_test"
"${TMPDIR:-/tmp}/tx81zalloccontext_test"
echo "TX81Z engine tests passed"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror "$ROOT/tests/tx81zsustain_test.cpp" -o "${TMPDIR:-/tmp}/tx81zsustain_test"
"${TMPDIR:-/tmp}/tx81zsustain_test"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zsustainrelease_test.cpp" -o "${TMPDIR:-/tmp}/tx81zsustainrelease_test"
"${TMPDIR:-/tmp}/tx81zsustainrelease_test"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zfirmwarenotequeue_test.cpp" -o "${TMPDIR:-/tmp}/tx81zfirmwarenotequeue_test"
"${TMPDIR:-/tmp}/tx81zfirmwarenotequeue_test"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zfirmwareslotwindow_test.cpp" -o "${TMPDIR:-/tmp}/tx81zfirmwareslotwindow_test"
"${TMPDIR:-/tmp}/tx81zfirmwareslotwindow_test"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zfirmwareordinaryslots_test.cpp" -o "${TMPDIR:-/tmp}/tx81zfirmwareordinaryslots_test"
"${TMPDIR:-/tmp}/tx81zfirmwareordinaryslots_test"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/src/tx81zvoice.cpp" "$ROOT/src/tx81zvoiceext.cpp" \
    "$ROOT/src/tx81zperformance.cpp" \
    "$ROOT/tests/tx81zfirmwareopzkey_test.cpp" -o "${TMPDIR:-/tmp}/tx81zfirmwareopzkey_test"
"${TMPDIR:-/tmp}/tx81zfirmwareopzkey_test"

${CXX:-c++} -std=c++11 -Wall -Wextra -Werror \
    "$ROOT/tests/tx81zfirmwareopzbus_test.cpp" -o "${TMPDIR:-/tmp}/tx81zfirmwareopzbus_test"
"${TMPDIR:-/tmp}/tx81zfirmwareopzbus_test"

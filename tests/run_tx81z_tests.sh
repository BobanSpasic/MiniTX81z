#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
sh "$ROOT/run_tx81zsysex_tests.sh"
sh "$ROOT/run_tx81zvoice_tests.sh"
sh "$ROOT/run_tx81zvoiceext_tests.sh"
sh "$ROOT/run_tx81zperformance_tests.sh"
sh "$ROOT/run_tx81zlle_tests.sh"
sh "$ROOT/run_tx81zopzdriver_tests.sh"
sh "$ROOT/run_tx81zengine_tests.sh"
sh "$ROOT/run_tx81zdelayrefreshscheduler_tests.sh"
sh "$ROOT/run_tx81zdelaynotehistory_tests.sh"
sh "$ROOT/run_tx81zdelayaccumulator_tests.sh"
sh "$ROOT/run_usbmidisysexassembler_tests.sh"
sh "$ROOT/run_applemidisysexreassembler_tests.sh"
sh "$ROOT/run_applemidirtpmidicommandlist_tests.sh"
sh "$ROOT/run_tx81zdelaym780e_tests.sh"
sh "$ROOT/run_tx81zdelaym781e_tests.sh"
sh "$ROOT/run_tx81zdelayopzregister_tests.sh"

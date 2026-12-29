//
// tx81zalloccontext_test.cpp
//
// Regression tests for firmware-derived allocator path selection.
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include <assert.h>
#include "../src/tx81zalloccontext.h"

int main()
{
    typedef CTX81ZAllocatorContext C;
    assert(C::SelectSustainPath(false, false, 0) == C::OrdinaryNoteSlots);
    assert(C::SelectSustainPath(false, false, 1) == C::OrdinaryNoteSlots);
    assert(C::SelectSustainPath(false, true, 1) == C::OrdinaryNoteSlots);
    assert(C::SelectSustainPath(true, true, 0) == C::OrdinaryNoteSlots);
    assert(C::SelectSustainPath(true, true, 1) == C::OrdinaryNoteSlots);
    assert(C::SelectSustainPath(true, false, 0) == C::OrdinaryNoteSlots);
    assert(C::SelectSustainPath(true, false, 1) == C::MonoNoteHistory);
    assert(C::SelectSustainPath(true, false, 127) == C::MonoNoteHistory);
    return 0;
}

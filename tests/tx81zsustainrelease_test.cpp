#include "../src/tx81zsustainrelease.h"
#include <assert.h>

int main()
{
    // Ordinary M7CE3: scan the bounded instrument range, clear every
    // sustained status byte, retain pitches, and request ordinary queue work.
    CTX81ZSustainRelease::TRecord ordinary[] = {
        {60, 0x06}, // key-down, not sustained
        {62, 0x05}, // sustained + context
        {64, 0x00},
        {67, 0x85}, // sustained with high context bits
        {69, 0x01}
    };
    unsigned released[5] = {};
    CTX81ZSustainRelease::TResult result = {99, false};
    assert(CTX81ZSustainRelease::Release(
        ordinary, 5, CTX81ZSustainRelease::OrdinaryNoteSlots,
        released, 5, &result));
    assert(result.ReleasedCount == 3);
    assert(result.OrdinaryQueueUpdateRequired);
    assert(released[0] == 1 && released[1] == 3 && released[2] == 4);
    assert(ordinary[0].Note == 60 && ordinary[0].Status == 0x06);
    assert(ordinary[1].Note == 62 && ordinary[1].Status == 0);
    assert(ordinary[2].Note == 64 && ordinary[2].Status == 0);
    assert(ordinary[3].Note == 67 && ordinary[3].Status == 0);
    assert(ordinary[4].Note == 69 && ordinary[4].Status == 0);

    // Mono M7F39: F_885F examines only the first record at the instrument's
    // history base; later sustained history entries are left untouched.
    CTX81ZSustainRelease::TRecord mono[] = {
        {72, 0x05},
        {74, 0x05},
        {76, 0x01}
    };
    result.ReleasedCount = 99;
    result.OrdinaryQueueUpdateRequired = true;
    assert(CTX81ZSustainRelease::Release(
        mono, 3, CTX81ZSustainRelease::MonoNoteHistory,
        released, 3, &result));
    assert(result.ReleasedCount == 1);
    assert(!result.OrdinaryQueueUpdateRequired);
    assert(released[0] == 0);
    assert(mono[0].Note == 72 && mono[0].Status == 0);
    assert(mono[1].Status == 0x05 && mono[2].Status == 0x01);

    // No records and no transitions are valid, with no queue maintenance.
    result.ReleasedCount = 99;
    result.OrdinaryQueueUpdateRequired = true;
    assert(CTX81ZSustainRelease::Release(
        0, 0, CTX81ZSustainRelease::MonoNoteHistory,
        0, 0, &result));
    assert(result.ReleasedCount == 0 && !result.OrdinaryQueueUpdateRequired);

    // Insufficient output capacity must not partially mutate records or
    // overwrite either caller-owned output (indices and result).
    CTX81ZSustainRelease::TRecord transactional[] = {{48, 0x01}, {50, 0x01}};
    released[0] = 0xaaaa;
    released[1] = 0xbbbb;
    result.ReleasedCount = 0xcccc;
    result.OrdinaryQueueUpdateRequired = true;
    assert(!CTX81ZSustainRelease::Release(
        transactional, 2, CTX81ZSustainRelease::OrdinaryNoteSlots,
        released, 1, &result));
    assert(transactional[0].Status == 0x01 && transactional[1].Status == 0x01);
    assert(released[0] == 0xaaaa && released[1] == 0xbbbb);
    assert(result.ReleasedCount == 0xcccc && result.OrdinaryQueueUpdateRequired);

    assert(!CTX81ZSustainRelease::Release(
        transactional, 2, CTX81ZSustainRelease::OrdinaryNoteSlots,
        released, 2, 0));
    assert(!CTX81ZSustainRelease::Release(
        transactional, 2, static_cast<CTX81ZSustainRelease::EPath>(9),
        released, 2, &result));
    assert(!CTX81ZSustainRelease::Release(
        0, 1, CTX81ZSustainRelease::OrdinaryNoteSlots,
        released, 2, &result));
    // Invalid arguments also preserve every output and record byte.
    assert(transactional[0].Status == 0x01 && transactional[1].Status == 0x01);
    assert(released[0] == 0xaaaa && released[1] == 0xbbbb);
    assert(result.ReleasedCount == 0xcccc && result.OrdinaryQueueUpdateRequired);
    return 0;
}

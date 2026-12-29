#include "../src/tx81zsustainrelease.h"
#include <assert.h>


static void TestCompleteStatusByteDomain()
{
    CTX81ZSustainRelease::TRecord ordinary[256];
    unsigned released[256] = {};
    for (unsigned raw = 0; raw <= 255; ++raw)
    {
        ordinary[raw].Note = static_cast<uint8_t>(raw);
        ordinary[raw].Status = static_cast<uint8_t>(raw);
    }

    CTX81ZSustainRelease::TResult result = {99, false};
    assert(CTX81ZSustainRelease::Release(
        ordinary, 256, CTX81ZSustainRelease::OrdinaryNoteSlots,
        released, 256, &result));
    assert(result.ReleasedCount == 128);
    assert(result.OrdinaryQueueUpdateRequired);
    unsigned output = 0;
    for (unsigned raw = 0; raw <= 255; ++raw)
    {
        const bool sustained = (raw & CTX81ZSustainRelease::SustainedStatusBit) != 0;
        assert(ordinary[raw].Note == static_cast<uint8_t>(raw));
        assert(ordinary[raw].Status == (sustained ? 0 : raw));
        if (sustained)
            assert(released[output++] == raw);
    }
    assert(output == 128);

    // Mono history examines exactly its first record for every possible
    // status byte, including statuses with unrelated high bits set.
    for (unsigned raw = 0; raw <= 255; ++raw)
    {
        CTX81ZSustainRelease::TRecord mono[] = {
            {60, static_cast<uint8_t>(raw)},
            {61, 0x01}
        };
        unsigned indices[] = {0xaaaa, 0xbbbb};
        result.ReleasedCount = 99;
        result.OrdinaryQueueUpdateRequired = true;
        assert(CTX81ZSustainRelease::Release(
            mono, 2, CTX81ZSustainRelease::MonoNoteHistory,
            indices, 2, &result));
        const bool sustained = (raw & CTX81ZSustainRelease::SustainedStatusBit) != 0;
        assert(result.ReleasedCount == (sustained ? 1u : 0u));
        assert(!result.OrdinaryQueueUpdateRequired);
        assert(mono[0].Note == 60 && mono[0].Status == (sustained ? 0 : raw));
        assert(mono[1].Note == 61 && mono[1].Status == 0x01);
        if (sustained)
            assert(indices[0] == 0);
        else
            assert(indices[0] == 0xaaaa);
    }
}


static void TestMonoPathCapacityFailureIsAtomic()
{
    CTX81ZSustainRelease::TRecord mono[] = {
        {72, 0x85}, // Sustained first record.
        {74, 0x01}, // Must remain untouched: mono path scans only index zero.
        {76, 0x00}
    };
    unsigned indices[] = {0xaaaa, 0xbbbb};
    CTX81ZSustainRelease::TResult result = {0xcccc, true};

    // A zero-capacity output cannot receive the one released index.
    assert(!CTX81ZSustainRelease::Release(
        mono, 3, CTX81ZSustainRelease::MonoNoteHistory,
        0, 0, &result));
    assert(mono[0].Note == 72 && mono[0].Status == 0x85);
    assert(mono[1].Note == 74 && mono[1].Status == 0x01);
    assert(mono[2].Note == 76 && mono[2].Status == 0x00);
    assert(indices[0] == 0xaaaa && indices[1] == 0xbbbb);
    assert(result.ReleasedCount == 0xcccc && result.OrdinaryQueueUpdateRequired);

    // A null index pointer with nonzero capacity is also rejected atomically.
    assert(!CTX81ZSustainRelease::Release(
        mono, 3, CTX81ZSustainRelease::MonoNoteHistory,
        0, 1, &result));
    assert(mono[0].Status == 0x85);
    assert(result.ReleasedCount == 0xcccc && result.OrdinaryQueueUpdateRequired);

    // Exact capacity succeeds and updates only the first record.
    assert(CTX81ZSustainRelease::Release(
        mono, 3, CTX81ZSustainRelease::MonoNoteHistory,
        indices, 1, &result));
    assert(result.ReleasedCount == 1 && !result.OrdinaryQueueUpdateRequired);
    assert(indices[0] == 0);
    assert(mono[0].Note == 72 && mono[0].Status == 0);
    assert(mono[1].Note == 74 && mono[1].Status == 0x01);
    assert(mono[2].Note == 76 && mono[2].Status == 0x00);
}


static void TestNoReleaseNeedsNoIndexCapacity()
{
    CTX81ZSustainRelease::TRecord ordinary[] = {
        {48, 0x00}, {50, 0x02}, {52, 0x80}
    };
    CTX81ZSustainRelease::TRecord mono[] = {
        {60, 0x00}, {62, 0x01}
    };
    CTX81ZSustainRelease::TResult result = {0xcccc, true};

    // No sustained ordinary records: zero output capacity is sufficient.
    assert(CTX81ZSustainRelease::Release(
        ordinary, 3, CTX81ZSustainRelease::OrdinaryNoteSlots,
        0, 0, &result));
    assert(result.ReleasedCount == 0 && !result.OrdinaryQueueUpdateRequired);
    assert(ordinary[0].Status == 0x00 && ordinary[1].Status == 0x02
        && ordinary[2].Status == 0x80);

    // Mono path examines only its first record. A sustained later record
    // must not create an output requirement or trigger a mutation.
    result.ReleasedCount = 0xcccc;
    result.OrdinaryQueueUpdateRequired = true;
    assert(CTX81ZSustainRelease::Release(
        mono, 2, CTX81ZSustainRelease::MonoNoteHistory,
        0, 0, &result));
    assert(result.ReleasedCount == 0 && !result.OrdinaryQueueUpdateRequired);
    assert(mono[0].Note == 60 && mono[0].Status == 0x00);
    assert(mono[1].Note == 62 && mono[1].Status == 0x01);
}

static void TestOrdinaryExactOutputCapacityAndSentinel()
{
    CTX81ZSustainRelease::TRecord records[] = {
        {48, 0x01}, {50, 0x00}, {52, 0x81}, {55, 0x02}
    };
    unsigned indices[] = {0xaaaa, 0xbbbb, 0xcccc};
    CTX81ZSustainRelease::TResult result = {99, false};

    // Exactly two sustained records fit. The first two outputs are written
    // in scan order; the first slot beyond the declared capacity is untouched.
    assert(CTX81ZSustainRelease::Release(
        records, 4, CTX81ZSustainRelease::OrdinaryNoteSlots,
        indices, 2, &result));
    assert(result.ReleasedCount == 2 && result.OrdinaryQueueUpdateRequired);
    assert(indices[0] == 0 && indices[1] == 2 && indices[2] == 0xcccc);
    assert(records[0].Note == 48 && records[0].Status == 0);
    assert(records[1].Note == 50 && records[1].Status == 0);
    assert(records[2].Note == 52 && records[2].Status == 0);
    assert(records[3].Note == 55 && records[3].Status == 0x02);
}


int main()
{
    TestCompleteStatusByteDomain();
    TestNoReleaseNeedsNoIndexCapacity();
    TestOrdinaryExactOutputCapacityAndSentinel();
    TestMonoPathCapacityFailureIsAtomic();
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

#include "../src/tx81zmonohistory.h"
#include <assert.h>
#include <stdio.h>

static void TestCompleteStatusContextComparison()
{
    // Exhaust all pairs of 7-bit status contexts. Firmware compares only
    // bits selected by 0x7C; key-down bit 1 and bits 0/7 are not part of it.
    for (unsigned onContext = 0; onContext <= 127; ++onContext)
    {
        for (unsigned offContext = 0; offContext <= 127; ++offContext)
        {
            CTX81ZMonoNoteHistory history;
            assert(history.NoteOn(60, static_cast<uint8_t>(onContext)));
            const bool shouldMatch =
                ((onContext ^ offContext) & CTX81ZMonoNoteHistory::NoteStatusMask) == 0;
            assert(history.NoteOff(60, static_cast<uint8_t>(offContext)) == shouldMatch);
            assert(history.GetCount() == (shouldMatch ? 0u : 1u));
        }
    }

    CTX81ZMonoNoteHistory history;
    assert(!history.NoteOn(60, 0x80));
    assert(!history.NoteOff(60, 0x80));
    assert(history.GetCount() == 0);
}

static void TestDuplicatePitchReleaseOrdering()
{
    CTX81ZMonoNoteHistory history;
    // 0x04 and 0x05 belong to the same 0x7C comparison class. 0x08 is
    // a distinct class even though the pitch is identical.
    assert(history.NoteOn(60, 0x04));
    assert(history.NoteOn(60, 0x08));
    assert(history.NoteOn(60, 0x05));
    assert(history.GetCount() == 3);

    // A release in the 0x04 class consumes its oldest matching key-down,
    // not the intervening entry from another class.
    assert(history.NoteOff(60, 0x05));
    assert(history.GetCount() == 2);
    CTX81ZMonoNoteHistory::TEntry entry;
    assert(history.GetEntry(0, &entry) && entry.Status == 0x0A);
    assert(history.GetEntry(1, &entry) && entry.Status == 0x07);

    assert(history.NoteOff(60, 0x04));
    assert(history.GetCount() == 1);
    assert(history.GetEntry(0, &entry) && entry.Status == 0x0A);
    assert(history.NoteOff(60, 0x08));
    assert(history.GetCount() == 0);
}

static void TestExhaustiveDirectionAndPivotTransitions()
{
    for (unsigned first = 0; first <= 127; ++first)
    {
        for (unsigned second = 0; second <= 127; ++second)
        {
            const bool ascending = second >= first;
            for (unsigned third = 0; third <= 127; ++third)
            {
                CTX81ZMonoNoteHistory history;
                assert(history.NoteOn(static_cast<uint8_t>(first)));
                assert(history.NoteOn(static_cast<uint8_t>(second)));
                assert(history.HasDirection());
                assert(history.IsAscending() == ascending);
                assert(history.GetPivot() == first);
                assert(history.NoteOn(static_cast<uint8_t>(third)));
                const unsigned expectedPivot = ascending
                    ? (third < first ? third : first)
                    : (third > first ? third : first);
                assert(history.GetPivot() == expectedPivot);
                uint8_t priority = 0;
                assert(history.GetPriorityNote(&priority));
                const unsigned expectedPriority = ascending
                    ? (first > second ? first : second)
                    : (first < second ? first : second);
                const unsigned expectedAfterThird = ascending
                    ? (expectedPriority > third ? expectedPriority : third)
                    : (expectedPriority < third ? expectedPriority : third);
                assert(priority == expectedAfterThird);
            }
        }
    }
}
static void TestCompleteRejectedByteDomain()
{
    CTX81ZMonoNoteHistory history;
    assert(history.NoteOn(60, 0x04));
    assert(history.NoteOn(64, 0x08));
    assert(history.NoteOn(58, 0x04));
    assert(history.SetSustain(true));

    CTX81ZMonoNoteHistory::TEntry before[CTX81ZMonoNoteHistory::Capacity];
    const unsigned count = history.GetCount();
    const bool directionKnown = history.HasDirection();
    const bool ascending = history.IsAscending();
    const uint8_t pivot = history.GetPivot();
    const bool sustain = history.IsSustainEnabled();
    uint8_t priority = 0;
    assert(history.GetPriorityNote(&priority));
    for (unsigned i = 0; i < count; ++i)
        assert(history.GetEntry(i, &before[i]));

    for (unsigned raw = 128; raw <= 255; ++raw)
    {
        CTX81ZMonoNoteHistory::TReleaseResult result = {
            true, 0xA5, true, 0x5A, true
        };
        assert(!history.NoteOn(static_cast<uint8_t>(raw), 0x04));
        assert(!history.NoteOn(60, static_cast<uint8_t>(raw)));
        assert(!history.NoteOff(static_cast<uint8_t>(raw), 0x04, &result));
        assert(!history.NoteOff(60, static_cast<uint8_t>(raw), &result));

        assert(result.HadPriorityBefore && result.PriorityBefore == 0xA5
            && result.HasPriorityAfter && result.PriorityAfter == 0x5A
            && result.PriorityNoteChanged);
        assert(history.GetCount() == count);
        assert(history.HasDirection() == directionKnown);
        assert(history.IsAscending() == ascending);
        assert(history.GetPivot() == pivot);
        assert(history.IsSustainEnabled() == sustain);
        uint8_t afterPriority = 0;
        assert(history.GetPriorityNote(&afterPriority) && afterPriority == priority);
        for (unsigned i = 0; i < count; ++i)
        {
            CTX81ZMonoNoteHistory::TEntry after;
            assert(history.GetEntry(i, &after));
            assert(after.Note == before[i].Note && after.Status == before[i].Status
                && after.KeyDown == before[i].KeyDown
                && after.Sustained == before[i].Sustained
                && after.Age == before[i].Age);
        }
    }
}

static void TestSustainReleasePreservesKeyDownOrder()
{
    CTX81ZMonoNoteHistory history;
    assert(history.NoteOn(60));
    assert(history.NoteOn(64));
    assert(history.NoteOn(67));
    assert(history.NoteOn(69));
    assert(history.SetSustain(true));

    assert(history.NoteOff(60));
    assert(history.NoteOff(67));
    assert(history.GetCount() == 4);

    CTX81ZMonoNoteHistory::TEntry entry;
    assert(history.GetEntry(0, &entry));
    assert(entry.Note == 60 && !entry.KeyDown && entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) == 0);
    assert(history.GetEntry(1, &entry));
    assert(entry.Note == 64 && entry.KeyDown && !entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) != 0);
    assert(history.GetEntry(2, &entry));
    assert(entry.Note == 67 && !entry.KeyDown && entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) == 0);
    assert(history.GetEntry(3, &entry));
    assert(entry.Note == 69 && entry.KeyDown && !entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) != 0);

    assert(history.SetSustain(false));
    assert(!history.IsSustainEnabled());
    assert(history.GetCount() == 2);
    assert(history.GetEntry(0, &entry));
    assert(entry.Note == 64 && entry.KeyDown && !entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) != 0);
    assert(history.GetEntry(1, &entry));
    assert(entry.Note == 69 && entry.KeyDown && !entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) != 0);
}

static void TestFullHistoryReplacementWithSustainedExtreme()
{
    // Ascending history: the highest entry is sustained before capacity
    // replacement. The current traced policy selects the directional extreme
    // across the complete history, not only entries still key-down.
    CTX81ZMonoNoteHistory ascending;
    for (unsigned note = 40; note <= 47; ++note)
        assert(ascending.NoteOn(static_cast<uint8_t>(note)));
    assert(ascending.GetCount() == CTX81ZMonoNoteHistory::Capacity);
    assert(ascending.HasDirection() && ascending.IsAscending());
    assert(ascending.SetSustain(true));
    assert(ascending.NoteOff(47));
    assert(ascending.GetCount() == CTX81ZMonoNoteHistory::Capacity);

    CTX81ZMonoNoteHistory::TEntry entry;
    assert(ascending.GetEntry(7, &entry));
    assert(entry.Note == 47 && !entry.KeyDown && entry.Sustained);
    assert(ascending.NoteOn(50));
    assert(ascending.GetCount() == CTX81ZMonoNoteHistory::Capacity);
    bool foundSustainedExtreme = false;
    bool foundReplacement = false;
    for (unsigned i = 0; i < ascending.GetCount(); ++i)
    {
        assert(ascending.GetEntry(i, &entry));
        if (entry.Note == 47) foundSustainedExtreme = true;
        if (entry.Note == 50 && entry.KeyDown && !entry.Sustained)
            foundReplacement = true;
    }
    assert(!foundSustainedExtreme && foundReplacement);
    uint8_t priority = 0;
    assert(ascending.GetPriorityNote(&priority) && priority == 50);

    // Descending history mirrors the case: the lowest entry is sustained
    // and is the next directional replacement candidate.
    CTX81ZMonoNoteHistory descending;
    for (unsigned note = 80; note >= 73; --note)
        assert(descending.NoteOn(static_cast<uint8_t>(note)));
    assert(descending.GetCount() == CTX81ZMonoNoteHistory::Capacity);
    assert(descending.HasDirection() && !descending.IsAscending());
    assert(descending.SetSustain(true));
    assert(descending.NoteOff(73));
    assert(descending.GetEntry(7, &entry));
    assert(entry.Note == 73 && !entry.KeyDown && entry.Sustained);
    assert(descending.NoteOn(70));
    assert(descending.GetCount() == CTX81ZMonoNoteHistory::Capacity);
    bool foundSustainedLow = false;
    bool foundDescendingReplacement = false;
    for (unsigned i = 0; i < descending.GetCount(); ++i)
    {
        assert(descending.GetEntry(i, &entry));
        if (entry.Note == 73) foundSustainedLow = true;
        if (entry.Note == 70 && entry.KeyDown && !entry.Sustained)
            foundDescendingReplacement = true;
    }
    assert(!foundSustainedLow && foundDescendingReplacement);
    assert(descending.GetPriorityNote(&priority) && priority == 70);
}

static void TestSustainLatchIdempotence()
{
    CTX81ZMonoNoteHistory history;
    assert(history.NoteOn(60));
    assert(history.NoteOn(64));
    assert(history.NoteOn(67));

    // Repeating pedal-up while already up must not alter held notes.
    CTX81ZMonoNoteHistory::TEntry before[CTX81ZMonoNoteHistory::Capacity];
    for (unsigned i = 0; i < history.GetCount(); ++i)
        assert(history.GetEntry(i, &before[i]));
    uint8_t priorityBefore = 0;
    assert(history.GetPriorityNote(&priorityBefore));
    assert(history.SetSustain(false));
    assert(history.GetCount() == 3);
    for (unsigned i = 0; i < history.GetCount(); ++i)
    {
        CTX81ZMonoNoteHistory::TEntry after;
        assert(history.GetEntry(i, &after));
        assert(after.Note == before[i].Note && after.Status == before[i].Status
            && after.KeyDown == before[i].KeyDown
            && after.Sustained == before[i].Sustained
            && after.Age == before[i].Age);
    }

    assert(history.SetSustain(true));
    assert(history.NoteOff(60));
    assert(history.NoteOff(67));
    assert(history.GetCount() == 3);
    assert(history.SetSustain(true)); // Duplicate pedal-down is a no-op.

    const unsigned sustainedCount = history.GetCount();
    CTX81ZMonoNoteHistory::TEntry sustainedBefore[CTX81ZMonoNoteHistory::Capacity];
    for (unsigned i = 0; i < sustainedCount; ++i)
        assert(history.GetEntry(i, &sustainedBefore[i]));
    uint8_t sustainedPriority = 0;
    assert(history.GetPriorityNote(&sustainedPriority));
    assert(history.SetSustain(true));
    assert(history.IsSustainEnabled() && history.GetCount() == sustainedCount);
    uint8_t sustainedPriorityAfter = 0;
    assert(history.GetPriorityNote(&sustainedPriorityAfter)
        && sustainedPriorityAfter == sustainedPriority);
    for (unsigned i = 0; i < sustainedCount; ++i)
    {
        CTX81ZMonoNoteHistory::TEntry after;
        assert(history.GetEntry(i, &after));
        assert(after.Note == sustainedBefore[i].Note
            && after.Status == sustainedBefore[i].Status
            && after.KeyDown == sustainedBefore[i].KeyDown
            && after.Sustained == sustainedBefore[i].Sustained
            && after.Age == sustainedBefore[i].Age);
    }

    // First pedal-up removes the two sustained entries; another pedal-up
    // must preserve the remaining key-down record byte-for-byte.
    assert(history.SetSustain(false));
    assert(!history.IsSustainEnabled() && history.GetCount() == 1);
    CTX81ZMonoNoteHistory::TEntry heldBefore;
    assert(history.GetEntry(0, &heldBefore));
    assert(heldBefore.Note == 64 && heldBefore.KeyDown && !heldBefore.Sustained);
    assert(history.SetSustain(false));
    CTX81ZMonoNoteHistory::TEntry heldAfter;
    assert(history.GetCount() == 1 && history.GetEntry(0, &heldAfter));
    assert(heldAfter.Note == heldBefore.Note && heldAfter.Status == heldBefore.Status
        && heldAfter.KeyDown == heldBefore.KeyDown
        && heldAfter.Sustained == heldBefore.Sustained
        && heldAfter.Age == heldBefore.Age);
    assert(history.GetPriorityNote(&priorityBefore)
        && priorityBefore == heldBefore.Note);
}

static void TestSustainThenRetriggerSamePitch()
{
    CTX81ZMonoNoteHistory history;
    assert(history.NoteOn(60));
    assert(history.SetSustain(true));
    assert(history.NoteOff(60));
    assert(history.GetCount() == 1);

    CTX81ZMonoNoteHistory::TEntry entry;
    assert(history.GetEntry(0, &entry));
    assert(entry.Note == 60 && !entry.KeyDown && entry.Sustained);

    // A new Note On at the same pitch is a distinct live key-down instance.
    assert(history.NoteOn(60));
    assert(history.GetCount() == 2);
    assert(history.GetEntry(0, &entry));
    assert(entry.Note == 60 && !entry.KeyDown && entry.Sustained);
    assert(history.GetEntry(1, &entry));
    assert(entry.Note == 60 && entry.KeyDown && !entry.Sustained);

    // Pedal-up removes only the old sustained instance, not the retrigger.
    assert(history.SetSustain(false));
    assert(history.GetCount() == 1);
    assert(history.GetEntry(0, &entry));
    assert(entry.Note == 60 && entry.KeyDown && !entry.Sustained
        && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) != 0);

    // The remaining Note Off must still find and release the retriggered note.
    assert(history.NoteOff(60));
    assert(history.GetCount() == 0);
}

static void TestRejectedEventsPreserveHistory()
{
    CTX81ZMonoNoteHistory history;
    assert(history.NoteOn(60, 0x04));
    assert(history.NoteOn(64, 0x08));
    assert(history.NoteOn(58, 0x04));
    CTX81ZMonoNoteHistory::TEntry before[CTX81ZMonoNoteHistory::Capacity];
    const unsigned count = history.GetCount();
    const bool directionKnown = history.HasDirection();
    const bool ascending = history.IsAscending();
    const uint8_t pivot = history.GetPivot();
    uint8_t priority = 0;
    assert(history.GetPriorityNote(&priority));
    for (unsigned i = 0; i < count; ++i)
        assert(history.GetEntry(i, &before[i]));

    CTX81ZMonoNoteHistory::TReleaseResult result = {true, 99, true, 98, true};
    assert(!history.NoteOn(128, 0x04));
    assert(!history.NoteOn(60, 0x80));
    assert(!history.NoteOff(128, 0x04, &result));
    assert(!history.NoteOff(60, 0x80, &result));
    assert(!history.NoteOff(61, 0x04, &result));
    assert(result.HadPriorityBefore && result.PriorityBefore == 99
        && result.HasPriorityAfter && result.PriorityAfter == 98
        && result.PriorityNoteChanged);
    assert(history.GetCount() == count);
    assert(history.HasDirection() == directionKnown);
    assert(history.IsAscending() == ascending);
    assert(history.GetPivot() == pivot);
    uint8_t afterPriority = 0;
    assert(history.GetPriorityNote(&afterPriority) && afterPriority == priority);
    for (unsigned i = 0; i < count; ++i)
    {
        CTX81ZMonoNoteHistory::TEntry after;
        assert(history.GetEntry(i, &after));
        assert(after.Note == before[i].Note && after.Status == before[i].Status
            && after.KeyDown == before[i].KeyDown
            && after.Sustained == before[i].Sustained
            && after.Age == before[i].Age);
    }
}

static void TestFullHistoryExtremeTieReplacementOrder()
{
    // Equal directional extremes must resolve to the first matching entry
    // in the current compact history order (FindExtreme uses strict compare).
    CTX81ZMonoNoteHistory ascending;
    const uint8_t upNotes[8] = {40, 45, 42, 45, 43, 44, 41, 45};
    for (unsigned i = 0; i < 8; ++i)
        assert(ascending.NoteOn(upNotes[i]));
    assert(ascending.HasDirection() && ascending.IsAscending());
    assert(ascending.SetSustain(true));
    assert(ascending.NoteOff(45));
    assert(ascending.NoteOn(50));
    CTX81ZMonoNoteHistory::TEntry entry;
    // The first 45 (index 1) is replaced; the later duplicate remains.
    assert(ascending.GetEntry(1, &entry) && entry.Note == 50);
    unsigned remaining45 = 0;
    for (unsigned i = 0; i < ascending.GetCount(); ++i)
    {
        assert(ascending.GetEntry(i, &entry));
        if (entry.Note == 45) ++remaining45;
    }
    assert(remaining45 == 2);

    CTX81ZMonoNoteHistory descending;
    const uint8_t downNotes[8] = {80, 75, 78, 75, 77, 76, 79, 75};
    for (unsigned i = 0; i < 8; ++i)
        assert(descending.NoteOn(downNotes[i]));
    assert(descending.HasDirection() && !descending.IsAscending());
    assert(descending.SetSustain(true));
    assert(descending.NoteOff(75));
    assert(descending.NoteOn(70));
    // The first 75 (index 1) is replaced; the later duplicate remains.
    assert(descending.GetEntry(1, &entry) && entry.Note == 70);
    remaining45 = 0;
    for (unsigned i = 0; i < descending.GetCount(); ++i)
    {
        assert(descending.GetEntry(i, &entry));
        if (entry.Note == 75) ++remaining45;
    }
    assert(remaining45 == 2);
}


static void TestResetClearsCompleteHistoryState()
{
    CTX81ZMonoNoteHistory history;
    assert(history.NoteOn(60, 0x04));
    assert(history.NoteOn(64, 0x08));
    assert(history.NoteOn(67, 0x04));
    assert(history.SetSustain(true));
    assert(history.NoteOff(60, 0x04));
    assert(history.NoteOff(67, 0x04));
    assert(history.GetCount() == 3);
    assert(history.IsSustainEnabled());
    assert(history.HasDirection() && history.IsAscending());

    history.Reset();
    assert(history.GetCount() == 0);
    assert(!history.HasDirection());
    assert(!history.IsAscending());
    assert(history.GetPivot() == 0);
    assert(!history.IsSustainEnabled());
    uint8_t priority = 0xA5;
    assert(!history.GetPriorityNote(&priority));
    assert(priority == 0xA5);
    CTX81ZMonoNoteHistory::TEntry entry;
    assert(!history.GetEntry(0, &entry));

    // The first post-reset event must be a genuinely fresh first note.
    assert(history.NoteOn(72, 0x08));
    assert(history.GetCount() == 1);
    assert(!history.HasDirection());
    assert(!history.IsSustainEnabled());
    assert(history.GetEntry(0, &entry));
    assert(entry.Note == 72 && entry.Status == 0x0A
        && entry.KeyDown && !entry.Sustained && entry.Age == 1);

    // Direction and pivot must be derived only from post-reset notes.
    assert(history.NoteOn(65, 0x04));
    assert(history.HasDirection() && !history.IsAscending());
    assert(history.GetPivot() == 72);
    assert(history.GetPriorityNote(&priority) && priority == 65);
}


static void TestReadOnlyQueryFailurePreservesOutputs()
{
    CTX81ZMonoNoteHistory history;
    uint8_t priority = 0xA5;
    CTX81ZMonoNoteHistory::TEntry entry = {91, 0x5A, true, true, 0x12345678};
    assert(!history.GetPriorityNote(&priority));
    assert(priority == 0xA5);
    assert(!history.GetEntry(0, &entry));
    assert(entry.Note == 91 && entry.Status == 0x5A
        && entry.KeyDown && entry.Sustained && entry.Age == 0x12345678);

    assert(history.NoteOn(60));
    assert(history.NoteOn(64));
    assert(!history.GetEntry(CTX81ZMonoNoteHistory::Capacity, &entry));
    assert(entry.Note == 91 && entry.Status == 0x5A
        && entry.KeyDown && entry.Sustained && entry.Age == 0x12345678);
    assert(!history.GetEntry(history.GetCount(), &entry));
    assert(entry.Note == 91 && entry.Status == 0x5A
        && entry.KeyDown && entry.Sustained && entry.Age == 0x12345678);

    assert(!history.GetPriorityNote(0));
    assert(history.GetPriorityNote(&priority) && priority == 64);
    assert(!history.GetEntry(0, 0));
    assert(!history.GetEntry(1, 0));
    assert(history.GetCount() == 2);
}

int main()
{
    TestSustainReleasePreservesKeyDownOrder();
    TestSustainLatchIdempotence();
    TestFullHistoryReplacementWithSustainedExtreme();
    TestFullHistoryExtremeTieReplacementOrder();
    TestResetClearsCompleteHistoryState();
    TestReadOnlyQueryFailurePreservesOutputs();
    TestSustainThenRetriggerSamePitch();
    TestCompleteRejectedByteDomain();
    TestRejectedEventsPreserveHistory();
    TestExhaustiveDirectionAndPivotTransitions();
    TestCompleteStatusContextComparison();
    TestDuplicatePitchReleaseOrdering();
    CTX81ZMonoNoteHistory a, b;
    uint8_t note = 0;

    assert(a.NoteOn(60));
    assert(!a.HasDirection());
    assert(a.NoteOn(64));
    assert(a.HasDirection() && a.IsAscending() && a.GetPivot() == 60);
    assert(a.NoteOn(67));
    assert(a.GetPivot() == 60);
    assert(a.NoteOn(62));
    assert(a.GetPivot() == 60);
    assert(a.NoteOn(58));
    assert(a.GetPivot() == 58);
    assert(a.GetPriorityNote(&note) && note == 67);

    // Eight-entry capacity and directional replacement: ascending mode selects
    // the high extreme for both priority restoration and replacement.
    assert(a.NoteOn(70));
    assert(a.NoteOn(72));
    assert(a.NoteOn(74));
    assert(a.GetCount() == 8);
    assert(a.NoteOn(78));
    assert(a.GetCount() == 8);
    assert(a.GetPriorityNote(&note) && note == 78);
    bool has74 = false;
    for (unsigned i = 0; i < a.GetCount(); ++i)
    {
        CTX81ZMonoNoteHistory::TEntry e;
        assert(a.GetEntry(i, &e));
        if (e.Note == 74) has74 = true;
    }
    assert(!has74);

    // Each live instrument owns independent direction/history state.
    assert(b.NoteOn(55));
    assert(b.NoteOn(48));
    assert(b.HasDirection() && !b.IsAscending());
    assert(b.GetPriorityNote(&note) && note == 48);
    assert(a.IsAscending() && a.GetCount() == 8);

    // Firmware Note Off compares pitch and (status XOR entry status) & 0x7C.
    // Note On stores M0058 | 0x02; ordinary RX Note Off supplies M0058=0x04.
    CTX81ZMonoNoteHistory::TEntry entry;
    assert(b.GetEntry(0, &entry));
    assert(entry.Status == 0x06);
    assert(!b.NoteOff(55, 0x08)); // Different masked status class.
    assert(b.GetCount() == 2);
    CTX81ZMonoNoteHistory::TReleaseResult release = {};
    assert(b.NoteOff(55, 0x04, &release)); // Difference is only key-down bit 1.
    assert(release.HadPriorityBefore && release.PriorityBefore == 48);
    assert(release.HasPriorityAfter && release.PriorityAfter == 48);
    assert(!release.PriorityNoteChanged);
    assert(b.GetCount() == 1);

    // Bits outside 0x7C do not affect the firmware comparison.
    assert(b.NoteOn(48, 0x04));
    assert(b.NoteOff(48, 0x05)); // Bit 0 is outside the comparison mask.

    // Sustain is deliberately a simplified placeholder, not full firmware behavior.
    assert(b.NoteOn(60));
    assert(b.SetSustain(true));
    assert(b.NoteOff(60));
    assert(b.GetCount() == 2);
    bool sawSustained = false;
    for (unsigned i = 0; i < b.GetCount(); ++i)
    {
        assert(b.GetEntry(i, &entry));
        if (entry.Note == 60)
            sawSustained = !entry.KeyDown && entry.Sustained
                && (entry.Status & CTX81ZMonoNoteHistory::KeyDownStatusBit) == 0;
    }
    assert(sawSustained);
    assert(b.SetSustain(false));
    assert(b.GetCount() == 1);
    assert(b.NoteOff(48, 0x04, &release));
    assert(release.HadPriorityBefore && release.PriorityBefore == 48);
    assert(!release.HasPriorityAfter && release.PriorityNoteChanged);
    assert(b.GetCount() == 0);

    // Repeated pitches are distinct key-down instances; release oldest first.
    assert(b.NoteOn(60));
    assert(b.NoteOn(60));
    assert(b.NoteOff(60));
    assert(b.GetCount() == 1);
    assert(b.NoteOff(60));
    assert(b.GetCount() == 0);
    assert(!b.NoteOn(128));
    assert(!b.NoteOff(128));
    release.HadPriorityBefore = true;
    release.PriorityBefore = 99;
    release.HasPriorityAfter = true;
    release.PriorityAfter = 98;
    release.PriorityNoteChanged = true;
    assert(!b.NoteOff(61, 0x04, &release));
    assert(release.HadPriorityBefore && release.PriorityBefore == 99
        && release.HasPriorityAfter && release.PriorityAfter == 98
        && release.PriorityNoteChanged);
    assert(!b.GetEntry(0, 0));
    b.Reset();
    assert(b.GetCount() == 0 && !b.HasDirection());
    puts("TX81Z mono note history tests passed");
    return 0;
}

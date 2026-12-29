#include "../src/tx81zmonohistory.h"
#include <assert.h>
#include <stdio.h>

int main()
{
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

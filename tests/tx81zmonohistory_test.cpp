#include "../src/tx81zmonohistory.h"
#include <assert.h>
#include <stdio.h>

int main()
{
    CTX81ZMonoNoteHistory a, b;
    uint8_t note = 0, channel = 0;
    assert(a.NoteOn(0, 60));
    assert(!a.HasDirection());
    assert(a.NoteOn(0, 64));
    assert(a.HasDirection() && a.IsAscending() && a.GetPivot() == 60);
    assert(a.NoteOn(0, 67));
    assert(a.GetPivot() == 60); // Ascending mode tracks counter-direction low pivot.
    assert(a.NoteOn(0, 62));
    assert(a.GetPivot() == 60);
    assert(a.NoteOn(0, 58));
    assert(a.GetPivot() == 58);
    assert(a.GetPriorityNote(&note, &channel) && note == 67 && channel == 0);

    // Eight-entry capacity and directional replacement: ascending mode selects
    // the high extreme for both priority restoration and replacement.
    assert(a.NoteOn(0, 70));
    assert(a.NoteOn(0, 72));
    assert(a.NoteOn(0, 74));
    assert(a.GetCount() == 8);
    assert(a.NoteOn(0, 78));
    assert(a.GetCount() == 8);
    assert(a.GetPriorityNote(&note) && note == 78);
    bool has60 = false;
    for (unsigned i = 0; i < a.GetCount(); ++i)
    {
        CTX81ZMonoNoteHistory::TEntry e;
        assert(a.GetEntry(i, &e));
        if (e.Note == 74) has60 = true;
    }
    assert(!has60); // Highest old entry (74) was selected and overwritten.

    // Each live instrument owns independent direction/history state.
    assert(b.NoteOn(3, 55));
    assert(b.NoteOn(3, 48));
    assert(b.HasDirection() && !b.IsAscending());
    assert(b.GetPriorityNote(&note, &channel) && note == 48 && channel == 3);
    assert(a.IsAscending() && a.GetCount() == 8);

    // Release identity includes MIDI channel; sustain defers removal.
    assert(b.SetSustain(true));
    assert(!b.NoteOff(2, 48));
    assert(b.NoteOff(3, 48));
    assert(b.GetCount() == 2);
    CTX81ZMonoNoteHistory::TEntry released;
    bool sawSustained = false;
    for (unsigned i = 0; i < b.GetCount(); ++i)
    {
        assert(b.GetEntry(i, &released));
        if (released.Note == 48)
            sawSustained = !released.KeyDown && released.Sustained;
    }
    assert(sawSustained);
    assert(b.SetSustain(false));
    assert(b.GetCount() == 1);
    assert(b.NoteOff(3, 55));
    assert(b.GetCount() == 0);

    // Repeated pitches are distinct key-down instances; release oldest first.
    assert(b.NoteOn(5, 60));
    assert(b.NoteOn(5, 60));
    assert(b.NoteOff(5, 60));
    assert(b.GetCount() == 1);
    assert(b.NoteOff(5, 60));
    assert(b.GetCount() == 0);
    assert(!b.NoteOn(16, 60));
    assert(!b.NoteOn(0, 128));
    assert(!b.NoteOff(16, 60));
    assert(!b.GetEntry(0, 0));
    b.Reset();
    assert(b.GetCount() == 0 && !b.HasDirection());
    puts("TX81Z mono note history tests passed");
    return 0;
}

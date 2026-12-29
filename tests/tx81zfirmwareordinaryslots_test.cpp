#include "../src/tx81zfirmwareordinaryslots.h"
#include <assert.h>
#include <stdint.h>

static void AssertSlot(const CTX81ZFirmwareOrdinarySlots &slots,
                       unsigned index, uint8_t note, uint8_t status)
{
    CTX81ZFirmwareOrdinarySlots::TSlot entry;
    assert(slots.GetSlot(index, &entry));
    assert(entry.Note == note);
    assert(entry.Status == status);
}

int main()
{
    CTX81ZFirmwareOrdinarySlots slots;
    uint8_t selected = 0xff;
    bool replaced = true;
    uint8_t released = 0xff;

    assert(!slots.Configure(7, 2));
    assert(slots.Configure(1, 3));
    assert(!slots.NoteOn(128, 0x04, &selected, &replaced));
    assert(!slots.NoteOn(60, 0x80, &selected, &replaced));
    assert(slots.NoteOn(60, 0x04, &selected, &replaced));
    assert(selected == 1 && !replaced);
    assert(slots.GetActiveBitmap() == 0x02);
    AssertSlot(slots, 1, 60, 0x06);

    assert(slots.NoteOn(64, 0x04, &selected, &replaced));
    assert(selected == 2 && !replaced);
    assert(slots.NoteOn(67, 0x04, &selected, &replaced));
    assert(selected == 3 && !replaced);
    assert(slots.GetQueueCount() == 3);
    assert(slots.GetActiveBitmap() == 0x0e);

    // Firmware matches note plus status context mask, not MIDI channel.
    assert(!slots.NoteOff(60, 0x08, false, &released));
    assert(slots.NoteOff(60, 0x05, true, &released));
    assert(released == 1);
    AssertSlot(slots, 1, 60, 0x05);
    assert(slots.GetActiveBitmap() == 0x0e);
    assert(slots.GetQueueCount() == 3);

    // Sustain release clears the slot, bitmap bit and queue ID.
    assert(slots.ReleaseSustained(&released));
    assert(released == 0x02);
    AssertSlot(slots, 1, 60, 0x00);
    assert(slots.GetActiveBitmap() == 0x0c);
    assert(slots.GetQueueCount() == 2);
    uint8_t queued = 0xff;
    assert(slots.GetQueuedSlot(0, &queued) && queued == 2);
    assert(slots.GetQueuedSlot(1, &queued) && queued == 3);

    // Immediate Note Off removes the matching queue entry and active bit.
    assert(slots.NoteOff(64, 0x04, false, &released));
    assert(released == 2);
    AssertSlot(slots, 2, 64, 0x00);
    assert(slots.GetActiveBitmap() == 0x08);
    assert(slots.GetQueueCount() == 1);
    assert(!slots.NoteOff(64, 0x04, false, &released));

    // Full-window replacement reuses oldest slot in place; active bit stays set.
    assert(slots.Configure(0, 2));
    assert(slots.NoteOn(50, 0x04, &selected, &replaced));
    assert(selected == 0 && !replaced);
    assert(slots.NoteOn(51, 0x04, &selected, &replaced));
    assert(selected == 1 && !replaced);
    const uint8_t activeBeforeReplace = slots.GetActiveBitmap();
    assert(slots.NoteOn(52, 0x04, &selected, &replaced));
    assert(selected == 0 && replaced);
    assert(slots.GetActiveBitmap() == activeBeforeReplace);
    AssertSlot(slots, 0, 52, 0x06);
    assert(!slots.NoteOff(50, 0x04, false, &released));
    assert(slots.GetQueueCount() == 2);
    assert(slots.GetQueuedSlot(0, &queued) && queued == 1);
    assert(slots.GetQueuedSlot(1, &queued) && queued == 0);

    // Sustain-latched slots remain allocated until pedal-up.
    assert(slots.NoteOff(51, 0x04, true, &released));
    assert(slots.NoteOff(52, 0x04, true, &released));
    assert(slots.GetActiveBitmap() == 0x03);
    assert(slots.ReleaseSustained(&released));
    assert(released == 0x03);
    assert(slots.GetActiveBitmap() == 0);
    assert(slots.GetQueueCount() == 0);

    // No matching sustained slots is a successful no-op.
    released = 0xff;
    assert(slots.ReleaseSustained(&released));
    assert(released == 0);
    assert(!slots.ReleaseSustained(0));
    assert(!slots.GetSlot(2, 0));
    return 0;
}

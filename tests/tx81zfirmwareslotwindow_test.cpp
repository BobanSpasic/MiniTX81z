#include "../src/tx81zfirmwareslotwindow.h"
#include <assert.h>
#include <stdint.h>

int main()
{
    CTX81ZFirmwareSlotWindow window;
    CTX81ZFirmwareNoteQueue queue;
    uint8_t status[CTX81ZFirmwareSlotWindow::MaxSlots] = {0};
    uint8_t slot = 0xff;
    bool replaced = true;

    assert(!window.Configure(7, 2));
    assert(!window.Configure(9, 0));
    assert(window.Configure(2, 3));
    assert(queue.Configure(3));
    assert(window.GetStart() == 2 && window.GetCount() == 3);
    assert(window.GetCursor() == 4);

    // A pre-existing sustain-latched slot is occupied and already in the queue.
    status[3] = 0x01;
    assert(queue.Append(6));

    // Search begins at the configured start, then advances round-robin.
    assert(window.Allocate(status, queue, &slot, &replaced));
    assert(slot == 2 && !replaced && window.GetCursor() == 6);
    status[2] = 0x02; // key-down
    assert(queue.Append(static_cast<uint8_t>(slot * 2)));

    // Unrelated status bits do not occupy a slot; sustain-only does.
    status[4] = 0x80;
    assert(window.Allocate(status, queue, &slot, &replaced));
    assert(slot == 4 && !replaced && window.GetCursor() == 4);
    status[4] = 0x02;
    assert(queue.Append(static_cast<uint8_t>(slot * 2)));

    // Cursor wraps to the first slot. Once every slot is occupied, the oldest
    // queue entry is removed and its slot is selected for replacement.
    status[2] = 0x02;
    assert(window.Allocate(status, queue, &slot, &replaced));
    assert(slot == 3 && replaced && window.GetCursor() == 8);
    assert(queue.GetCount() == 2);
    uint8_t firstRemaining = 0xff, secondRemaining = 0xff;
    assert(queue.GetAt(0, &firstRemaining) && firstRemaining == 4);
    assert(queue.GetAt(1, &secondRemaining) && secondRemaining == 8);
    status[3] = 0x02;
    assert(queue.Append(6));

    // A full queue with a free slot is rejected as inconsistent rather than
    // silently dropping an entry.
    status[2] = 0;
    assert(!window.Allocate(status, queue, &slot, &replaced));
    assert(queue.GetCount() == 3);

    // Full window with an empty queue is inconsistent and leaves state intact.
    assert(queue.Configure(3));
    status[2] = status[3] = status[4] = 0x02;
    const uint8_t cursorBefore = window.GetCursor();
    assert(!window.Allocate(status, queue, &slot, &replaced));
    assert(window.GetCursor() == cursorBefore && queue.IsEmpty());

    // A queue with the wrong window capacity cannot be used.
    assert(queue.Configure(2));
    assert(!window.Allocate(status, queue, &slot, &replaced));

    // Empty windows and invalid output arguments are rejected.
    assert(window.Configure(0, 0));
    assert(!window.Allocate(status, queue, &slot, &replaced));
    assert(window.Configure(0, 2));
    assert(queue.Configure(2));
    assert(!window.Allocate(status, queue, 0, &replaced));
    assert(!window.Allocate(status, queue, &slot, 0));
    assert(!window.Allocate(0, queue, &slot, &replaced));
    return 0;
}

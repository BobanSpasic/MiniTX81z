#include "../src/tx81zfirmwarenotequeue.h"
#include <assert.h>
#include <stdint.h>

static void AssertOrder(const CTX81ZFirmwareNoteQueue &queue,
                        const uint8_t *expected, unsigned count)
{
    assert(queue.GetCount() == count);
    for (unsigned i = 0; i < count; ++i)
    {
        uint8_t value = 0xff;
        assert(queue.GetAt(i, &value));
        assert(value == expected[i]);
    }
    uint8_t ignored = 0;
    assert(!queue.GetAt(count, &ignored));
}

int main()
{
    CTX81ZFirmwareNoteQueue queue;
    assert(queue.IsEmpty());
    assert(!queue.Append(0));
    assert(!queue.Configure(9));
    assert(queue.Configure(3));
    assert(queue.GetCapacity() == 3);
    assert(queue.Append(0));
    assert(queue.Append(2));
    assert(queue.Append(4));
    assert(queue.IsFull());
    assert(!queue.Append(6));
    assert(!queue.Append(2)); // Duplicate slot identifiers are invalid.
    assert(!queue.Append(5)); // Firmware stores doubled slot identifiers.
    const uint8_t full[] = {0, 2, 4};
    AssertOrder(queue, full, 3);

    uint8_t evicted = 0xff;
    assert(queue.EvictOldest(&evicted) && evicted == 0);
    assert(!queue.IsFull());
    assert(queue.Append(6)); // Tail wraps to the vacated head position.
    const uint8_t wrapped[] = {2, 4, 6};
    AssertOrder(queue, wrapped, 3);

    assert(queue.Remove(4)); // Middle removal compacts across the wrapped ring.
    const uint8_t afterMiddle[] = {2, 6};
    AssertOrder(queue, afterMiddle, 2);
    assert(queue.Remove(2)); // Head removal advances the head cursor.
    const uint8_t afterHead[] = {6};
    AssertOrder(queue, afterHead, 1);
    assert(queue.Remove(6)); // Removing the final entry reunites head and tail.
    AssertOrder(queue, 0, 0);
    assert(!queue.Remove(6));
    assert(!queue.Remove(5));
    assert(!queue.EvictOldest(&evicted));

    assert(queue.Configure(4));
    assert(queue.Append(0));
    assert(queue.Append(2));
    assert(queue.Append(4));
    assert(queue.Append(6));
    assert(queue.EvictOldest(&evicted) && evicted == 0);
    assert(queue.EvictOldest(&evicted) && evicted == 2);
    assert(queue.Append(8));
    assert(queue.Append(10));
    const uint8_t acrossWrap[] = {4, 6, 8, 10};
    AssertOrder(queue, acrossWrap, 4);
    assert(queue.Remove(8));
    const uint8_t compactedWrap[] = {4, 6, 10};
    AssertOrder(queue, compactedWrap, 3);
    assert(queue.Remove(10));
    const uint8_t removedTail[] = {4, 6};
    AssertOrder(queue, removedTail, 2);

    assert(queue.Configure(0));
    assert(queue.IsEmpty());
    assert(!queue.Append(0));
    assert(!queue.EvictOldest(&evicted));

    assert(queue.Configure(CTX81ZFirmwareNoteQueue::MaxTotalNotes));
    for (unsigned i = 0; i < CTX81ZFirmwareNoteQueue::MaxTotalNotes; ++i)
        assert(queue.Append(static_cast<uint8_t>(i * 2)));
    assert(queue.IsFull());
    assert(!queue.Append(30));
    return 0;
}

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


static uint32_t NextRandom(uint32_t &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void TestQueueAgainstReferenceModel()
{
    uint32_t random = 0x81a7c39d;
    for (unsigned capacity = 1; capacity <= CTX81ZFirmwareNoteQueue::MaxTotalNotes; ++capacity)
    {
        CTX81ZFirmwareNoteQueue queue;
        uint8_t reference[CTX81ZFirmwareNoteQueue::MaxTotalNotes];
        unsigned count = 0;
        assert(queue.Configure(capacity));

        for (unsigned step = 0; step < 5000; ++step)
        {
            const uint32_t value = NextRandom(random);
            const unsigned operation = value % 4;
            const uint8_t slot = static_cast<uint8_t>(((value >> 8) % 8) * 2);
            if (operation == 0)
            {
                bool present = false;
                for (unsigned i = 0; i < count; ++i)
                    if (reference[i] == slot) present = true;
                const bool expected = count < capacity && !present;
                assert(queue.Append(slot) == expected);
                if (expected) reference[count++] = slot;
            }
            else if (operation == 1)
            {
                uint8_t evicted = 0xff;
                const bool expected = count != 0;
                assert(queue.EvictOldest(&evicted) == expected);
                if (expected)
                {
                    assert(evicted == reference[0]);
                    for (unsigned i = 1; i < count; ++i)
                        reference[i - 1] = reference[i];
                    --count;
                }
            }
            else if (operation == 2)
            {
                unsigned index = 0;
                while (index < count && reference[index] != slot) ++index;
                const bool expected = index < count;
                assert(queue.Remove(slot) == expected);
                if (expected)
                {
                    for (unsigned i = index + 1; i < count; ++i)
                        reference[i - 1] = reference[i];
                    --count;
                }
            }
            else
            {
                uint8_t actual = 0xff;
                const unsigned index = (value >> 16) % (capacity + 1);
                const bool expected = index < count;
                assert(queue.GetAt(index, &actual) == expected);
                if (expected) assert(actual == reference[index]);
            }

            assert(queue.GetCapacity() == capacity);
            assert(queue.GetCount() == count);
            assert(queue.IsEmpty() == (count == 0));
            assert(queue.IsFull() == (count == capacity));
            for (unsigned i = 0; i < count; ++i)
            {
                uint8_t actual = 0xff;
                assert(queue.GetAt(i, &actual));
                assert(actual == reference[i]);
            }
        }
    }
}


static void TestFailedOperationsAreNonMutating()
{
    CTX81ZFirmwareNoteQueue queue;
    assert(queue.Configure(3));
    assert(queue.Append(0));
    assert(queue.Append(4));
    assert(queue.Append(6));

    uint8_t value = 0xa5;
    assert(!queue.EvictOldest(0));
    assert(!queue.GetAt(3, &value));
    assert(value == 0xa5);
    assert(!queue.GetAt(0, 0));
    assert(!queue.Remove(2));
    assert(!queue.Remove(5));
    assert(queue.GetCount() == 3 && queue.IsFull());

    const uint8_t expected[] = {0, 4, 6};
    AssertOrder(queue, expected, 3);
}

static void TestEveryOutOfDomainSlotIdentifierIsRejected()
{
    CTX81ZFirmwareNoteQueue queue;
    assert(queue.Configure(CTX81ZFirmwareNoteQueue::MaxTotalNotes));

    for (unsigned raw = 0; raw <= 0xff; ++raw)
    {
        const bool valid = (raw <= CTX81ZFirmwareNoteQueue::MaxDoubledSlotId)
            && ((raw & 1) == 0);
        if (!valid)
        {
            const uint8_t slot = static_cast<uint8_t>(raw);
            assert(!queue.Append(slot));
            assert(!queue.Remove(slot));
            assert(queue.IsEmpty());
        }
    }

    for (unsigned raw = 0; raw <= CTX81ZFirmwareNoteQueue::MaxDoubledSlotId; raw += 2)
        assert(queue.Append(static_cast<uint8_t>(raw)));
    assert(queue.IsFull());
}

static void TestInvalidConfigureIsNonMutating()
{
    CTX81ZFirmwareNoteQueue queue;
    assert(queue.Configure(4));
    assert(queue.Append(0));
    assert(queue.Append(2));
    assert(queue.Append(6));
    // Preserve this populated queue when the requested capacity is invalid.

    const uint8_t before[] = {0, 2, 6};
    AssertOrder(queue, before, 3);
    assert(queue.GetCapacity() == 4);

    // An unsupported capacity must not reset a queue that is already in use.
    assert(!queue.Configure(CTX81ZFirmwareNoteQueue::MaxTotalNotes + 1));
    assert(queue.GetCapacity() == 4);
    assert(queue.GetCount() == 3);
    AssertOrder(queue, before, 3);
}

int main()
{
    TestQueueAgainstReferenceModel();
    TestInvalidConfigureIsNonMutating();
    TestEveryOutOfDomainSlotIdentifierIsRejected();
    TestFailedOperationsAreNonMutating();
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
    assert(!queue.Append(16)); // Only eight ordinary slots exist (0..7, doubled).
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
    assert(!queue.Remove(16)); // Even, but outside the firmware slot range.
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

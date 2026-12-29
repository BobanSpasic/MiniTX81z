// Firmware-derived ordinary TX81Z note-slot search window.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TX81ZFIRMWARESLOTWINDOW_H
#define TX81ZFIRMWARESLOTWINDOW_H

#include <stdint.h>
#include "tx81zfirmwarenotequeue.h"

// Models NOTE_START's round-robin search through one M7CE3 slot window.
// The caller owns the two-byte slot records and commits a successful
// allocation by appending the returned doubled slot ID to the queue.
class CTX81ZFirmwareSlotWindow
{
public:
    enum { MaxSlots = CTX81ZFirmwareNoteQueue::MaxTotalNotes };

    CTX81ZFirmwareSlotWindow()
        : m_Start(0), m_Count(0), m_Cursor(CTX81ZFirmwareNoteQueue::EmptyEntry)
    {
    }

    bool Configure(unsigned start, unsigned count)
    {
        if (start > MaxSlots || count > MaxSlots || start + count > MaxSlots)
            return false;
        m_Start = start;
        m_Count = count;
        m_Cursor = count == 0
            ? static_cast<uint8_t>(CTX81ZFirmwareNoteQueue::EmptyEntry)
            : static_cast<uint8_t>(start * 2);
        return true;
    }

    unsigned GetStart() const { return m_Start; }
    unsigned GetCount() const { return m_Count; }
    uint8_t GetCursor() const { return m_Cursor; }

    // statusBySlot contains the status byte (M7CE3 record byte +1) for each
    // absolute slot index. Bits 1 (key down) and 0 (sustained) both occupy it.
    // If every slot is occupied, the oldest queue entry is evicted and
    // returned as the replacement slot. The caller must write the new record
    // and append slotIndex*2 to the queue after this function succeeds.
    bool Allocate(const uint8_t statusBySlot[MaxSlots],
                  CTX81ZFirmwareNoteQueue &queue,
                  uint8_t *slotIndex,
                  bool *replacedOldest)
    {
        if (statusBySlot == 0 || slotIndex == 0 || replacedOldest == 0
            || m_Count == 0 || queue.GetCapacity() != m_Count)
            return false;

        const unsigned end = m_Start + m_Count - 1;
        unsigned candidate = m_Cursor == CTX81ZFirmwareNoteQueue::EmptyEntry
            ? m_Start : static_cast<unsigned>(m_Cursor / 2);
        if (candidate < m_Start || candidate > end) candidate = m_Start;

        bool foundFree = false;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if ((statusBySlot[candidate] & 0x03) == 0)
            {
                foundFree = true;
                break;
            }
            candidate = candidate == end ? m_Start : candidate + 1;
        }

        bool replaced = false;
        if (foundFree)
        {
            if (queue.IsFull()) return false;
        }
        else
        {
            uint8_t oldest = CTX81ZFirmwareNoteQueue::EmptyEntry;
            if (!queue.GetAt(0, &oldest) || (oldest & 1) != 0)
                return false;
            const unsigned victim = oldest / 2;
            if (victim < m_Start || victim > end || !queue.IsFull()
                || (statusBySlot[victim] & 0x03) == 0)
                return false;
            uint8_t removed = CTX81ZFirmwareNoteQueue::EmptyEntry;
            if (!queue.EvictOldest(&removed) || removed != oldest)
                return false;
            candidate = victim;
            replaced = true;
        }

        m_Cursor = static_cast<uint8_t>((candidate == end
            ? m_Start : candidate + 1) * 2);
        *slotIndex = static_cast<uint8_t>(candidate);
        *replacedOldest = replaced;
        return true;
    }

private:
    unsigned m_Start;
    unsigned m_Count;
    uint8_t m_Cursor;
};

#endif

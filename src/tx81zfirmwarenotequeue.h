// Firmware-derived ordinary note queue model for TX81Z.
//
// The pinned TX81Z firmware limits the sum of the eight PCED MaxNotes fields
// to eight. The eight queue bytes occupy M00E7..M00EE, immediately before
// the M00EF active-note bitmap. Each instrument owns a circular queue window
// whose capacity is its MaxNotes value; Performance Assign gives instrument
// 0 the combined window. Entries are doubled ordinary-slot identifiers.
//
// This class models only the queue bytes/cursors and their ordering. It does
// not model M7CE3 note records, OPZ writes, active-note bitmaps, or audio slots.
#ifndef TX81ZFIRMWARENOTEQUEUE_H
#define TX81ZFIRMWARENOTEQUEUE_H

#include <stdint.h>
#include <stddef.h>

class CTX81ZFirmwareNoteQueue
{
public:
    enum { MaxTotalNotes = 8, MaxDoubledSlotId = (MaxTotalNotes - 1) * 2, EmptyEntry = 0xff };

    CTX81ZFirmwareNoteQueue()
        : m_Capacity(0), m_Head(0), m_Tail(0), m_Count(0)
    {
        ClearEntries();
    }

    bool Configure(unsigned capacity)
    {
        if (capacity > MaxTotalNotes) return false;
        m_Capacity = capacity;
        m_Head = 0;
        m_Tail = 0;
        m_Count = 0;
        ClearEntries();
        return true;
    }

    unsigned GetCapacity() const { return m_Capacity; }
    unsigned GetCount() const { return m_Count; }
    bool IsEmpty() const { return m_Count == 0; }
    bool IsFull() const { return m_Capacity != 0 && m_Count == m_Capacity; }

    bool Append(uint8_t doubledSlotId)
    {
        if (m_Capacity == 0 || IsFull() || doubledSlotId == EmptyEntry
            || (doubledSlotId & 1) != 0 || doubledSlotId > MaxDoubledSlotId
            || Contains(doubledSlotId))
            return false;

        m_Entries[m_Tail] = doubledSlotId;
        m_Tail = Next(m_Tail);
        ++m_Count;
        return true;
    }

    // Mirrors NOTE_START's full-budget replacement: invalidate the head entry
    // and advance the head cursor, leaving the tail cursor unchanged.
    bool EvictOldest(uint8_t *doubledSlotId)
    {
        if (m_Count == 0 || doubledSlotId == 0) return false;
        *doubledSlotId = m_Entries[m_Head];
        m_Entries[m_Head] = EmptyEntry;
        m_Head = Next(m_Head);
        --m_Count;
        if (m_Count == 0) m_Tail = m_Head;
        return true;
    }

    // Mirrors F_8664. Removing the head advances the head cursor. Removing
    // any later entry compacts subsequent entries toward the head and retreats
    // the tail, including when the logical queue wraps around its window.
    bool Remove(uint8_t doubledSlotId)
    {
        if (m_Count == 0 || doubledSlotId == EmptyEntry || (doubledSlotId & 1) != 0
            || doubledSlotId > MaxDoubledSlotId) return false;

        unsigned offset = 0;
        unsigned index = m_Head;
        while (offset < m_Count && m_Entries[index] != doubledSlotId)
        {
            index = Next(index);
            ++offset;
        }
        if (offset == m_Count) return false;

        if (offset == 0)
        {
            m_Entries[m_Head] = EmptyEntry;
            m_Head = Next(m_Head);
            --m_Count;
            if (m_Count == 0) m_Tail = m_Head;
            return true;
        }

        while (offset + 1 < m_Count)
        {
            const unsigned next = Next(index);
            m_Entries[index] = m_Entries[next];
            index = next;
            ++offset;
        }
        m_Entries[index] = EmptyEntry;
        m_Tail = index;
        --m_Count;
        return true;
    }

    bool GetAt(unsigned logicalIndex, uint8_t *doubledSlotId) const
    {
        if (logicalIndex >= m_Count || doubledSlotId == 0) return false;
        unsigned index = m_Head;
        while (logicalIndex-- != 0) index = Next(index);
        *doubledSlotId = m_Entries[index];
        return true;
    }

private:
    uint8_t m_Entries[MaxTotalNotes];
    unsigned m_Capacity;
    unsigned m_Head;
    unsigned m_Tail;
    unsigned m_Count;

    unsigned Next(unsigned index) const
    {
        ++index;
        return index == m_Capacity ? 0 : index;
    }

    bool Contains(uint8_t value) const
    {
        unsigned index = m_Head;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if (m_Entries[index] == value) return true;
            index = Next(index);
        }
        return false;
    }

    void ClearEntries()
    {
        for (unsigned i = 0; i < MaxTotalNotes; ++i)
            m_Entries[i] = EmptyEntry;
    }
};

#endif

//
// tx81zmonohistory.h
//
// Firmware-derived, per-live-instrument mono note-history policy.
// This is an isolated policy primitive; it is not yet wired into audio allocation.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zmonohistory_h
#define _tx81zmonohistory_h

#include <stdint.h>
#include <string.h>

class CTX81ZMonoNoteHistory
{
public:
    static const unsigned Capacity = 8;
    static const uint8_t NoteStatusMask = 0x7C;
    static const uint8_t KeyDownStatusBit = 0x02;

    struct TReleaseResult
    {
        bool HadPriorityBefore;
        uint8_t PriorityBefore;
        bool HasPriorityAfter;
        uint8_t PriorityAfter;
        bool PriorityNoteChanged;
    };

    struct TEntry
    {
        uint8_t Note;
        uint8_t Status;
        bool KeyDown;
        bool Sustained;
        uint32_t Age;
    };

    CTX81ZMonoNoteHistory() { Reset(); }

    void Reset()
    {
        memset(m_Entries, 0, sizeof(m_Entries));
        m_Count = 0;
        m_DirectionKnown = false;
        m_Ascending = false;
        m_Pivot = 0;
        m_Sustain = false;
        m_Age = 0;
    }

    unsigned GetCount() const { return m_Count; }
    bool HasDirection() const { return m_DirectionKnown; }
    bool IsAscending() const { return m_DirectionKnown && m_Ascending; }
    uint8_t GetPivot() const { return m_Pivot; }
    bool IsSustainEnabled() const { return m_Sustain; }

    // statusContext corresponds to the firmware's M0058 value before
    // NOTE_START adds KeyDownStatusBit to the stored history status.
    // The normal RX_NOTE_ON path supplies 0x04.
    bool NoteOn(uint8_t note, uint8_t statusContext = 0x04)
    {
        if (note > 127 || (statusContext & 0x80)) return false;
        if (m_Count == 1 && !m_DirectionKnown)
        {
            // The first note remains the pivot when the second note
            // establishes direction; later notes move it only from the
            // counter-direction side (F_8406).
            m_Ascending = note >= m_Entries[0].Note;
            m_DirectionKnown = true;
            m_Pivot = m_Entries[0].Note;
        }
        else if (m_DirectionKnown)
        {
            if ((m_Ascending && note < m_Pivot)
                || (!m_Ascending && note > m_Pivot))
                m_Pivot = note;
        }

        unsigned index;
        if (m_Count < Capacity)
            index = m_Count++;
        else
        {
            // F_84EB selects the same directional extreme used by
            // F_8787 for note restoration: high in ascending mode,
            // low in descending mode. The selected entry is overwritten.
            index = FindExtreme(m_Ascending);
            if (index >= m_Count) return false;
        }

        TEntry entry = {
            note,
            static_cast<uint8_t>(statusContext | KeyDownStatusBit),
            true,
            false,
            ++m_Age
        };
        m_Entries[index] = entry;
        return true;
    }

    bool NoteOff(uint8_t note, uint8_t statusContext = 0x04,
                 TReleaseResult *result = 0)
    {
        if (note > 127 || (statusContext & 0x80)) return false;
        int index = FindOldestMatch(statusContext, note);
        if (index < 0) return false;

        TReleaseResult staged = {};
        staged.HadPriorityBefore = GetPriorityNote(&staged.PriorityBefore);
        if (m_Sustain)
        {
            m_Entries[index].KeyDown = false;
            m_Entries[index].Sustained = true;
            m_Entries[index].Status &= static_cast<uint8_t>(~KeyDownStatusBit);
        }
        else
            Remove(static_cast<unsigned>(index));
        staged.HasPriorityAfter = GetPriorityNote(&staged.PriorityAfter);
        staged.PriorityNoteChanged = staged.HadPriorityBefore
            && (!staged.HasPriorityAfter || staged.PriorityBefore != staged.PriorityAfter);
        if (result != 0) *result = staged;
        return true;
    }

    // Simplified sustain policy retained as a placeholder. Firmware's
    // F_E78F/F_E821 sequence also changes engine slots and restores priority.
    bool SetSustain(bool enabled)
    {
        if (m_Sustain == enabled) return true;
        m_Sustain = enabled;
        if (!enabled)
        {
            for (unsigned i = 0; i < m_Count; )
            {
                if (m_Entries[i].Sustained) Remove(i);
                else ++i;
            }
        }
        return true;
    }

    bool GetPriorityNote(uint8_t *note) const
    {
        if (m_Count == 0 || note == 0) return false;
        unsigned index = FindExtreme(m_DirectionKnown ? m_Ascending : true);
        if (index >= m_Count) return false;
        *note = m_Entries[index].Note;
        return true;
    }

    bool GetEntry(unsigned index, TEntry *entry) const
    {
        if (entry == 0 || index >= m_Count) return false;
        *entry = m_Entries[index];
        return true;
    }

private:
    unsigned FindExtreme(bool highest) const
    {
        if (m_Count == 0) return Capacity;
        unsigned best = 0;
        for (unsigned i = 1; i < m_Count; ++i)
            if ((highest && m_Entries[i].Note > m_Entries[best].Note)
                || (!highest && m_Entries[i].Note < m_Entries[best].Note))
                best = i;
        return best;
    }

    int FindOldestMatch(uint8_t statusContext, uint8_t note) const
    {
        int best = -1;
        for (unsigned i = 0; i < m_Count; ++i)
            if (m_Entries[i].Note == note
                && ((statusContext ^ m_Entries[i].Status) & NoteStatusMask) == 0
                && m_Entries[i].KeyDown
                && (best < 0 || m_Entries[i].Age < m_Entries[best].Age))
                best = static_cast<int>(i);
        return best;
    }

    void Remove(unsigned index)
    {
        if (index >= m_Count) return;
        for (unsigned i = index + 1; i < m_Count; ++i)
            m_Entries[i - 1] = m_Entries[i];
        --m_Count;
        memset(&m_Entries[m_Count], 0, sizeof(m_Entries[m_Count]));
    }

    TEntry m_Entries[Capacity];
    unsigned m_Count;
    bool m_DirectionKnown;
    bool m_Ascending;
    uint8_t m_Pivot;
    bool m_Sustain;
    uint32_t m_Age;
};

#endif // _tx81zmonohistory_h

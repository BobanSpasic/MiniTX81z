// Isolated ordinary M7CE3 note-slot lifecycle model.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TX81ZFIRMWAREORDINARYSLOTS_H
#define TX81ZFIRMWAREORDINARYSLOTS_H

#include <stdint.h>
#include "tx81zfirmwareslotwindow.h"
#include "tx81zfirmwareopzkey.h"

// Models one instrument's ordinary note-slot window. OPZ writes are exposed as
// active-bitmap transitions; hardware register mapping/output remains external.
class CTX81ZFirmwareOrdinarySlots
{
public:
    enum { MaxSlots = CTX81ZFirmwareSlotWindow::MaxSlots };

    struct TSlot
    {
        uint8_t Note;
        uint8_t Status;
    };

    CTX81ZFirmwareOrdinarySlots()
        : m_ActiveBitmap(0)
    {
        ClearSlots();
    }

    bool Configure(unsigned start, unsigned count)
    {
        if (!m_Window.Configure(start, count) || !m_Queue.Configure(count))
            return false;
        ClearSlots();
        m_ActiveBitmap = 0;
        return true;
    }

    // Ordinary MIDI NOTE_START stores note and (M0058 | key-down bit).
    // A full window reuses the queue head's slot without toggling its active
    // bitmap bit, matching firmware's in-place voice replacement.
    bool NoteOn(uint8_t note, uint8_t statusContext, uint8_t *slotIndex,
                bool *replacedOldest)
    {
        if (note > 127 || statusContext > 127 || slotIndex == 0
            || replacedOldest == 0)
            return false;

        CTX81ZFirmwareSlotWindow nextWindow = m_Window;
        CTX81ZFirmwareNoteQueue nextQueue = m_Queue;
        uint8_t status[MaxSlots];
        for (unsigned i = 0; i < MaxSlots; ++i)
            status[i] = m_Slots[i].Status;

        uint8_t slot = 0xff;
        bool replaced = false;
        if (!nextWindow.Allocate(status, nextQueue, &slot, &replaced))
            return false;

        const uint8_t id = static_cast<uint8_t>(slot * 2);
        if (!nextQueue.Append(id))
            return false;

        m_Window = nextWindow;
        m_Queue = nextQueue;
        m_Slots[slot].Note = note;
        m_Slots[slot].Status = static_cast<uint8_t>(statusContext | 0x02);
        m_ActiveBitmap = static_cast<uint8_t>(m_ActiveBitmap | (1u << slot));
        *slotIndex = slot;
        *replacedOldest = replaced;
        return true;
    }

    // NOTE_STOP scans in slot order and matches note + firmware status context
    // mask. MIDI channel is already filtered upstream by M00DA.
    // With applied sustain, mark released-but-sustained; otherwise key off,
    // clear the record/active bit, and remove its doubled ID from the queue.
    bool NoteOff(uint8_t note, uint8_t statusContext, bool sustainApplied,
                 uint8_t *releasedSlot)
    {
        if (note > 127 || statusContext > 127)
            return false;

        for (unsigned slot = m_Window.GetStart();
             slot < m_Window.GetStart() + m_Window.GetCount(); ++slot)
        {
            TSlot &entry = m_Slots[slot];
            if (entry.Note != note || (entry.Status & 0x02) == 0
                || (((entry.Status ^ statusContext) & 0x7c) != 0))
                continue;

            if (sustainApplied)
            {
                entry.Status = static_cast<uint8_t>((entry.Status | 0x01) & ~0x02);
            }
            else
            {
                if (!m_Queue.Remove(static_cast<uint8_t>(slot * 2)))
                    return false;
                entry.Status = 0;
                m_ActiveBitmap = static_cast<uint8_t>(
                    m_ActiveBitmap & ~(1u << slot));
            }
            if (releasedSlot != 0) *releasedSlot = static_cast<uint8_t>(slot);
            return true;
        }
        return false;
    }

    // Ordinary F_885F pedal-up path: release every sustain-latched record in
    // this instrument's M7EF1..M7EF9 range, removing each queue ID and clearing
    // its active bit. The separate M7F39 mono path is intentionally excluded.
    bool ReleaseSustained(uint8_t *releasedMask)
    {
        if (releasedMask == 0) return false;
        CTX81ZFirmwareNoteQueue nextQueue = m_Queue;
        uint8_t mask = 0;
        for (unsigned slot = m_Window.GetStart();
             slot < m_Window.GetStart() + m_Window.GetCount(); ++slot)
        {
            if ((m_Slots[slot].Status & 0x01) == 0)
                continue;
            if (!nextQueue.Remove(static_cast<uint8_t>(slot * 2)))
                return false;
            mask = static_cast<uint8_t>(mask | (1u << slot));
        }

        // Commit only after every sustained slot has a corresponding queue ID.
        m_Queue = nextQueue;
        for (unsigned slot = m_Window.GetStart();
             slot < m_Window.GetStart() + m_Window.GetCount(); ++slot)
        {
            if ((mask & (1u << slot)) == 0)
                continue;
            m_Slots[slot].Status = 0;
        }
        m_ActiveBitmap = static_cast<uint8_t>(m_ActiveBitmap & ~mask);
        *releasedMask = mask;
        return true;
    }

    // Build the firmware OPZ key-on write only for a slot currently marked
    // active by NOTE_START. M7913 is supplied by the caller because its
    // per-slot register-data generation/ownership is a separate traced layer.
    bool BuildKeyOnWrite(unsigned slot, uint8_t m7913Value,
                         CTX81ZFirmwareOPZKey::TRegisterWrite *write) const
    {
        if (slot >= MaxSlots
            || slot < m_Window.GetStart()
            || slot >= m_Window.GetStart() + m_Window.GetCount()
            || (m_ActiveBitmap & (1u << slot)) == 0)
            return false;
        return CTX81ZFirmwareOPZKey::BuildKeyOn(slot, m7913Value, write);
    }

    // Build key-off only after the ordinary slot lifecycle has cleared its
    // active bit (immediate Note Off or ordinary sustain pedal-up).
    bool BuildKeyOffWrite(unsigned slot, uint8_t m7913Value,
                          CTX81ZFirmwareOPZKey::TRegisterWrite *write) const
    {
        if (slot >= MaxSlots
            || slot < m_Window.GetStart()
            || slot >= m_Window.GetStart() + m_Window.GetCount()
            || (m_ActiveBitmap & (1u << slot)) != 0)
            return false;
        return CTX81ZFirmwareOPZKey::BuildKeyOff(slot, m7913Value, write);
    }

    bool GetSlot(unsigned slot, TSlot *entry) const
    {
        if (entry == 0 || slot >= MaxSlots
            || slot < m_Window.GetStart()
            || slot >= m_Window.GetStart() + m_Window.GetCount())
            return false;
        *entry = m_Slots[slot];
        return true;
    }

    uint8_t GetActiveBitmap() const { return m_ActiveBitmap; }
    unsigned GetQueueCount() const { return m_Queue.GetCount(); }
    bool GetQueuedSlot(unsigned index, uint8_t *slot) const
    {
        if (slot == 0) return false;
        uint8_t id = 0xff;
        if (!m_Queue.GetAt(index, &id)) return false;
        *slot = static_cast<uint8_t>(id / 2);
        return true;
    }

private:
    TSlot m_Slots[MaxSlots];
    CTX81ZFirmwareSlotWindow m_Window;
    CTX81ZFirmwareNoteQueue m_Queue;
    uint8_t m_ActiveBitmap;

    void ClearSlots()
    {
        for (unsigned i = 0; i < MaxSlots; ++i)
        {
            m_Slots[i].Note = 0;
            m_Slots[i].Status = 0;
        }
    }
};

#endif

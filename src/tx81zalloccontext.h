//
// tx81zalloccontext.h
//
// Firmware-derived live-instrument note/sustain allocator path selection.
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zalloccontext_h
#define _tx81zalloccontext_h

#include <stdint.h>

// The TX81Z has two distinct per-instrument note-record layouts. This helper
// selects the firmware path; it deliberately does not mutate either layout.
class CTX81ZAllocatorContext
{
public:
    enum EPath
    {
        OrdinaryNoteSlots, // Firmware M7CE3 path
        MonoNoteHistory    // Firmware M7F39 path
    };

    // performanceContext is M7772 bit 2; assignMode is PFM_EDIT_ASSIGN.
    // monoMode is the decoded VCED Mono Mode value (VCED byte $3F).
    static EPath SelectSustainPath(bool performanceContext,
                                   bool assignMode,
                                   uint8_t monoMode)
    {
        if ((!performanceContext || !assignMode) && monoMode != 0)
            return MonoNoteHistory;
        return OrdinaryNoteSlots;
    }
};

#endif // _tx81zalloccontext_h

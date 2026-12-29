//
// tx81zsustainrelease.h
//
// Isolated model of the two TX81Z F_885F sustain-release record paths.
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zsustainrelease_h
#define _tx81zsustainrelease_h

#include <stdint.h>

// These records are the two-byte note/status pairs observed at M7CE3 and
// M7F39. This helper models only F_885F's record mutation and the distinction
// between ordinary queue maintenance and the mono-history path. It does not
// emulate OPZ key-off writes, queue pointers, or audio-slot ownership.
class CTX81ZSustainRelease
{
public:
    static const uint8_t SustainedStatusBit = 0x01;

    enum EPath
    {
        OrdinaryNoteSlots,
        MonoNoteHistory
    };

    struct TRecord
    {
        uint8_t Note;
        uint8_t Status;
    };

    struct TResult
    {
        unsigned ReleasedCount;
        bool OrdinaryQueueUpdateRequired;
    };

    // Ordinary M7CE3 path scans the caller-bounded active range. Mono M7F39
    // path checks only the first record at the per-instrument history base.
    // The caller supplies released record indices for later key-off handling.
    static bool Release(TRecord *records, unsigned recordCount, EPath path,
                        unsigned *releasedIndices, unsigned releasedCapacity,
                        TResult *result)
    {
        if (result == 0 || (recordCount != 0 && records == 0)
            || (releasedCapacity != 0 && releasedIndices == 0)
            || (path != OrdinaryNoteSlots && path != MonoNoteHistory))
            return false;

        unsigned scanCount = path == MonoNoteHistory && recordCount > 0
            ? 1 : recordCount;
        unsigned needed = 0;
        for (unsigned i = 0; i < scanCount; ++i)
            if ((records[i].Status & SustainedStatusBit) != 0)
                ++needed;

        // Fail before mutating anything if the caller cannot receive all
        // released indices.
        if (needed > releasedCapacity || (needed != 0 && releasedIndices == 0))
            return false;

        unsigned released = 0;
        for (unsigned i = 0; i < scanCount; ++i)
        {
            if ((records[i].Status & SustainedStatusBit) == 0)
                continue;
            releasedIndices[released++] = i;
            // Firmware CLR $01,X clears the complete status byte, not only
            // the sustained bit. The pitch byte is retained in both layouts.
            records[i].Status = 0;
        }

        result->ReleasedCount = released;
        result->OrdinaryQueueUpdateRequired =
            path == OrdinaryNoteSlots && released != 0;
        return true;
    }
};

#endif // _tx81zsustainrelease_h

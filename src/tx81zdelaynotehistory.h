//
// tx81zdelaynotehistory.h
//
// Host-testable model of the firmware's per-chip M7836 history accumulator.
// The caller supplies one coherent physical-slot snapshot per F_AAF7 call.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelaynotehistory_h
#define _tx81zdelaynotehistory_h

#include <stdint.h>
#include <string.h>

class CTX81ZDelayNoteHistory
{
public:
    enum { SlotCount = 8 };

    struct TState
    {
        uint16_t History[SlotCount];
        bool Initialized;
    };

    static void Initialize(TState *state, const uint16_t *initialHistory)
    {
        if (state == 0 || initialHistory == 0) return;
        memcpy(state->History, initialHistory, sizeof(state->History));
        state->Initialized = true;
    }

    // Models only F_AAF7's M7836 word update. Slot zero is unconditional;
    // slots 1..7 advance only for (routing[slot] & 3) == 3. Arithmetic wraps
    // exactly as the firmware's 16-bit ADDD/STD sequence does. The derived
    // M77B6 scaling is intentionally a separate, not-yet-modeled stage.
    static bool Advance(TState *state, const uint8_t *routing,
                        const uint16_t *increments, uint8_t *processedMask)
    {
        if (state == 0 || !state->Initialized || routing == 0
            || increments == 0 || processedMask == 0)
            return false;

        uint8_t mask = 0;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if (slot != 0 && (routing[slot] & 0x03u) != 0x03u)
                continue;
            state->History[slot] = static_cast<uint16_t>(
                state->History[slot] + increments[slot]);
            mask |= static_cast<uint8_t>(1u << slot);
        }
        *processedMask = mask;
        return true;
    }

    // F_8525's history initialization is conditional on M782E. The caller
    // computes that firmware condition from the current routing/slot state.
    static bool InitializeSlot(TState *state, unsigned slot,
                               bool m782eActive)
    {
        if (state == 0 || !state->Initialized || slot >= SlotCount)
            return false;
        if (m782eActive) state->History[slot] = 0x3FFFu;
        return true;
    }
};

#endif

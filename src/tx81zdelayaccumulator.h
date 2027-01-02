//
// tx81zdelayaccumulator.h
//
// Host-testable M7796/M77A6 per-slot accumulator from firmware F_A64D.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayaccumulator_h
#define _tx81zdelayaccumulator_h

#include <stdint.h>
#include <string.h>

class CTX81ZDelayAccumulator
{
public:
    enum { SlotCount = 8 };

    struct TState
    {
        uint16_t M7796[SlotCount];
        uint16_t M77A6[SlotCount];
        bool Initialized;
    };

    static void Initialize(TState *state, const uint16_t *m7796,
                           const uint16_t *m77a6)
    {
        if (state == 0 || m7796 == 0 || m77a6 == 0) return;
        memcpy(state->M7796, m7796, sizeof(state->M7796));
        memcpy(state->M77A6, m77a6, sizeof(state->M77A6));
        state->Initialized = true;
    }

    // F_A354 runs before the note-specific F_A155 work. It selects the
    // physical slot through M7846/M7850/M7851 (resolved by the caller), then
    // preserves the two accumulators only for the exact M780E == $1300 case.
    static bool PrepareSlotForNote(TState *state, unsigned resolvedSlot,
                                   uint16_t m780e)
    {
        if (state == 0 || !state->Initialized || resolvedSlot >= SlotCount)
            return false;
        if (m780e != 0x1300u)
        {
            state->M7796[resolvedSlot] = 0;
            state->M77A6[resolvedSlot] = 0;
        }
        return true;
    }

    // Models one F_A64D pass. Each slot first accumulates M780E into
    // M7796 with unsigned saturation. If the stored M7796 is exactly FFFF,
    // M780E is also accumulated into M77A6 with unsigned saturation.
    // The firmware invokes this on the CMI phase opposite F_AAF7.
    static bool Advance(TState *state, const uint16_t *m780e)
    {
        if (state == 0 || !state->Initialized || m780e == 0)
            return false;

        uint16_t stagedM7796[SlotCount];
        uint16_t stagedM77A6[SlotCount];
        memcpy(stagedM7796, state->M7796, sizeof(stagedM7796));
        memcpy(stagedM77A6, state->M77A6, sizeof(stagedM77A6));

        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            const uint32_t sum =
                static_cast<uint32_t>(stagedM7796[slot]) + m780e[slot];
            stagedM7796[slot] = sum > 0xFFFFu
                ? 0xFFFFu : static_cast<uint16_t>(sum);

            if (stagedM7796[slot] == 0xFFFFu)
            {
                const uint32_t accumulated =
                    static_cast<uint32_t>(stagedM77A6[slot]) + m780e[slot];
                stagedM77A6[slot] = accumulated > 0xFFFFu
                    ? 0xFFFFu : static_cast<uint16_t>(accumulated);
            }
        }

        memcpy(state->M7796, stagedM7796, sizeof(stagedM7796));
        memcpy(state->M77A6, stagedM77A6, sizeof(stagedM77A6));
        return true;
    }
};

#endif

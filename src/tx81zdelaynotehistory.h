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

    struct TInitializationResult
    {
        uint8_t M7852;
        uint8_t HistoryResetMask;
        bool WriteM7852;
    };

    // Exact F_8525 history and M7852 branch behavior. Selectors 1/2
    // inspect M782E at the selected LFO source and conditionally set the
    // corresponding M7852 bit. Selectors 0/3 instead conditionally reset the
    // input slot's M7836 history. Every branch then independently checks
    // M782E[0] and may reset slot zero as well.
    static bool InitializeFromF_8525(
        TState *state, unsigned inputSlot, const uint8_t *routing,
        uint8_t lfo1SourceSlot, uint8_t lfo2SourceSlot,
        const uint8_t *m782eFlags, uint8_t currentM7852,
        TInitializationResult *result)
    {
        if (state == 0 || !state->Initialized || inputSlot >= SlotCount
            || routing == 0 || m782eFlags == 0 || result == 0)
            return false;

        TState staged = *state;
        TInitializationResult stagedResult = {};
        stagedResult.M7852 = currentM7852;
        const unsigned selector = routing[inputSlot] & 0x03u;
        if (selector == 1u || selector == 2u)
        {
            const uint8_t source = selector == 1u
                ? lfo1SourceSlot : lfo2SourceSlot;
            if (source < 0x80u)
            {
                if (source >= SlotCount) return false;
                if (m782eFlags[source] != 0)
                {
                    stagedResult.M7852 = static_cast<uint8_t>(
                        stagedResult.M7852 | (selector == 1u ? 0x10u : 0x20u));
                    stagedResult.WriteM7852 = true;
                }
            }
        }
        else if (m782eFlags[inputSlot] != 0)
        {
            staged.History[inputSlot] = 0x3FFFu;
            stagedResult.HistoryResetMask = static_cast<uint8_t>(
                stagedResult.HistoryResetMask | (1u << inputSlot));
        }

        if (m782eFlags[0] != 0)
        {
            staged.History[0] = 0x3FFFu;
            stagedResult.HistoryResetMask = static_cast<uint8_t>(
                stagedResult.HistoryResetMask | 1u);
        }

        *state = staged;
        *result = stagedResult;
        return true;
    }

    // Models only F_AAF7's M7836 word update. increments is the per-slot
    // M781E table output from F_9B02 (not M780E). Slot zero is unconditional;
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

    // Models F_AAF7's derived M77B6 contribution from an already
    // advanced history image. m7d73Base and m7d73Plus8 are the two bytes
    // read from M7D73[slot] and M7D73[slot + 8]; m77a6 is the low byte of
    // the slot's 16-bit M77A6 entry (the firmware loads its high byte into B).
    // M77B6 is the sign extension of the final product's low byte.
    // Slot zero's pre-offset intermediate is returned as M776A.
    static bool CalculateContributions(
        const TState *state, const uint8_t *routing,
        const uint8_t *m7d73Base, const uint8_t *m7d73Plus8,
        const uint16_t *m77a6, int16_t *m77b6,
        uint8_t *slotZeroIntermediate)
    {
        if (state == 0 || !state->Initialized || routing == 0
            || m7d73Base == 0 || m7d73Plus8 == 0 || m77a6 == 0
            || m77b6 == 0 || slotZeroIntermediate == 0)
            return false;

        int16_t staged[SlotCount];
        uint8_t stagedSlotZero = 0;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if (slot != 0 && (routing[slot] & 0x03u) != 0x03u)
            {
                staged[slot] = 0;
                continue;
            }

            const uint32_t shifted =
                static_cast<uint32_t>(state->History[slot]) << 1;
            uint8_t intermediate = static_cast<uint8_t>(shifted >> 8);
            if ((shifted & 0x10000u) != 0)
                intermediate = static_cast<uint8_t>(~intermediate);

            if (slot == 0) stagedSlotZero = intermediate;

            const uint8_t factor = static_cast<uint8_t>(
                m7d73Plus8[slot] + m7d73Base[slot]);
            if (factor == 0)
            {
                staged[slot] = 0;
                continue;
            }

            const uint8_t saturatedFactor =
                (static_cast<unsigned>(m7d73Plus8[slot])
                 + m7d73Base[slot]) > 0xFFu ? 0xFFu : factor;
            const uint8_t firstProductLow = static_cast<uint8_t>(
                static_cast<unsigned>(saturatedFactor)
                * static_cast<uint8_t>(m77a6[slot] >> 8));

            const uint8_t signedFactor =
                static_cast<uint8_t>(intermediate + 0x80u);
            uint16_t product;
            if ((signedFactor & 0x80u) != 0)
            {
                const uint8_t magnitude =
                    static_cast<uint8_t>(0u - signedFactor);
                product = static_cast<uint16_t>(
                    static_cast<unsigned>(magnitude) * firstProductLow);
                product = static_cast<uint16_t>(~product + 1u);
            }
            else
            {
                product = static_cast<uint16_t>(
                    static_cast<unsigned>(signedFactor) * firstProductLow);
            }

            const uint8_t low = static_cast<uint8_t>(product);
            staged[slot] = (low & 0x80u) != 0
                ? static_cast<int16_t>(static_cast<int>(low) - 256)
                : static_cast<int16_t>(low);
        }

        memcpy(m77b6, staged, sizeof(staged));
        *slotZeroIntermediate = stagedSlotZero;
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

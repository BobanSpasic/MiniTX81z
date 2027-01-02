//
// tx81zdelayrefreshstate.h
//
// Persistent, host-testable owner for the shared M7873 table and M0091
// half-selection phase. Scheduling and OPZ writes remain external.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayrefreshstate_h
#define _tx81zdelayrefreshstate_h

#include <stdint.h>
#include <string.h>
#include "tx81zperformanceeffects.h"

class CTX81ZDelayRefreshState
{
public:
    enum { DynamicEntryCount = 32 };

    struct TState
    {
        uint8_t DynamicTable[DynamicEntryCount];
        // F_A68F's selected half is explicit; no startup phase is inferred.
        uint8_t NextHalf;
        bool Initialized;
    };

    static void Initialize(TState *state, unsigned nextHalf,
                           const uint8_t *initialDynamicTable)
    {
        if (state == 0 || nextHalf > 1 || initialDynamicTable == 0) return;
        memcpy(state->DynamicTable, initialDynamicTable, DynamicEntryCount);
        state->NextHalf = static_cast<uint8_t>(nextHalf);
        state->Initialized = true;
    }

    // Applies exactly one F_A68F half using one caller-supplied coherent
    // snapshot. The dynamic table and M0091 phase commit together only if
    // the complete firmware calculation succeeds. Returned writes remain
    // data; this class never performs OPZ I/O.
    static bool ApplyHalf(
        TState *state,
        const CTX81ZDelayControllerRefresh::EntryInput *controllerInputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, uint8_t effectFlags,
        uint8_t effectState,
        CTX81ZDelayFirmwareRefresh::TResult *result)
    {
        if (state == 0 || !state->Initialized || state->NextHalf > 1
            || result == 0)
            return false;

        CTX81ZDelayFirmwareRefresh::TResult staged;
        if (!CTX81ZDelayFirmwareRefresh::UpdateHalf(
                controllerInputs, voiceScale, branchFlags,
                operatorOutputBase, state->DynamicTable, state->NextHalf,
                effectFlags, effectState, &staged))
            return false;

        memcpy(state->DynamicTable, staged.DynamicTable, DynamicEntryCount);
        state->NextHalf ^= 1u;
        memcpy(result, &staged, sizeof(staged));
        return true;
    }
};

#endif

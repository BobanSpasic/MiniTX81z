//
// tx81zdelayrefreshscheduler.h
//
// Pure host model of the DX11 firmware M006D/M7767 Delay refresh triggers.
// This models scheduling only; it does not calculate M7873 or perform OPZ I/O.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayrefreshscheduler_h
#define _tx81zdelayrefreshscheduler_h

#include <stdint.h>

class CTX81ZDelayRefreshScheduler
{
public:
    enum { CountdownAfterNoteOn = 3, MaxActions = 3 };

    enum TAction
    {
        ActionNone = 0,
        ActionECFE,
        ActionA68F
    };

    struct TActions
    {
        TAction Items[MaxActions];
        uint8_t Count;
        uint8_t ECFECount;
        uint8_t A68FCount;

        void Clear()
        {
            Count = ECFECount = A68FCount = 0;
            for (unsigned i = 0; i < MaxActions; ++i)
                Items[i] = ActionNone;
        }

        void Append(TAction action)
        {
            if (Count >= MaxActions) return;
            Items[Count++] = action;
            if (action == ActionECFE) ++ECFECount;
            if (action == ActionA68F) ++A68FCount;
        }
    };

    struct TState
    {
        // Explicitly supplied phase: true means the next CMI takes the
        // firmware branch containing the Delay refresh gate. No power-on
        // phase is assumed by this model.
        bool NextCMIRefreshEligible;
        uint8_t M7767;
    };

    static void Initialize(TState *state, bool nextCMIRefreshEligible,
                           uint8_t initialM7767)
    {
        if (state == 0) return;
        state->NextCMIRefreshEligible = nextCMIRefreshEligible;
        state->M7767 = initialM7767;
    }

    // Called once after a Note On has been processed. When the Delay bit is
    // set and M7767 is zero, firmware primes the countdown and performs two
    // immediate F_A68F passes. F_ECFE precedes them only when EF2D is zero.
    static bool OnNoteOn(TState *state, bool delayEffectEnabled,
                         bool ef2dIsZero, TActions *actions)
    {
        if (actions == 0) return false;
        actions->Clear();
        if (state == 0) return false;
        if (!delayEffectEnabled || state->M7767 != 0) return true;

        state->M7767 = CountdownAfterNoteOn;
        if (ef2dIsZero) actions->Append(ActionECFE);
        actions->Append(ActionA68F);
        actions->Append(ActionA68F);
        return true;
    }

    // Called once for every CMI. The phase advances on every entry, but
    // countdown/deferred refresh work occurs only on the eligible branch.
    static bool OnCMI(TState *state, bool delayEffectEnabled,
                      TActions *actions)
    {
        if (actions == 0) return false;
        actions->Clear();
        if (state == 0) return false;

        const bool eligible = state->NextCMIRefreshEligible;
        state->NextCMIRefreshEligible = !state->NextCMIRefreshEligible;
        if (!eligible) return true;

        if (delayEffectEnabled && state->M7767 != 0)
        {
            --state->M7767;
            return true;
        }

        actions->Append(ActionECFE);
        actions->Append(ActionA68F);
        return true;
    }
};

#endif

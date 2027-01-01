//
// tx81zdelayrefreshbank.h
//
// Fixed four-chip owner for independent native Delay refresh transactions.
// Each chip retains its own M7767/M006D scheduler state, M7873 table and
// M0091 half selector. Firmware inputs and OPZ writes remain caller-owned.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayrefreshbank_h
#define _tx81zdelayrefreshbank_h

#include <stdint.h>
#include <string.h>
#include "tx81zdelayrefreshcoordinator.h"

class CTX81ZDelayRefreshBank
{
public:
    enum { ChipCount = 4 };

    CTX81ZDelayRefreshBank() { memset(m_Initialized, 0, sizeof(m_Initialized)); }

    bool InitializeChip(unsigned chip, bool nextCMIRefreshEligible,
                        uint8_t initialM7767, unsigned nextHalf,
                        const uint8_t *initialDynamicTable)
    {
        if (chip >= ChipCount || initialDynamicTable == 0
            || (m_Initialized[chip] && m_Coordinator[chip].IsBusy()))
            return false;
        CTX81ZDelayRefreshCoordinator::TState staged;
        if (!CTX81ZDelayRefreshCoordinator::Initialize(
                &staged, nextCMIRefreshEligible, initialM7767,
                nextHalf, initialDynamicTable))
            return false;
        m_State[chip] = staged;
        m_Initialized[chip] = true;
        return true;
    }

    bool BeginCMI(unsigned chip, bool delayEffectEnabled,
                  CTX81ZDelayRefreshCoordinator::TPlan *plan)
    {
        return IsInitialized(chip) &&
            m_Coordinator[chip].BeginCMI(&m_State[chip],
                                         delayEffectEnabled, plan);
    }

    bool BeginNoteOn(unsigned chip, bool delayEffectEnabled,
                     bool ef2dIsZero,
                     CTX81ZDelayRefreshCoordinator::TPlan *plan)
    {
        return IsInitialized(chip) &&
            m_Coordinator[chip].BeginNoteOn(&m_State[chip],
                delayEffectEnabled, ef2dIsZero, plan);
    }

    bool CompleteECFE(unsigned chip)
    {
        return IsInitialized(chip) && m_Coordinator[chip].CompleteECFE();
    }

    bool ApplyNextA68F(
        unsigned chip,
        const CTX81ZDelayControllerRefresh::EntryInput *controllerInputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, uint8_t effectFlags,
        uint8_t effectState, CTX81ZDelayFirmwareRefresh::TResult *result)
    {
        return IsInitialized(chip) &&
            m_Coordinator[chip].ApplyNextA68F(&m_State[chip],
                controllerInputs, voiceScale, branchFlags, operatorOutputBase,
                effectFlags, effectState, result);
    }

    bool GetPendingA68FResult(
        unsigned chip, CTX81ZDelayFirmwareRefresh::TResult *result) const
    {
        return IsInitialized(chip) &&
            m_Coordinator[chip].GetPendingA68FResult(result);
    }

    bool CompleteNextA68F(unsigned chip)
    {
        return IsInitialized(chip) &&
            m_Coordinator[chip].CompleteNextA68F(&m_State[chip]);
    }

    bool IsBusy(unsigned chip) const
    {
        return IsInitialized(chip) && m_Coordinator[chip].IsBusy();
    }

    bool HasPendingA68F(unsigned chip) const
    {
        return IsInitialized(chip) && m_Coordinator[chip].HasPendingA68F();
    }

    bool GetChipState(unsigned chip,
                      CTX81ZDelayRefreshCoordinator::TState *state) const
    {
        if (!IsInitialized(chip) || state == 0) return false;
        memcpy(state, &m_State[chip], sizeof(*state));
        return true;
    }

private:
    bool IsInitialized(unsigned chip) const
    { return chip < ChipCount && m_Initialized[chip]; }

    CTX81ZDelayRefreshCoordinator::TState m_State[ChipCount];
    CTX81ZDelayRefreshCoordinator m_Coordinator[ChipCount];
    bool m_Initialized[ChipCount];
};

#endif

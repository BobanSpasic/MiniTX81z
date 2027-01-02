//
// tx81zdelayrefreshbank.h
//
// One firmware CPU scheduler shared by all four OPZ chips. Each chip keeps
// only its own M7873 table, M0091 half selector and pending OPZ write batch.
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
    typedef CTX81ZDelayRefreshCoordinator::TPlan TPlan;
    typedef CTX81ZDelayRefreshCoordinator::TStep TStep;

    CTX81ZDelayRefreshBank()
        : m_SchedulerInitialized(false), m_NextStep(0), m_StepCount(0),
          m_Active(false)
    {
        memset(m_Initialized, 0, sizeof(m_Initialized));
        memset(m_Pending, 0, sizeof(m_Pending));
        memset(m_Completed, 0, sizeof(m_Completed));
        memset(m_PendingHalf, 0, sizeof(m_PendingHalf));
        ClearPlan();
        memset(m_PendingResult, 0, sizeof(m_PendingResult));
    }

    bool InitializeScheduler(bool nextCMIRefreshEligible, uint8_t initialM7767)
    {
        if (m_Active) return false;
        CTX81ZDelayRefreshScheduler::Initialize(
            &m_Scheduler, nextCMIRefreshEligible, initialM7767);
        m_SchedulerInitialized = true;
        return true;
    }

    bool InitializeChip(unsigned chip, unsigned nextHalf,
                        const uint8_t *initialDynamicTable)
    {
        if (chip >= ChipCount || nextHalf > 1 || initialDynamicTable == 0
            || m_Active)
            return false;
        CTX81ZDelayRefreshState::TState staged;
        CTX81ZDelayRefreshState::Initialize(&staged, nextHalf,
                                             initialDynamicTable);
        if (!staged.Initialized) return false;
        m_State[chip] = staged;
        m_Initialized[chip] = true;
        m_Pending[chip] = false;
        m_Completed[chip] = false;
        return true;
    }

    // Exactly one call per CPU Timer-2 CMI event, irrespective of OPZ count.
    bool BeginCMI(bool delayEffectEnabled, TPlan *plan)
    {
        if (!m_SchedulerInitialized || !AllChipsInitialized()
            || m_Active || plan == 0)
            return false;
        CTX81ZDelayRefreshScheduler::TActions actions;
        if (!CTX81ZDelayRefreshScheduler::OnCMI(
                &m_Scheduler, delayEffectEnabled, &actions))
            return false;
        return PublishPlan(actions, plan);
    }

    // One Note On primes the single firmware M7767 countdown once. The
    // resulting F_A68F passes are fanned out to every installed OPZ chip.
    bool BeginNoteOn(bool delayEffectEnabled, bool ef2dIsZero, TPlan *plan)
    {
        if (!m_SchedulerInitialized || !AllChipsInitialized()
            || m_Active || plan == 0)
            return false;
        CTX81ZDelayRefreshScheduler::TActions actions;
        if (!CTX81ZDelayRefreshScheduler::OnNoteOn(
                &m_Scheduler, delayEffectEnabled, ef2dIsZero, &actions))
            return false;
        return PublishPlan(actions, plan);
    }

    // F_ECFE updates the one shared effect overlay and is acknowledged once.
    bool CompleteECFE()
    {
        if (!m_Active || m_NextStep >= m_StepCount
            || m_Steps[m_NextStep] != CTX81ZDelayRefreshCoordinator::StepECFE)
            return false;
        AdvanceStep();
        return true;
    }

    bool ApplyNextA68F(
        unsigned chip,
        const CTX81ZDelayControllerRefresh::EntryInput *controllerInputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, uint8_t effectFlags,
        uint8_t effectState, CTX81ZDelayFirmwareRefresh::TResult *result)
    {
        if (!IsCurrentA68F() || chip >= ChipCount || !m_Initialized[chip]
            || m_Pending[chip] || m_Completed[chip] || result == 0)
            return false;

        CTX81ZDelayFirmwareRefresh::TResult staged;
        if (!CTX81ZDelayFirmwareRefresh::UpdateHalf(
                controllerInputs, voiceScale, branchFlags,
                operatorOutputBase, m_State[chip].DynamicTable,
                m_State[chip].NextHalf, effectFlags, effectState, &staged))
            return false;

        m_PendingHalf[chip] = m_State[chip].NextHalf;
        memcpy(&m_PendingResult[chip], &staged, sizeof(staged));
        memcpy(result, &staged, sizeof(staged));
        m_Pending[chip] = true;
        return true;
    }

    bool GetPendingA68FResult(
        unsigned chip, CTX81ZDelayFirmwareRefresh::TResult *result) const
    {
        if (chip >= ChipCount || !m_Pending[chip] || result == 0)
            return false;
        memcpy(result, &m_PendingResult[chip], sizeof(*result));
        return true;
    }

    // Each chip commits only after its own complete OPZ write batch succeeds.
    // The global plan advances only after all four chip batches are committed.
    bool CompleteNextA68F(unsigned chip)
    {
        if (!IsCurrentA68F() || chip >= ChipCount || !m_Pending[chip]
            || m_Completed[chip]
            || m_State[chip].NextHalf != m_PendingHalf[chip])
            return false;

        memcpy(m_State[chip].DynamicTable, m_PendingResult[chip].DynamicTable,
               CTX81ZDelayRefreshState::DynamicEntryCount);
        m_State[chip].NextHalf ^= 1u;
        m_Pending[chip] = false;
        m_Completed[chip] = true;

        for (unsigned i = 0; i < ChipCount; ++i)
            if (!m_Completed[i]) return true;
        AdvanceStep();
        return true;
    }

    bool IsBusy(unsigned chip) const
    { return chip < ChipCount && m_Active; }
    bool IsBusy() const { return m_Active; }

    bool HasPendingA68F(unsigned chip) const
    { return chip < ChipCount && m_Pending[chip]; }

    bool GetChipState(unsigned chip,
                      CTX81ZDelayRefreshCoordinator::TState *state) const
    {
        if (chip >= ChipCount || !m_Initialized[chip] || state == 0
            || !m_SchedulerInitialized)
            return false;
        state->Scheduler = m_Scheduler;
        state->Refresh = m_State[chip];
        return true;
    }

    bool GetSchedulerState(CTX81ZDelayRefreshScheduler::TState *state) const
    {
        if (!m_SchedulerInitialized || state == 0) return false;
        *state = m_Scheduler;
        return true;
    }

private:
    bool AllChipsInitialized() const
    {
        for (unsigned i = 0; i < ChipCount; ++i)
            if (!m_Initialized[i]) return false;
        return true;
    }

    bool IsCurrentA68F() const
    {
        return m_Active && m_NextStep < m_StepCount
            && m_Steps[m_NextStep] == CTX81ZDelayRefreshCoordinator::StepA68F;
    }

    bool PublishPlan(const CTX81ZDelayRefreshScheduler::TActions &actions,
                     TPlan *plan)
    {
        if (actions.Count > CTX81ZDelayRefreshScheduler::MaxActions)
            return false;
        ClearPlan();
        for (unsigned i = 0; i < actions.Count; ++i)
        {
            if (actions.Items[i] == CTX81ZDelayRefreshScheduler::ActionECFE)
                m_Steps[i] = CTX81ZDelayRefreshCoordinator::StepECFE;
            else if (actions.Items[i] == CTX81ZDelayRefreshScheduler::ActionA68F)
                m_Steps[i] = CTX81ZDelayRefreshCoordinator::StepA68F;
            else
                return false;
        }
        m_StepCount = actions.Count;
        m_Active = m_StepCount != 0;
        m_NextStep = 0;
        memset(m_Completed, 0, sizeof(m_Completed));
        memset(m_Pending, 0, sizeof(m_Pending));
        plan->Count = m_StepCount;
        for (unsigned i = 0; i < m_StepCount; ++i)
            plan->Steps[i] = m_Steps[i];
        return true;
    }

    void ClearPlan()
    {
        m_NextStep = 0;
        m_StepCount = 0;
        for (unsigned i = 0; i < CTX81ZDelayRefreshScheduler::MaxActions; ++i)
            m_Steps[i] = CTX81ZDelayRefreshCoordinator::StepNone;
    }

    void AdvanceStep()
    {
        ++m_NextStep;
        memset(m_Completed, 0, sizeof(m_Completed));
        memset(m_Pending, 0, sizeof(m_Pending));
        if (m_NextStep >= m_StepCount)
        {
            m_Active = false;
            ClearPlan();
        }
    }

    CTX81ZDelayRefreshScheduler::TState m_Scheduler;
    CTX81ZDelayRefreshState::TState m_State[ChipCount];
    CTX81ZDelayFirmwareRefresh::TResult m_PendingResult[ChipCount];
    uint8_t m_PendingHalf[ChipCount];
    bool m_Initialized[ChipCount];
    bool m_Pending[ChipCount];
    bool m_Completed[ChipCount];
    bool m_SchedulerInitialized;
    TStep m_Steps[CTX81ZDelayRefreshScheduler::MaxActions];
    unsigned m_NextStep;
    unsigned m_StepCount;
    bool m_Active;
};

#endif

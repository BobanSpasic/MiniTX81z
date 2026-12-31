//
// tx81zdelayrefreshcoordinator.h
//
// Serialized host-side coordinator for firmware Delay refresh triggers and
// the persistent M7873 table. External F_ECFE and OPZ I/O remain caller-owned.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayrefreshcoordinator_h
#define _tx81zdelayrefreshcoordinator_h

#include <stdint.h>
#include "tx81zdelayrefreshscheduler.h"
#include "tx81zdelayrefreshstate.h"
#include <string.h>

class CTX81ZDelayRefreshCoordinator
{
public:
    enum { MaxSteps = CTX81ZDelayRefreshScheduler::MaxActions };

    enum TStep
    {
        StepNone = 0,
        StepECFE,
        StepA68F
    };

    struct TPlan
    {
        TStep Steps[MaxSteps];
        uint8_t Count;
    };

    struct TState
    {
        CTX81ZDelayRefreshScheduler::TState Scheduler;
        CTX81ZDelayRefreshState::TState Refresh;
    };

    static bool Initialize(TState *state, bool nextCMIRefreshEligible,
                           uint8_t initialM7767, unsigned nextHalf,
                           const uint8_t *initialDynamicTable)
    {
        if (state == 0 || initialDynamicTable == 0 || nextHalf > 1)
            return false;
        CTX81ZDelayRefreshScheduler::Initialize(
            &state->Scheduler, nextCMIRefreshEligible, initialM7767);
        CTX81ZDelayRefreshState::Initialize(
            &state->Refresh, nextHalf, initialDynamicTable);
        return state->Refresh.Initialized;
    }

    CTX81ZDelayRefreshCoordinator()
        : m_NextStep(0), m_StepCount(0), m_Active(false),
          m_PendingA68F(false), m_PendingHalf(0), m_ActiveState(0)
    {
        ClearPlan();
        memset(&m_PendingResult, 0, sizeof(m_PendingResult));
    }

    // Begin one firmware CMI event. The scheduler's M006D/M7767 state
    // advances here; any returned actions must be completed in order.
    bool BeginCMI(TState *state, bool delayEffectEnabled, TPlan *plan)
    {
        if (!CanBegin(state, plan)) return false;
        CTX81ZDelayRefreshScheduler::TActions actions;
        if (!CTX81ZDelayRefreshScheduler::OnCMI(
                &state->Scheduler, delayEffectEnabled, &actions))
            return false;
        return PublishPlan(state, actions, plan);
    }

    // Begin one Note On refresh burst. This does not itself execute F_ECFE
    // or F_A68F; the caller must acknowledge F_ECFE before applying a half.
    bool BeginNoteOn(TState *state, bool delayEffectEnabled,
                     bool ef2dIsZero, TPlan *plan)
    {
        if (!CanBegin(state, plan)) return false;
        CTX81ZDelayRefreshScheduler::TActions actions;
        if (!CTX81ZDelayRefreshScheduler::OnNoteOn(
                &state->Scheduler, delayEffectEnabled, ef2dIsZero, &actions))
            return false;
        return PublishPlan(state, actions, plan);
    }

    // Acknowledge that the caller has executed the next external F_ECFE
    // action. It cannot be skipped or acknowledged out of order.
    bool CompleteECFE()
    {
        if (!m_Active || m_NextStep >= m_StepCount
            || m_Steps[m_NextStep] != StepECFE)
            return false;
        ++m_NextStep;
        UpdateActive();
        return true;
    }

    // Prepare the next F_A68F half using a fresh coherent snapshot.
    // This does not commit M7873 or advance the plan: the caller must apply
    // every returned OPZ write, then call CompleteNextA68F().
    bool ApplyNextA68F(
        TState *state,
        const CTX81ZDelayControllerRefresh::EntryInput *controllerInputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, uint8_t effectFlags,
        uint8_t effectState,
        CTX81ZDelayFirmwareRefresh::TResult *result)
    {
        if (!m_Active || m_PendingA68F || state == 0
            || state != m_ActiveState
            || !state->Refresh.Initialized
            || m_NextStep >= m_StepCount
            || m_Steps[m_NextStep] != StepA68F || result == 0)
            return false;
        CTX81ZDelayFirmwareRefresh::TResult staged;
        if (!CTX81ZDelayFirmwareRefresh::UpdateHalf(
                controllerInputs, voiceScale, branchFlags,
                operatorOutputBase, state->Refresh.DynamicTable,
                state->Refresh.NextHalf, effectFlags, effectState, &staged))
            return false;
        m_PendingHalf = state->Refresh.NextHalf;
        memcpy(&m_PendingResult, &staged, sizeof(staged));
        memcpy(result, &staged, sizeof(staged));
        m_PendingA68F = true;
        return true;
    }

    // Re-read the exact prepared writes if a hardware write batch needs to
    // be retried. No new snapshot/calculation is performed.
    bool GetPendingA68FResult(
        CTX81ZDelayFirmwareRefresh::TResult *result) const
    {
        if (!m_PendingA68F || result == 0) return false;
        memcpy(result, &m_PendingResult, sizeof(*result));
        return true;
    }

    // Call only after all OPZ writes from the prepared result succeeded.
    // The persistent M7873 table and half phase then commit atomically.
    bool CompleteNextA68F(TState *state)
    {
        if (!m_Active || !m_PendingA68F || state == 0
            || state != m_ActiveState
            || !state->Refresh.Initialized
            || state->Refresh.NextHalf != m_PendingHalf
            || m_NextStep >= m_StepCount
            || m_Steps[m_NextStep] != StepA68F)
            return false;
        memcpy(state->Refresh.DynamicTable, m_PendingResult.DynamicTable,
               CTX81ZDelayRefreshState::DynamicEntryCount);
        state->Refresh.NextHalf ^= 1u;
        m_PendingA68F = false;
        ++m_NextStep;
        UpdateActive();
        return true;
    }

    bool IsBusy() const { return m_Active; }
    bool HasPendingA68F() const { return m_PendingA68F; }

private:
    bool CanBegin(const TState *state, const TPlan *plan) const
    { return state != 0 && state->Refresh.Initialized && plan != 0 && !m_Active; }

    bool PublishPlan(TState *state,
                     const CTX81ZDelayRefreshScheduler::TActions &actions,
                     TPlan *plan)
    {
        if (actions.Count > MaxSteps) return false;
        ClearPlan();
        for (unsigned i = 0; i < actions.Count; ++i)
        {
            const TStep step = actions.Items[i]
                == CTX81ZDelayRefreshScheduler::ActionECFE ? StepECFE
                : actions.Items[i]
                == CTX81ZDelayRefreshScheduler::ActionA68F ? StepA68F
                : StepNone;
            if (step == StepNone) return false;
            m_Steps[i] = step;
        }
        m_StepCount = actions.Count;
        m_Active = m_StepCount != 0;
        m_ActiveState = m_Active ? state : 0;
        plan->Count = m_StepCount;
        for (unsigned i = 0; i < m_StepCount; ++i)
            plan->Steps[i] = m_Steps[i];
        return true;
    }

    void ClearPlan()
    {
        m_NextStep = 0;
        m_StepCount = 0;
        for (unsigned i = 0; i < MaxSteps; ++i)
            m_Steps[i] = StepNone;
    }

    void UpdateActive()
    {
        if (m_NextStep >= m_StepCount)
        {
            m_Active = false;
            m_ActiveState = 0;
        }
    }

    TStep m_Steps[MaxSteps];
    unsigned m_NextStep;
    unsigned m_StepCount;
    bool m_Active;
    bool m_PendingA68F;
    uint8_t m_PendingHalf;
    // A plan is bound to the exact per-chip state object that scheduled it.
    // The caller must keep that object alive until the plan completes.
    TState *m_ActiveState;
    CTX81ZDelayFirmwareRefresh::TResult m_PendingResult;
};

#endif

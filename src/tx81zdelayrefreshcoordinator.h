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
        : m_Active(false), m_NextStep(0), m_StepCount(0)
    {
        ClearPlan();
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
        return PublishPlan(actions, plan);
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
        return PublishPlan(actions, plan);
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

    // Apply the next F_A68F half using a fresh caller-supplied coherent
    // snapshot. Failed calculations do not consume the step or mutate the
    // persistent table. The caller performs the returned OPZ writes.
    bool ApplyNextA68F(
        TState *state,
        const CTX81ZDelayControllerRefresh::EntryInput *controllerInputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, uint8_t effectFlags,
        uint8_t effectState,
        CTX81ZDelayFirmwareRefresh::TResult *result)
    {
        if (!m_Active || state == 0 || m_NextStep >= m_StepCount
            || m_Steps[m_NextStep] != StepA68F)
            return false;
        if (!CTX81ZDelayRefreshState::ApplyHalf(
                &state->Refresh, controllerInputs, voiceScale, branchFlags,
                operatorOutputBase, effectFlags, effectState, result))
            return false;
        ++m_NextStep;
        UpdateActive();
        return true;
    }

    bool IsBusy() const { return m_Active; }

private:
    bool CanBegin(const TState *state, const TPlan *plan) const
    { return state != 0 && state->Refresh.Initialized && plan != 0 && !m_Active; }

    bool PublishPlan(const CTX81ZDelayRefreshScheduler::TActions &actions,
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
    { if (m_NextStep >= m_StepCount) m_Active = false; }

    TStep m_Steps[MaxSteps];
    unsigned m_NextStep;
    unsigned m_StepCount;
    bool m_Active;
};

#endif

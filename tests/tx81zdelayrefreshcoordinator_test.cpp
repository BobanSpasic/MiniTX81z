#include "../src/tx81zdelayrefreshcoordinator.h"
#include <assert.h>
#include <string.h>

using Coordinator = CTX81ZDelayRefreshCoordinator;

int main()
{
    Coordinator coordinator;
    Coordinator::TState state;
    uint8_t initial[32];
    for (unsigned i = 0; i < 32; ++i)
        initial[i] = static_cast<uint8_t>(i * 7u);
    assert(Coordinator::Initialize(&state, false, 0, 1, initial));

    Coordinator::TPlan plan;
    assert(coordinator.BeginNoteOn(&state, true, true, &plan));
    assert(coordinator.IsBusy());
    assert(plan.Count == 3);
    assert(plan.Steps[0] == Coordinator::StepECFE);
    assert(plan.Steps[1] == Coordinator::StepA68F);
    assert(plan.Steps[2] == Coordinator::StepA68F);

    // No new CMI/Note On may interleave with this ordered burst.
    Coordinator::TPlan rejected;
    assert(!coordinator.BeginCMI(&state, true, &rejected));
    assert(!coordinator.ApplyNextA68F(&state, 0, 0, 0, 0, 0, 0, 0));

    CTX81ZDelayControllerRefresh::EntryInput controller[8] = {};
    uint8_t voiceScale[32], branchFlags[8], outputBase[32];
    for (unsigned i = 0; i < 32; ++i)
    {
        voiceScale[i] = 0xFF;
        outputBase[i] = static_cast<uint8_t>(i * 3u);
    }
    for (unsigned i = 0; i < 8; ++i)
        branchFlags[i] = static_cast<uint8_t>(i & 7u);

    CTX81ZDelayFirmwareRefresh::TResult result;
    memset(&result, 0, sizeof(result));
    // F_ECFE must be acknowledged first.
    assert(!coordinator.ApplyNextA68F(&state, controller, voiceScale,
        branchFlags, outputBase, 0, 0, &result));
    assert(coordinator.CompleteECFE());
    assert(coordinator.ApplyNextA68F(&state, controller, voiceScale,
        branchFlags, outputBase, 0, 0, &result));
    assert(coordinator.HasPendingA68F());
    assert(state.Refresh.NextHalf == 1); // Not committed before OPZ writes.
    CTX81ZDelayFirmwareRefresh::TResult retry;
    assert(coordinator.GetPendingA68FResult(&retry));
    assert(retry.WriteCount == result.WriteCount);
    assert(retry.ControllerWriteCount == result.ControllerWriteCount);
    assert(retry.OperatorWriteCount == result.OperatorWriteCount);
    assert(memcmp(retry.DynamicTable, result.DynamicTable, 32) == 0);
    for (unsigned i = 0; i < result.WriteCount; ++i)
    {
        assert(retry.Writes[i].Register == result.Writes[i].Register);
        assert(retry.Writes[i].Value == result.Writes[i].Value);
    }
    assert(!coordinator.CompleteECFE()); // Wrong action while A68F is pending.
    assert(coordinator.CompleteNextA68F(&state)); // Caller confirms writes.
    assert(state.Refresh.NextHalf == 0);
    assert(coordinator.IsBusy());

    // A new coherent snapshot is supplied for the second half.
    controller[0].previousController = 1;
    assert(coordinator.ApplyNextA68F(&state, controller, voiceScale,
        branchFlags, outputBase, 0, 0, &result));
    assert(state.Refresh.NextHalf == 0);
    assert(coordinator.CompleteNextA68F(&state));
    assert(state.Refresh.NextHalf == 1);
    assert(!coordinator.IsBusy());

    // M006D phase and M7767 countdown are owned by the same state.
    assert(state.Scheduler.M7767 == 3);
    assert(coordinator.BeginCMI(&state, true, &plan));
    assert(plan.Count == 0); // explicitly initialized ineligible CMI phase
    assert(!coordinator.IsBusy());
    assert(coordinator.BeginCMI(&state, true, &plan));
    assert(plan.Count == 0); // eligible visit decrements M7767
    assert(state.Scheduler.M7767 == 2);

    // With Delay disabled, eligible CMI produces ECFE then one A68F.
    assert(coordinator.BeginCMI(&state, false, &plan));
    assert(plan.Count == 0); // ineligible phase
    assert(coordinator.BeginCMI(&state, false, &plan));
    assert(plan.Count == 2);
    assert(plan.Steps[0] == Coordinator::StepECFE);
    assert(plan.Steps[1] == Coordinator::StepA68F);
    assert(coordinator.CompleteECFE());
    assert(coordinator.ApplyNextA68F(&state, controller, voiceScale,
        branchFlags, outputBase, 0, 0, &result));
    assert(coordinator.IsBusy());
    assert(coordinator.CompleteNextA68F(&state));
    assert(!coordinator.IsBusy());

    // A refresh plan is bound to the exact per-chip state that scheduled
    // it. Accidentally passing another chip's state must not calculate or
    // commit that chip's table under this coordinator's pending transaction.
    Coordinator otherCoordinator;
    Coordinator::TState otherState;
    assert(Coordinator::Initialize(&otherState, true, 0, 1, initial));
    assert(otherCoordinator.BeginCMI(&state, false, &plan));
    assert(plan.Count == 0); // current alternating CMI phase is ineligible
    assert(otherCoordinator.BeginCMI(&state, false, &plan));
    assert(plan.Count == 2);
    assert(otherCoordinator.CompleteECFE());
    const uint8_t otherBefore[32] = {
        0,7,14,21,28,35,42,49,56,63,70,77,84,91,98,105,
        112,119,126,133,140,147,154,161,168,175,182,189,196,203,210,217
    };
    assert(memcmp(otherState.Refresh.DynamicTable, otherBefore, 32) == 0);
    assert(!otherCoordinator.ApplyNextA68F(&otherState, controller,
        voiceScale, branchFlags, outputBase, 0, 0, &result));
    assert(otherCoordinator.ApplyNextA68F(&state, controller, voiceScale,
        branchFlags, outputBase, 0, 0, &result));
    assert(!otherCoordinator.CompleteNextA68F(&otherState));
    assert(otherCoordinator.CompleteNextA68F(&state));
    assert(!otherCoordinator.IsBusy());

    // An empty scheduler event does not lock the coordinator.
    assert(coordinator.BeginNoteOn(&state, false, true, &plan));
    assert(plan.Count == 0 && !coordinator.IsBusy());
    return 0;
}

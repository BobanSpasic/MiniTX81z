#include "../src/tx81zdelayrefreshscheduler.h"
#include <assert.h>

using Scheduler = CTX81ZDelayRefreshScheduler;

static void expect(const Scheduler::TActions &a,
                   Scheduler::TAction first,
                   Scheduler::TAction second = Scheduler::ActionNone,
                   Scheduler::TAction third = Scheduler::ActionNone)
{
    const unsigned count = third != Scheduler::ActionNone ? 3u :
                           second != Scheduler::ActionNone ? 2u :
                           first != Scheduler::ActionNone ? 1u : 0u;
    assert(a.Count == count);
    if (count > 0) assert(a.Items[0] == first);
    if (count > 1) assert(a.Items[1] == second);
    if (count > 2) assert(a.Items[2] == third);
}

int main()
{
    Scheduler::TState state;
    Scheduler::TActions actions;

    // Explicit phase: first CMI is ineligible; second is eligible.
    Scheduler::Initialize(&state, false, 0);
    assert(Scheduler::OnCMI(&state, false, &actions));
    expect(actions, Scheduler::ActionNone);
    assert(state.NextCMIRefreshEligible);
    assert(Scheduler::OnCMI(&state, false, &actions));
    expect(actions, Scheduler::ActionECFE, Scheduler::ActionA68F);
    assert(!state.NextCMIRefreshEligible);

    // With Delay disabled, each eligible CMI refreshes and never consumes
    // the M7767 countdown.
    Scheduler::Initialize(&state, true, 2);
    assert(Scheduler::OnCMI(&state, false, &actions));
    expect(actions, Scheduler::ActionECFE, Scheduler::ActionA68F);
    assert(state.M7767 == 2);
    assert(Scheduler::OnCMI(&state, false, &actions));
    expect(actions, Scheduler::ActionNone);
    assert(state.M7767 == 2);

    // Note-On burst is gated by Delay and a zero countdown.
    Scheduler::Initialize(&state, true, 0);
    assert(Scheduler::OnNoteOn(&state, false, true, &actions));
    expect(actions, Scheduler::ActionNone);
    assert(state.M7767 == 0);
    assert(Scheduler::OnNoteOn(&state, true, false, &actions));
    expect(actions, Scheduler::ActionA68F, Scheduler::ActionA68F);
    assert(actions.ECFECount == 0 && actions.A68FCount == 2);
    assert(state.M7767 == 3);

    // A second Note On while primed does not repeat the burst.
    assert(Scheduler::OnNoteOn(&state, true, true, &actions));
    expect(actions, Scheduler::ActionNone);
    assert(state.M7767 == 3);

    // Three eligible CMI visits decrement; intervening ineligible visits
    // neither decrement nor refresh. The next eligible visit refreshes.
    for (unsigned remaining = 2; remaining != 0; --remaining)
    {
        assert(Scheduler::OnCMI(&state, true, &actions));
        expect(actions, Scheduler::ActionNone);
        assert(state.M7767 == 3); // ineligible phase
        assert(Scheduler::OnCMI(&state, true, &actions));
        expect(actions, Scheduler::ActionNone);
        assert(state.M7767 == remaining);
    }
    assert(Scheduler::OnCMI(&state, true, &actions));
    expect(actions, Scheduler::ActionNone);
    assert(state.M7767 == 1);
    assert(Scheduler::OnCMI(&state, true, &actions));
    expect(actions, Scheduler::ActionNone);
    assert(state.M7767 == 0);
    assert(Scheduler::OnCMI(&state, true, &actions));
    expect(actions, Scheduler::ActionNone); // ineligible
    assert(Scheduler::OnCMI(&state, true, &actions));
    expect(actions, Scheduler::ActionECFE, Scheduler::ActionA68F);
    assert(state.M7767 == 0);

    // When EF2D is zero, ECFE must precede both immediate F_A68F calls.
    assert(Scheduler::OnNoteOn(&state, true, true, &actions));
    expect(actions, Scheduler::ActionECFE,
           Scheduler::ActionA68F, Scheduler::ActionA68F);
    assert(actions.ECFECount == 1 && actions.A68FCount == 2);

    // Null output/state is rejected without dereferencing it.
    assert(!Scheduler::OnCMI(0, true, &actions));
    assert(!Scheduler::OnNoteOn(&state, true, true, 0));
    return 0;
}

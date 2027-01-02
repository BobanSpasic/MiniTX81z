#include "../src/tx81zdelayrefreshbank.h"
#include <assert.h>
#include <string.h>

int main()
{
    CTX81ZDelayRefreshBank bank;
    uint8_t tables[4][32];
    for (unsigned chip = 0; chip < 4; ++chip)
        for (unsigned i = 0; i < 32; ++i)
            tables[chip][i] = static_cast<uint8_t>(chip * 37u + i * 3u);

    assert(!bank.BeginCMI(true, 0));
    assert(bank.InitializeScheduler(false, 0));
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(bank.InitializeChip(chip, chip & 1u, tables[chip]));
    assert(!bank.InitializeChip(4, 0, tables[0]));

    CTX81ZDelayRefreshBank::TPlan plan;
    assert(bank.BeginNoteOn(true, true, &plan));
    assert(plan.Count == 3);
    assert(plan.Steps[0] == CTX81ZDelayRefreshCoordinator::StepECFE);
    assert(plan.Steps[1] == CTX81ZDelayRefreshCoordinator::StepA68F);
    assert(plan.Steps[2] == CTX81ZDelayRefreshCoordinator::StepA68F);
    assert(bank.IsBusy());
    assert(!bank.BeginCMI(false, &plan));

    // The shared effect overlay is updated once, not once per chip.
    assert(bank.CompleteECFE());
    assert(!bank.CompleteECFE());

    CTX81ZDelayControllerRefresh::EntryInput controller[8] = {};
    uint8_t voiceScale[32], branchFlags[8], outputBase[32];
    memset(voiceScale, 0xFF, sizeof(voiceScale));
    memset(branchFlags, 0, sizeof(branchFlags));
    memset(outputBase, 0, sizeof(outputBase));

    // One global F_A68F pass fans out to all four OPZs. Each chip has its own
    // write acknowledgement and retains an identical pending batch on retry.
    CTX81ZDelayFirmwareRefresh::TResult result[4], retry;
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(bank.ApplyNextA68F(chip, controller, voiceScale, branchFlags,
            outputBase, 0, 0, &result[chip]));
    assert(bank.GetPendingA68FResult(2, &retry));
    assert(memcmp(&retry, &result[2], sizeof(retry)) == 0);
    assert(!bank.ApplyNextA68F(2, controller, voiceScale, branchFlags,
        outputBase, 0, 0, &retry));

    // No chip may advance the shared plan until all four write batches commit.
    for (unsigned chip = 0; chip < 3; ++chip)
        assert(bank.CompleteNextA68F(chip));
    assert(bank.IsBusy());
    assert(bank.CompleteNextA68F(3));
    assert(bank.IsBusy());

    for (unsigned chip = 0; chip < 4; ++chip)
    {
        CTX81ZDelayRefreshCoordinator::TState state;
        assert(bank.GetChipState(chip, &state));
        assert(state.Refresh.NextHalf == static_cast<uint8_t>((chip & 1u) ^ 1u));
    }

    // Second F_A68F pass repeats the fan-out and commits each local half.
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(bank.ApplyNextA68F(chip, controller, voiceScale, branchFlags,
            outputBase, 0, 0, &result[chip]));
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(bank.CompleteNextA68F(chip));
    assert(!bank.IsBusy());

    // CMI phase and M7767 are one shared CPU state; snapshots from every
    // chip expose the same scheduler bytes, while M0091 remains local.
    CTX81ZDelayRefreshScheduler::TState scheduler;
    assert(bank.GetSchedulerState(&scheduler));
    assert(scheduler.M7767 == 3);
    assert(bank.BeginCMI(true, &plan)); // first CMI: ineligible branch
    assert(plan.Count == 0);
    assert(bank.BeginCMI(true, &plan)); // second CMI: decrement global M7767
    assert(plan.Count == 0);
    assert(bank.GetSchedulerState(&scheduler));
    assert(scheduler.M7767 == 2);

    CTX81ZDelayRefreshCoordinator::TState state0, state3;
    assert(bank.GetChipState(0, &state0));
    assert(bank.GetChipState(3, &state3));
    assert(state0.Scheduler.M7767 == state3.Scheduler.M7767);
    assert(state0.Scheduler.NextCMIRefreshEligible
           == state3.Scheduler.NextCMIRefreshEligible);
    assert(state0.Refresh.NextHalf != state3.Refresh.NextHalf);
    return 0;
}

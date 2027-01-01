#include "../src/tx81zdelayrefreshbank.h"
#include <assert.h>
#include <string.h>

int main()
{
    CTX81ZDelayRefreshBank bank;
    uint8_t initialA[32], initialB[32];
    for (unsigned i = 0; i < 32; ++i)
    {
        initialA[i] = static_cast<uint8_t>(i * 3u);
        initialB[i] = static_cast<uint8_t>(255u - i * 5u);
    }

    assert(!bank.BeginCMI(0, true, 0));
    assert(bank.InitializeChip(0, false, 0, 0, initialA));
    assert(bank.InitializeChip(1, false, 0, 1, initialB));
    assert(!bank.InitializeChip(4, true, 0, 0, initialA));

    CTX81ZDelayRefreshCoordinator::TPlan plan0, plan1;
    assert(bank.BeginNoteOn(0, true, true, &plan0));
    assert(plan0.Count == 3);
    assert(plan0.Steps[0] == CTX81ZDelayRefreshCoordinator::StepECFE);
    assert(plan0.Steps[1] == CTX81ZDelayRefreshCoordinator::StepA68F);
    assert(plan0.Steps[2] == CTX81ZDelayRefreshCoordinator::StepA68F);
    assert(bank.IsBusy(0));

    // Reinitializing a chip during an outstanding plan would replace the
    // state object contents underneath its coordinator and could let a stale
    // acknowledgement commit into the new generation. It must be rejected.
    CTX81ZDelayRefreshCoordinator::TState duringBusy;
    assert(bank.GetChipState(0, &duringBusy));
    assert(!bank.InitializeChip(0, true, 0, 1, initialB));
    assert(bank.GetChipState(0, &duringBusy));
    assert(duringBusy.Scheduler.M7767 == 3);
    assert(duringBusy.Refresh.NextHalf == 0);
    assert(memcmp(duringBusy.Refresh.DynamicTable, initialA, 32) == 0);

    // A second chip can independently schedule and execute while chip zero's
    // Note On burst is in progress; no scheduler or pending result is shared.
    assert(bank.BeginCMI(1, false, &plan1));
    assert(plan1.Count == 0);
    assert(!bank.IsBusy(1));
    assert(bank.CompleteECFE(0));

    CTX81ZDelayControllerRefresh::EntryInput controller[8] = {};
    uint8_t voiceScale[32], branchFlags[8], outputBase[32];
    for (unsigned i = 0; i < 32; ++i)
    {
        voiceScale[i] = 0xFF;
        outputBase[i] = static_cast<uint8_t>(i * 7u);
    }
    for (unsigned i = 0; i < 8; ++i)
        branchFlags[i] = static_cast<uint8_t>(i & 7u);

    CTX81ZDelayFirmwareRefresh::TResult result;
    CTX81ZDelayRefreshCoordinator::TState beforeInvalidRefresh;
    assert(bank.GetChipState(0, &beforeInvalidRefresh));
    // A failed firmware calculation must not publish a pending OPZ batch,
    // advance the half selector, or partially alter the persistent table.
    assert(!bank.ApplyNextA68F(0, 0, voiceScale, branchFlags,
        outputBase, 0, 0, &result));
    assert(bank.IsBusy(0));
    assert(!bank.HasPendingA68F(0));
    CTX81ZDelayRefreshCoordinator::TState afterInvalidRefresh;
    assert(bank.GetChipState(0, &afterInvalidRefresh));
    assert(afterInvalidRefresh.Refresh.NextHalf
           == beforeInvalidRefresh.Refresh.NextHalf);
    assert(memcmp(afterInvalidRefresh.Refresh.DynamicTable,
                  beforeInvalidRefresh.Refresh.DynamicTable, 32) == 0);
    assert(bank.ApplyNextA68F(0, controller, voiceScale, branchFlags,
        outputBase, 0, 0, &result));
    assert(bank.HasPendingA68F(0));
    assert(!bank.HasPendingA68F(1));

    // Model a failed OPZ write batch: do not acknowledge the prepared half.
    // The coordinator must retain exactly the same writes for a retry, and
    // the other chip must remain independently usable while chip zero waits.
    CTX81ZDelayFirmwareRefresh::TResult retryResult;
    assert(bank.GetPendingA68FResult(0, &retryResult));
    assert(memcmp(&retryResult, &result, sizeof(result)) == 0);
    assert(bank.BeginCMI(1, false, &plan1));
    assert(plan1.Count == 2);
    assert(plan1.Steps[0] == CTX81ZDelayRefreshCoordinator::StepECFE);
    assert(plan1.Steps[1] == CTX81ZDelayRefreshCoordinator::StepA68F);
    assert(bank.CompleteECFE(1));
    CTX81ZDelayFirmwareRefresh::TResult chip1Result;
    assert(bank.ApplyNextA68F(1, controller, voiceScale, branchFlags,
        outputBase, 0, 0, &chip1Result));
    assert(bank.CompleteNextA68F(1));
    assert(bank.GetPendingA68FResult(0, &retryResult));
    assert(memcmp(&retryResult, &result, sizeof(result)) == 0);

    CTX81ZDelayRefreshCoordinator::TState state0, state1;
    assert(bank.GetChipState(0, &state0));
    assert(bank.GetChipState(1, &state1));
    assert(state0.Refresh.NextHalf == 0); // not committed before writes
    assert(state1.Refresh.NextHalf == 0); // chip one's own half committed
    uint8_t chip1Committed[32];
    memcpy(chip1Committed, state1.Refresh.DynamicTable, sizeof(chip1Committed));

    assert(bank.CompleteNextA68F(0));
    assert(bank.GetChipState(0, &state0));
    assert(state0.Refresh.NextHalf == 1);
    assert(bank.ApplyNextA68F(0, controller, voiceScale, branchFlags,
        outputBase, 0, 0, &result));
    assert(bank.CompleteNextA68F(0));
    assert(!bank.IsBusy(0));

    // State and scheduler phase remain chip-local after the transaction.
    assert(bank.GetChipState(1, &state1));
    assert(state1.Refresh.NextHalf == 0);
    assert(memcmp(state1.Refresh.DynamicTable, chip1Committed,
                  sizeof(chip1Committed)) == 0);
    assert(!bank.GetChipState(4, &state1));
    return 0;
}

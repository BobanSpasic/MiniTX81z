#include "../src/tx81zdelayruntime.h"
#include <assert.h>
#include <string.h>

static void FillSeeds(CTX81ZDelayRuntime::TChipSeed seeds[4], uint8_t base)
{
    memset(seeds, 0, sizeof(CTX81ZDelayRuntime::TChipSeed) * 4);
    for (unsigned chip = 0; chip < 4; ++chip)
    {
        seeds[chip].NextCMIRefreshEligible = (chip & 1u) != 0;
        seeds[chip].M7767 = static_cast<uint8_t>(base + chip);
        seeds[chip].NextHalf = chip & 1u;
        for (unsigned i = 0; i < 32; ++i)
            seeds[chip].DynamicTable[i] = static_cast<uint8_t>(base + chip + i);
        seeds[chip].Effect.M775B = static_cast<uint8_t>(base + chip + 1u);
        seeds[chip].Effect.M775C = static_cast<uint8_t>(base + chip + 2u);
        for (unsigned i = 0; i < 8; ++i)
            seeds[chip].Effect.M7753[i] = static_cast<uint8_t>(base + chip + i);
        seeds[chip].Effect.RefreshCounter = static_cast<uint8_t>(chip + 3u);
        seeds[chip].Effect.ModulationCounter = static_cast<uint8_t>(chip + 4u);
        for (unsigned i = 0; i < 8; ++i)
        {
            seeds[chip].Controller.Breath[i] = static_cast<uint8_t>(i);
            seeds[chip].Controller.Foot[i] = static_cast<uint8_t>(i + 1u);
            seeds[chip].Controller.Volume[i] = static_cast<uint8_t>(base + i);
            seeds[chip].Controller.Effect[i] = static_cast<uint8_t>(i + 2u);
            seeds[chip].Controller.PreviousController[i] =
                static_cast<uint16_t>(base * 16u + i);
            seeds[chip].Controller.PreviousOperatorBreath[i] =
                static_cast<uint8_t>(i + 3u);
            seeds[chip].Controller.PreviousOperatorLevel[i] =
                static_cast<uint8_t>(i + 4u);
        }
        seeds[chip].Controller.Feedback = 3;
        seeds[chip].Controller.EffectFlags = 2;
    }
}

int main()
{
    CTX81ZDelayRuntime runtime;
    assert(!runtime.IsInitialized());
    assert(runtime.GetChipRuntime(0) == 0);
    assert(runtime.GetRecordBank() == 0);

    uint8_t pcedVolumes[8] = { 99, 80, 60, 40, 20, 10, 1, 0 };
    CTX81ZDelayRuntime::TChipSeed seeds[4];
    FillSeeds(seeds, 10);
    seeds[0].M7767 = 0;
    assert(!runtime.Initialize(4, pcedVolumes, seeds));
    assert(!runtime.Initialize(1, pcedVolumes, 0));
    assert(runtime.Initialize(1, pcedVolumes, seeds));
    assert(runtime.IsInitialized());
    assert(runtime.GetEffectSelect() == 1);

    uint8_t volume = 0;
    assert(runtime.GetEffectiveVolume(0, &volume));
    assert(runtime.ApplyMidiCC7(0, 100));
    assert(runtime.GetEffectiveVolume(0, &volume));
    assert(volume == 54);
    assert(runtime.ApplyPerformanceVolume(0, 50));
    assert(runtime.GetEffectiveVolume(0, &volume));
    assert(volume != 54);
    assert(!runtime.ApplyMidiCC7(8, 100));

    CTX81ZDelayRuntime::TChipRuntime *chip0 = runtime.GetChipRuntime(0);
    assert(chip0 != 0);
    assert(chip0->Effect.M775B == 11);
    assert(chip0->Effect.M775C == 12);
    assert(chip0->Controller.Feedback == 3);
    assert(chip0->Controller.PreviousController[7] == 167);

    assert(runtime.GetRecordBank()->Allocate(60, 50, 2, 24, 3));
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->Register(60, 0, 0, 0, 1));
    assert(runtime.GetSourceTracker()->GetCount() == 1);

    CTX81ZDelayRefreshCoordinator::TPlan plan;
    assert(runtime.BeginNoteOn(0, true, true, &plan));
    assert(plan.Count == 3);
    assert(runtime.GetChipRuntime(0)->Effect.M775B == 11);

    CTX81ZDelayControllerRefresh::EntryInput inputs[8] = {};
    uint8_t voiceScale[32], branchFlags[8] = {}, outputBase[32] = {};
    memset(voiceScale, 0xFF, sizeof(voiceScale));
    CTX81ZDelayFirmwareRefresh::TResult result;

    // Re-selecting the current mode is a true no-op even while a refresh
    // plan is outstanding; changing modes must wait for its acknowledgements.
    FillSeeds(seeds, 30);
    assert(runtime.ChangeEffectSelect(1, seeds));
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->GetCount() == 1);

    // An effect transition may not discard an outstanding refresh plan.
    assert(!runtime.ChangeEffectSelect(2, seeds));
    assert(runtime.GetEffectSelect() == 1);
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->GetCount() == 1);
    assert(runtime.CompleteECFE(0));
    assert(runtime.ApplyNextA68F(0, inputs, voiceScale, branchFlags,
        outputBase, 0, 0, &result));
    assert(runtime.CompleteNextA68F(0));
    assert(runtime.ApplyNextA68F(0, inputs, voiceScale, branchFlags,
        outputBase, 0, 0, &result));
    assert(runtime.CompleteNextA68F(0));

    // A bad new-mode seed must leave the current owner and all ledgers intact.
    CTX81ZDelayRuntime::TChipSeed badSeeds[4];
    FillSeeds(badSeeds, 40);
    badSeeds[2].NextHalf = 2;
    assert(!runtime.ChangeEffectSelect(2, badSeeds));
    assert(runtime.GetEffectSelect() == 1);
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->GetCount() == 1);

    // The valid transition requires explicit state for every chip, replaces
    // chip refresh/effect/controller state, and clears old-mode ownership.
    FillSeeds(seeds, 40);
    assert(runtime.ChangeEffectSelect(2, seeds));
    assert(runtime.GetEffectSelect() == 2);
    assert(runtime.GetRecordBank()->GetActiveCount() == 0);
    assert(runtime.GetSourceTracker()->GetCount() == 0);
    assert(runtime.GetChipRuntime(0)->Effect.M775B == 41);
    assert(runtime.GetChipRuntime(0)->Controller.Feedback == 3);

    assert(runtime.GetChipRuntime(0) != 0);
    assert(runtime.BeginCMI(1, false, &plan));
    assert(plan.Count == 2);
    assert(runtime.CompleteECFE(1));
    assert(runtime.ApplyNextA68F(1, inputs, voiceScale, branchFlags,
        outputBase, 0, 0, &result));
    assert(runtime.GetPendingA68FResult(1, &result));
    assert(runtime.CompleteNextA68F(1));
    return 0;
}
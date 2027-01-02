#include "../src/tx81zdelayruntime.h"
#include <assert.h>
#include <string.h>

static void FillChipSeeds(CTX81ZDelayRuntime::TChipSeed seeds[4], uint8_t base)
{
    memset(seeds, 0, sizeof(CTX81ZDelayRuntime::TChipSeed) * 4);
    for (unsigned chip = 0; chip < 4; ++chip)
    {
        seeds[chip].NextHalf = chip & 1u;
        for (unsigned i = 0; i < 32; ++i)
            seeds[chip].DynamicTable[i] = static_cast<uint8_t>(base + chip + i);
        for (unsigned i = 0; i < 8; ++i)
        {
            seeds[chip].Controller.PreviousController[i] =
                static_cast<uint16_t>(base * 16u + chip * 8u + i);
            seeds[chip].Controller.PreviousOperatorBreath[i] =
                static_cast<uint8_t>(base + chip * 8u + i + 1u);
            seeds[chip].Controller.PreviousOperatorLevel[i] =
                static_cast<uint8_t>(base + chip * 8u + i + 2u);
        }
    }
}

static void FillGlobalSeed(CTX81ZDelayRuntime::TGlobalSeed *seed, uint8_t base)
{
    memset(seed, 0, sizeof(*seed));
    seed->NextCMIRefreshEligible = true;
    seed->M7767 = 0;
    seed->M7767Known = true;
    seed->Effect.M775B = static_cast<uint8_t>(base + 1u);
    seed->Effect.M775C = static_cast<uint8_t>(base + 2u);
    for (unsigned i = 0; i < 8; ++i)
    {
        seed->Effect.M7753[i] = static_cast<uint8_t>(base + i);
        seed->Controller.Breath[i] = static_cast<uint8_t>(i);
        seed->Controller.Foot[i] = static_cast<uint8_t>(i + 1u);
        seed->Controller.Volume[i] = static_cast<uint8_t>(base + i);
        seed->Controller.Effect[i] = static_cast<uint8_t>(i + 2u);
    }
    seed->Effect.RefreshCounter = 3;
    seed->Effect.ModulationCounter = 4;
    seed->Controller.Feedback = 3;
    seed->Controller.EffectFlags = 2;
}

int main()
{
    CTX81ZDelayRuntime runtime;
    assert(!runtime.IsInitialized());
    assert(runtime.GetGlobalRuntime() == 0);
    assert(runtime.GetRecordBank() == 0);

    uint8_t pcedVolumes[8] = { 99, 80, 60, 40, 20, 10, 1, 0 };
    CTX81ZDelayRuntime::TChipSeed seeds[4];
    CTX81ZDelayRuntime::TGlobalSeed global;
    FillChipSeeds(seeds, 10);
    FillGlobalSeed(&global, 10);
    assert(!runtime.Initialize(13, pcedVolumes, global, seeds));
    assert(!runtime.Initialize(1, pcedVolumes, global, 0));
    CTX81ZDelayRuntime::TGlobalSeed unknownM7767 = global;
    unknownM7767.M7767Known = false;
    assert(!runtime.Initialize(12, pcedVolumes, unknownM7767, seeds));
    assert(!runtime.IsInitialized());
    assert(runtime.Initialize(12, pcedVolumes, global, seeds));
    assert(runtime.IsInitialized());
    assert(runtime.GetEffectSelect() == 12);

    uint8_t volume = 0;
    assert(runtime.GetEffectiveVolume(0, &volume));
    assert(runtime.ApplyMidiCC7(0, 100));
    assert(runtime.GetEffectiveVolume(0, &volume));
    assert(volume == 54);
    assert(runtime.GetGlobalRuntime()->Controller.Volume[0] == volume);
    assert(runtime.ApplyPerformanceVolume(0, 50));
    assert(runtime.GetEffectiveVolume(0, &volume));
    assert(volume != 54);
    assert(runtime.GetGlobalRuntime()->Controller.Volume[0] == volume);
    // Unmodified parts retain their initialized PCED-derived firmware bytes.
    for (unsigned part = 1; part < 8; ++part)
    {
        uint8_t effective = 0;
        assert(runtime.GetEffectiveVolume(part, &effective));
        assert(runtime.GetGlobalRuntime()->Controller.Volume[part] == effective);
    }

    // Prove the synchronized runtime value reaches the exact controller
    // input consumed by F_A68F, selected by the snapshot's firmware part map.
    CTX81ZDelayVoiceSnapshot::TState volumeSnapshot;
    memset(&volumeSnapshot, 0, sizeof(volumeSnapshot));
    for (unsigned slot = 0; slot < 8; ++slot)
        volumeSnapshot.M793B[slot] = static_cast<uint8_t>(slot);
    uint8_t operatorValues[8] = {}, operatorDepths[8] = {};
    CTX81ZDelayControllerRefresh::EntryInput volumeInputs[8];
    assert(CTX81ZDelayControllerAdapter::Build(
        volumeSnapshot, operatorValues, operatorDepths,
        runtime.GetGlobalRuntime()->Controller,
        *runtime.GetChipControllerRuntime(0), volumeInputs));
    for (unsigned slot = 0; slot < 8; ++slot)
    {
        uint8_t effective = 0;
        assert(runtime.GetEffectiveVolume(slot, &effective));
        assert(volumeInputs[slot].partVolume == effective);
    }
    assert(!runtime.ApplyMidiCC7(8, 100));

    CTX81ZDelayRuntime::TGlobalRuntime *owned = runtime.GetGlobalRuntime();
    assert(owned != 0);
    assert(owned->Effect.M775B == 11);
    assert(owned->Effect.M775C == 12);
    assert(owned->Controller.Feedback == 3);
    assert(runtime.GetChipControllerRuntime(0) != 0);
    assert(runtime.GetChipControllerRuntime(0)->PreviousController[7] == 167);
    assert(runtime.GetChipControllerRuntime(1)->PreviousController[7] == 175);
    assert(runtime.GetChipControllerRuntime(0)->PreviousOperatorBreath[7] == 18);
    assert(runtime.GetChipControllerRuntime(1)->PreviousOperatorBreath[7] == 26);
    assert(runtime.GetChipControllerRuntime(4) == 0);

    assert(runtime.GetRecordBank()->Allocate(60, 50, 2, 24, 3));
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->Register(60, 0, 0, 0, 1));
    assert(runtime.GetSourceTracker()->GetCount() == 1);

    CTX81ZDelayRefreshCoordinator::TPlan plan;
    assert(runtime.BeginNoteOn(true, true, &plan));
    assert(plan.Count == 3);
    assert(runtime.GetGlobalRuntime()->Effect.M775B == 11);

    CTX81ZDelayControllerRefresh::EntryInput inputs[8] = {};
    uint8_t voiceScale[32], branchFlags[8] = {}, outputBase[32] = {};
    memset(voiceScale, 0xFF, sizeof(voiceScale));
    CTX81ZDelayFirmwareRefresh::TResult result;

    // Re-selecting the current mode is a true no-op even while refresh is pending.
    CTX81ZDelayRuntime::TChipSeed nextSeeds[4];
    CTX81ZDelayRuntime::TGlobalSeed nextGlobal;
    FillChipSeeds(nextSeeds, 30);
    FillGlobalSeed(&nextGlobal, 30);
    assert(runtime.ChangeEffectSelect(12, nextGlobal, nextSeeds));
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->GetCount() == 1);

    // A real effect transition may not discard an outstanding refresh plan.
    assert(!runtime.ChangeEffectSelect(11, nextGlobal, nextSeeds));
    assert(runtime.GetEffectSelect() == 12);
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->GetCount() == 1);
    assert(runtime.CompleteECFE());
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(runtime.ApplyNextA68F(chip, inputs, voiceScale, branchFlags,
            outputBase, 0, 0, &result));
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(runtime.CompleteNextA68F(chip));
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(runtime.ApplyNextA68F(chip, inputs, voiceScale, branchFlags,
            outputBase, 0, 0, &result));
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(runtime.CompleteNextA68F(chip));

    CTX81ZDelayRuntime::TChipSeed badSeeds[4];
    FillChipSeeds(badSeeds, 40);
    badSeeds[2].NextHalf = 2;
    assert(!runtime.ChangeEffectSelect(11, nextGlobal, badSeeds));
    assert(runtime.GetEffectSelect() == 12);
    assert(runtime.GetRecordBank()->GetActiveCount() == 1);
    assert(runtime.GetSourceTracker()->GetCount() == 1);

    // All chip-local refresh state and the single global overlay are staged
    // before a mode transition commits and resets old Delay ownership.
    FillChipSeeds(nextSeeds, 40);
    FillGlobalSeed(&nextGlobal, 40);
    assert(runtime.ChangeEffectSelect(11, nextGlobal, nextSeeds));
    assert(runtime.GetEffectSelect() == 11);
    assert(runtime.GetRecordBank()->GetActiveCount() == 0);
    assert(runtime.GetSourceTracker()->GetCount() == 0);
    assert(runtime.GetGlobalRuntime()->Effect.M775B == 41);
    assert(runtime.GetGlobalRuntime()->Controller.Feedback == 3);
    // Effect transitions rebuild the volume owner from the new PCED seed.
    for (unsigned part = 0; part < 8; ++part)
    {
        uint8_t effective = 0;
        assert(runtime.GetEffectiveVolume(part, &effective));
        assert(runtime.GetGlobalRuntime()->Controller.Volume[part] == effective);
    }
    assert(runtime.GetChipControllerRuntime(0)->PreviousController[7] == 647);
    assert(runtime.GetChipControllerRuntime(1)->PreviousController[7] == 655);

    assert(runtime.BeginCMI(false, &plan));
    assert(plan.Count == 2);
    assert(runtime.CompleteECFE());
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(runtime.ApplyNextA68F(chip, inputs, voiceScale, branchFlags,
            outputBase, 0, 0, &result));
    assert(runtime.GetPendingA68FResult(1, &result));
    for (unsigned chip = 0; chip < 4; ++chip)
        assert(runtime.CompleteNextA68F(chip));
    CTX81ZDelayRefreshCoordinator::TState chip0State, chip1State;
    assert(runtime.GetChipRefreshState(0, &chip0State));
    assert(runtime.GetChipRefreshState(1, &chip1State));
    assert(chip0State.Refresh.NextHalf == 1);
    assert(chip1State.Refresh.NextHalf == 0);
    assert(chip0State.Scheduler.M7767 == chip1State.Scheduler.M7767);
    assert(chip0State.Scheduler.NextCMIRefreshEligible
           == chip1State.Scheduler.NextCMIRefreshEligible);
    return 0;
}

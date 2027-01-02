//
// tx81zdelayruntime.h
//
// Explicit owner for the firmware-derived native Delay runtime layers.
// Firmware performance-wide RAM is kept separate from per-chip refresh RAM.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayruntime_h
#define _tx81zdelayruntime_h

#include <stdint.h>
#include <string.h>
#include "tx81zdelaycontrolleradapter.h"
#include "tx81zdelayrefreshbank.h"

class CTX81ZDelayRuntime
{
public:
    enum { ChipCount = CTX81ZDelayRefreshBank::ChipCount,
           PartCount = CTX81ZInstrumentVolumeState::PartCount };

    // The CPU's M006D/M7767 scheduler and effect/controller overlay are
    // performance-wide. Only M0091/M7873 and controller history are per OPZ.
    struct TGlobalSeed
    {
        CTX81ZDelayEffectState::TState Effect;
        CTX81ZDelayControllerAdapter::TGlobalRuntimeState Controller;
        // Single CPU-wide runtime state, not replicated for each OPZ chip.
        bool NextCMIRefreshEligible;
        uint8_t M7767;
        // True only when the caller has a firmware-proven M7767 value.
        // External system RAM is not cleared by RESET; unknown is not zero.
        bool M7767Known;
    };

    // Runtime chip-local state only. NextHalf is M0091's next F_A68F half.
    struct TChipSeed
    {
        uint8_t NextHalf;
        uint8_t DynamicTable[CTX81ZDelayRefreshState::DynamicEntryCount];
        CTX81ZDelayControllerAdapter::TChipRuntimeState Controller;
    };

    struct TGlobalRuntime
    {
        CTX81ZDelayEffectState::TState Effect;
        CTX81ZDelayControllerAdapter::TGlobalRuntimeState Controller;
    };

    CTX81ZDelayRuntime() : m_EffectSelect(0), m_Initialized(false)
    { memset(&m_Global, 0, sizeof(m_Global)); }

    bool Initialize(uint8_t effectSelect,
                    const uint8_t performanceVolumes[PartCount],
                    const TGlobalSeed &globalSeed,
                    const TChipSeed seeds[ChipCount])
    {
        if (effectSelect > 12 || performanceVolumes == 0 || seeds == 0
            || !globalSeed.M7767Known || HasOutstandingRefresh())
            return false;
        CTX81ZDelayRefreshBank refresh;
        CTX81ZInstrumentVolumeState volumes;
        if (!volumes.ApplyF_C7FF(true, performanceVolumes)) return false;
        if (!refresh.InitializeScheduler(globalSeed.NextCMIRefreshEligible,
                                         globalSeed.M7767))
            return false;
        for (unsigned chip = 0; chip < ChipCount; ++chip)
            if (seeds[chip].NextHalf > 1
                || !refresh.InitializeChip(chip, seeds[chip].NextHalf,
                                           seeds[chip].DynamicTable))
                return false;

        m_Refresh = refresh;
        m_Volumes = volumes;
        m_Global.Effect = globalSeed.Effect;
        m_Global.Controller = globalSeed.Controller;
        // F_C7FF initializes the firmware INST_VOLUME bytes from PCED.
        // These derived bytes are authoritative for native Delay refreshes;
        // never retain caller-supplied raw PCED values in Controller.Volume.
        for (unsigned part = 0; part < PartCount; ++part)
            if (!m_Volumes.Get(part, &m_Global.Controller.Volume[part]))
                return false;
        for (unsigned chip = 0; chip < ChipCount; ++chip)
            m_ChipController[chip] = seeds[chip].Controller;
        m_Records.Reset();
        m_Sources.Reset();
        m_EffectSelect = effectSelect;
        m_Initialized = true;
        return true;
    }

    // The effect/controller overlay is performance-wide, not four independent
    // copies. New global and chip-local state is fully validated before commit.
    bool ChangeEffectSelect(uint8_t effectSelect,
                            const TGlobalSeed &globalSeed,
                            const TChipSeed seeds[ChipCount])
    {
        if (!m_Initialized || effectSelect > 12 || seeds == 0
            || !globalSeed.M7767Known)
            return false;
        if (effectSelect == m_EffectSelect) return true;
        if (HasOutstandingRefresh()) return false;

        CTX81ZDelayRefreshBank refresh;
        if (!refresh.InitializeScheduler(globalSeed.NextCMIRefreshEligible,
                                         globalSeed.M7767))
            return false;
        for (unsigned chip = 0; chip < ChipCount; ++chip)
            if (seeds[chip].NextHalf > 1
                || !refresh.InitializeChip(chip, seeds[chip].NextHalf,
                                           seeds[chip].DynamicTable))
                return false;

        m_Refresh = refresh;
        m_Global.Effect = globalSeed.Effect;
        m_Global.Controller = globalSeed.Controller;
        for (unsigned part = 0; part < PartCount; ++part)
            if (!m_Volumes.Get(part, &m_Global.Controller.Volume[part]))
                return false;
        for (unsigned chip = 0; chip < ChipCount; ++chip)
            m_ChipController[chip] = seeds[chip].Controller;
        m_Records.Reset();
        m_Sources.Reset();
        m_EffectSelect = effectSelect;
        return true;
    }

    bool IsInitialized() const { return m_Initialized; }
    uint8_t GetEffectSelect() const { return m_EffectSelect; }

    bool ApplyPerformanceVolume(unsigned part, uint8_t value)
    {
        if (!m_Initialized || part >= PartCount
            || !m_Volumes.ApplyPerformanceVolume(part, value))
            return false;
        return m_Volumes.Get(part, &m_Global.Controller.Volume[part]);
    }
    bool ApplyMidiCC7(unsigned part, uint8_t value)
    {
        if (!m_Initialized || part >= PartCount
            || !m_Volumes.ApplyMidiCC7(part, value))
            return false;
        return m_Volumes.Get(part, &m_Global.Controller.Volume[part]);
    }
    bool GetEffectiveVolume(unsigned part, uint8_t *value) const
    { return m_Initialized && m_Volumes.Get(part, value); }

    bool BeginCMI(bool delayEnabled,
                  CTX81ZDelayRefreshCoordinator::TPlan *plan)
    { return m_Initialized && m_Refresh.BeginCMI(delayEnabled, plan); }
    bool BeginNoteOn(bool delayEnabled, bool ef2dIsZero,
                     CTX81ZDelayRefreshCoordinator::TPlan *plan)
    { return m_Initialized && m_Refresh.BeginNoteOn(
        delayEnabled, ef2dIsZero, plan); }
    bool CompleteECFE()
    { return m_Initialized && m_Refresh.CompleteECFE(); }
    bool ApplyNextA68F(unsigned chip,
        const CTX81ZDelayControllerRefresh::EntryInput *inputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, uint8_t effectFlags,
        uint8_t effectState, CTX81ZDelayFirmwareRefresh::TResult *result)
    { return m_Initialized && m_Refresh.ApplyNextA68F(chip, inputs,
        voiceScale, branchFlags, operatorOutputBase, effectFlags,
        effectState, result); }
    bool GetPendingA68FResult(unsigned chip,
        CTX81ZDelayFirmwareRefresh::TResult *result) const
    { return m_Initialized && m_Refresh.GetPendingA68FResult(chip, result); }
    bool CompleteNextA68F(unsigned chip)
    { return m_Initialized && m_Refresh.CompleteNextA68F(chip); }
    bool GetChipRefreshState(unsigned chip,
        CTX81ZDelayRefreshCoordinator::TState *state) const
    { return m_Initialized && m_Refresh.GetChipState(chip, state); }
    bool GetSchedulerState(CTX81ZDelayRefreshScheduler::TState *state) const
    { return m_Initialized && m_Refresh.GetSchedulerState(state); }

    CTX81ZDelayControllerAdapter::TChipRuntimeState *GetChipControllerRuntime(unsigned chip)
    { return m_Initialized && chip < ChipCount ? &m_ChipController[chip] : 0; }
    const CTX81ZDelayControllerAdapter::TChipRuntimeState *GetChipControllerRuntime(unsigned chip) const
    { return m_Initialized && chip < ChipCount ? &m_ChipController[chip] : 0; }

    // The caller holds the engine lock while mutating the shared firmware
    // overlay or record/source ledgers.
    TGlobalRuntime *GetGlobalRuntime()
    { return m_Initialized ? &m_Global : 0; }
    const TGlobalRuntime *GetGlobalRuntime() const
    { return m_Initialized ? &m_Global : 0; }
    CTX81ZDelayRecordBank *GetRecordBank()
    { return m_Initialized ? &m_Records : 0; }
    CTX81ZDelaySourceTracker *GetSourceTracker()
    { return m_Initialized ? &m_Sources : 0; }

private:
    bool HasOutstandingRefresh() const
    {
        return m_Initialized && m_Refresh.IsBusy();
    }

    CTX81ZDelayRefreshBank m_Refresh;
    CTX81ZDelayControllerAdapter::TChipRuntimeState m_ChipController[ChipCount];
    CTX81ZInstrumentVolumeState m_Volumes;
    CTX81ZDelayRecordBank m_Records;
    CTX81ZDelaySourceTracker m_Sources;
    TGlobalRuntime m_Global;
    uint8_t m_EffectSelect;
    bool m_Initialized;
};

#endif

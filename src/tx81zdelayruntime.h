//
// tx81zdelayruntime.h
//
// Explicit owner for the firmware-derived native Delay runtime layers.
// It composes state only; the engine remains responsible for firmware event
// ordering, coherent snapshots, OPZ writes, and hardware acknowledgements.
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

    // These values are firmware/runtime state, not defaults. NextCMIRefreshEligible
    // describes the branch reached after the CMI handler toggles M006D;
    // NextHalf is the F_A68F half selected by M0091 (0=first, 1=second).
    // The caller must seed every field from a verified initialization or
    // performance load.
    struct TChipSeed
    {
        bool NextCMIRefreshEligible;
        uint8_t M7767;
        uint8_t NextHalf;
        uint8_t DynamicTable[CTX81ZDelayRefreshState::DynamicEntryCount];
        CTX81ZDelayEffectState::TState Effect;
        CTX81ZDelayControllerAdapter::TRuntimeState Controller;
    };

    struct TChipRuntime
    {
        CTX81ZDelayEffectState::TState Effect;
        CTX81ZDelayControllerAdapter::TRuntimeState Controller;
    };

    CTX81ZDelayRuntime() : m_EffectSelect(0), m_Initialized(false)
    { memset(m_Chips, 0, sizeof(m_Chips)); }

    // Initial performance activation: all eight effective instrument-volume
    // bytes are derived from the supplied PCED image; all four chip refresh
    // and effect states must be supplied explicitly.
    bool Initialize(uint8_t effectSelect, const uint8_t performanceVolumes[PartCount],
                    const TChipSeed seeds[ChipCount])
    {
        if (effectSelect > 3 || performanceVolumes == 0 || seeds == 0
            || HasOutstandingRefresh())
            return false;
        CTX81ZDelayRefreshBank refresh;
        CTX81ZInstrumentVolumeState volumes;
        if (!volumes.ApplyF_C7FF(true, performanceVolumes)) return false;
        TChipRuntime chips[ChipCount];
        for (unsigned chip = 0; chip < ChipCount; ++chip)
        {
            if (seeds[chip].NextHalf > 1
                || !refresh.InitializeChip(chip,
                    seeds[chip].NextCMIRefreshEligible, seeds[chip].M7767,
                    seeds[chip].NextHalf, seeds[chip].DynamicTable))
                return false;
            chips[chip].Effect = seeds[chip].Effect;
            chips[chip].Controller = seeds[chip].Controller;
        }
        m_Refresh = refresh;
        m_Volumes = volumes;
        memcpy(m_Chips, chips, sizeof(m_Chips));
        m_Records.Reset();
        m_Sources.Reset();
        m_EffectSelect = effectSelect;
        m_Initialized = true;
        return true;
    }

    // Effect Select changes invalidate the old effect's four-record bank and
    // source ownership. The new mode's chip-local refresh/effect/controller
    // state is never guessed: callers must provide a complete firmware-
    // matched seed for every chip before the transition can commit.
    bool ChangeEffectSelect(uint8_t effectSelect, const TChipSeed seeds[ChipCount])
    {
        if (!m_Initialized || effectSelect > 3 || seeds == 0)
            return false;
        if (effectSelect == m_EffectSelect) return true;
        if (HasOutstandingRefresh()) return false;
        CTX81ZDelayRefreshBank refresh;
        TChipRuntime chips[ChipCount];
        for (unsigned chip = 0; chip < ChipCount; ++chip)
        {
            if (seeds[chip].NextHalf > 1
                || !refresh.InitializeChip(chip,
                    seeds[chip].NextCMIRefreshEligible, seeds[chip].M7767,
                    seeds[chip].NextHalf, seeds[chip].DynamicTable))
                return false;
            chips[chip].Effect = seeds[chip].Effect;
            chips[chip].Controller = seeds[chip].Controller;
        }
        m_Refresh = refresh;
        memcpy(m_Chips, chips, sizeof(m_Chips));
        m_Records.Reset();
        m_Sources.Reset();
        m_EffectSelect = effectSelect;
        return true;
    }

    bool IsInitialized() const { return m_Initialized; }
    uint8_t GetEffectSelect() const { return m_EffectSelect; }

    bool ApplyPerformanceVolume(unsigned part, uint8_t value)
    { return m_Initialized && m_Volumes.ApplyPerformanceVolume(part, value); }
    bool ApplyMidiCC7(unsigned part, uint8_t value)
    { return m_Initialized && m_Volumes.ApplyMidiCC7(part, value); }
    bool GetEffectiveVolume(unsigned part, uint8_t *value) const
    { return m_Initialized && m_Volumes.Get(part, value); }

    bool BeginCMI(unsigned chip, bool delayEnabled,
                  CTX81ZDelayRefreshCoordinator::TPlan *plan)
    { return m_Initialized && m_Refresh.BeginCMI(chip, delayEnabled, plan); }
    bool BeginNoteOn(unsigned chip, bool delayEnabled, bool ef2dIsZero,
                     CTX81ZDelayRefreshCoordinator::TPlan *plan)
    { return m_Initialized && m_Refresh.BeginNoteOn(
        chip, delayEnabled, ef2dIsZero, plan); }
    bool CompleteECFE(unsigned chip)
    { return m_Initialized && m_Refresh.CompleteECFE(chip); }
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

    // Mutable access is intentionally explicit: the engine must hold its
    // lock while updating the chip-local effect/controller state or the
    // global record/source ledgers.
    TChipRuntime *GetChipRuntime(unsigned chip)
    { return m_Initialized && chip < ChipCount ? &m_Chips[chip] : 0; }
    const TChipRuntime *GetChipRuntime(unsigned chip) const
    { return m_Initialized && chip < ChipCount ? &m_Chips[chip] : 0; }
    CTX81ZDelayRecordBank *GetRecordBank()
    { return m_Initialized ? &m_Records : 0; }
    CTX81ZDelaySourceTracker *GetSourceTracker()
    { return m_Initialized ? &m_Sources : 0; }

private:
    bool HasOutstandingRefresh() const
    {
        if (!m_Initialized) return false;
        for (unsigned chip = 0; chip < ChipCount; ++chip)
            if (m_Refresh.IsBusy(chip)) return true;
        return false;
    }

    CTX81ZDelayRefreshBank m_Refresh;
    CTX81ZInstrumentVolumeState m_Volumes;
    CTX81ZDelayRecordBank m_Records;
    CTX81ZDelaySourceTracker m_Sources;
    TChipRuntime m_Chips[ChipCount];
    uint8_t m_EffectSelect;
    bool m_Initialized;
};

#endif
//
// tx81zengine.cpp
//
// Eight-part TX81Z performance/voice allocator.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zengine.h"
#include "tx81zfirmwareopzkey.h"
#include "tx81zperformanceeffects.h"
#include <string.h>

CTX81ZEngine::CTX81ZEngine(CTX81ZRegisterSink *sink)
: m_Driver{CTX81ZOPZDriver(sink), CTX81ZOPZDriver(0),
           CTX81ZOPZDriver(0), CTX81ZOPZDriver(0)},
  m_nChipCount(1), m_AgeCounter(0), m_PerformanceEffectMilliseconds(0),
  m_PerformanceEffectFrameRemainder(0), m_CurrentPerformanceNumber(-1),
  m_bGlobalLFOProgrammed(false), m_bEditBufferVoiceValid(false),
  m_OperatorEnableMask(0x0F),
  m_SustainNotePriority(IncludeSustainedNotes),
  m_FingeredPortamentoUses(FingeredPhysicalKeysOnly),
  m_ControllerChangeMode(ControllerChangeNormal), m_GlobalControllerChannel(0),
  m_PitchBendMode(ControllerChangeNormal), m_GlobalPitchBendChannel(0),
  m_NoteSwitch(0), m_AftertouchToBreath(false)
{
    memset(m_VoiceValid, 0, sizeof(m_VoiceValid));
    memset(m_LiveInstrumentVoiceValid, 0, sizeof(m_LiveInstrumentVoiceValid));
    memset(m_PerformanceValid, 0, sizeof(m_PerformanceValid));
    memset(m_PartState, 0, sizeof(m_PartState));
    for (unsigned i = 0; i < PartCount; ++i) { m_PartState[i].Expression = 127; m_PartState[i].Volume = 127; m_PartState[i].Foot = 127; m_PartState[i].Bank = 0; }
    memset(m_Slots, 0, sizeof(m_Slots));
    InitializeFirmwareInstrumentVolumesUnlocked();
}

CTX81ZEngine::CTX81ZEngine(CTX81ZRegisterSink *const sinks[ChipCount])
: m_Driver{CTX81ZOPZDriver(sinks[0]), CTX81ZOPZDriver(sinks[1]),
           CTX81ZOPZDriver(sinks[2]), CTX81ZOPZDriver(sinks[3])},
  m_nChipCount(ChipCount), m_AgeCounter(0), m_PerformanceEffectMilliseconds(0),
  m_PerformanceEffectFrameRemainder(0), m_CurrentPerformanceNumber(-1),
  m_bGlobalLFOProgrammed(false), m_bEditBufferVoiceValid(false),
  m_OperatorEnableMask(0x0F),
  m_SustainNotePriority(IncludeSustainedNotes),
  m_FingeredPortamentoUses(FingeredPhysicalKeysOnly),
  m_ControllerChangeMode(ControllerChangeNormal), m_GlobalControllerChannel(0),
  m_PitchBendMode(ControllerChangeNormal), m_GlobalPitchBendChannel(0),
  m_NoteSwitch(0), m_AftertouchToBreath(false)
{
    memset(m_VoiceValid, 0, sizeof(m_VoiceValid));
    memset(m_LiveInstrumentVoiceValid, 0, sizeof(m_LiveInstrumentVoiceValid));
    memset(m_PerformanceValid, 0, sizeof(m_PerformanceValid));
    memset(m_PartState, 0, sizeof(m_PartState));
    for (unsigned i = 0; i < PartCount; ++i) { m_PartState[i].Expression = 127; m_PartState[i].Volume = 127; m_PartState[i].Bank = 0; }
    memset(m_Slots, 0, sizeof(m_Slots));
    InitializeFirmwareInstrumentVolumesUnlocked();
}

bool CTX81ZEngine::InitializeFirmwareInstrumentVolumesUnlocked()
{
    uint8_t performanceVolumes[PartCount];
    for (unsigned part = 0; part < PartCount; ++part)
    {
        CTX81ZPerformance::TPart state;
        if (!m_CurrentPerformance.GetPart(part, &state))
            return false;
        performanceVolumes[part] = state.Volume;
    }
    CTX81ZInstrumentVolumeState staged;
    if (!staged.ApplyF_C7FF(true, performanceVolumes))
        return false;
    m_InstrumentVolumeState = staged;
    return true;
}

bool CTX81ZEngine::LoadVoiceBank(unsigned bankNumber, const CTX81ZSysEx::TVoiceBank &bank)
{
    if (bankNumber >= VoiceBankCount) return false;
    m_Lock.Acquire();
    if (!ClearSlotsUnlocked()) { m_Lock.Release(); return false; }
    for (unsigned i = 0; i < VoicesPerBank; ++i)
    {
        CTX81ZVoice voice(bank.Voice[i]);
        CTX81ZVoice::TGlobal global;
        bool valid = voice.GetGlobalParameters(&global);
        for (unsigned op = 0; valid && op < CTX81ZVoice::OperatorCount; ++op)
        {
            CTX81ZVoice::TOperator decoded;
            valid = voice.GetOperator(op, &decoded);
        }
        m_Voices[bankNumber][i] = voice;
        m_VoiceValid[bankNumber][i] = valid;
    }
    m_bGlobalLFOProgrammed = false;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::LoadPerformanceBank(const CTX81ZSysEx::TPerformanceBank &bank)
{
    CTX81ZPerformance temp[PerformanceCount];
    for (unsigned i = 0; i < PerformanceCount; ++i)
        if (!temp[i].LoadPMEM(bank.Performance[i])) return false;
    m_Lock.Acquire();
    for (unsigned i = 0; i < PerformanceCount; ++i)
    { m_PerformanceBank[i] = temp[i]; m_PerformanceValid[i] = true; }
    m_Lock.Release();
    return true;
}


bool CTX81ZEngine::LoadEffectGroup(unsigned group, const uint8_t *message, size_t length)
{
    m_Lock.Acquire();
    const bool result = m_EffectMemoryBank.LoadSysEx(group, message, length);
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::SetEffectParameter(unsigned group, unsigned parameter, uint8_t value)
{
    m_Lock.Acquire();
    const bool result = m_EffectMemoryBank.SetParameter(group, parameter, value);
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetEffectMemory(
    unsigned group, CTX81ZSysEx::TEffectMemoryBank::TMemory *memory) const
{
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    const bool result = m_EffectMemoryBank.Get(group, memory);
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::IsEffectMemoryLoaded(unsigned group) const
{
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    const bool result = m_EffectMemoryBank.IsLoaded(group);
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetSelectedEffect(TSelectedEffect *effect) const
{
    if (effect == 0) return false;

    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();

    CTX81ZPerformance::TGlobals globals;
    const bool haveGlobals = m_CurrentPerformance.GetGlobals(&globals);
    bool result = false;
    if (haveGlobals && globals.EffectSelect <= 12)
    {
        TSelectedEffect selected = {};
        if (globals.EffectSelect == 0)
        {
            selected.Type = PerformanceEffectOff;
            selected.Memory = 0;
            selected.MemoryLoaded = false;
            result = true;
        }
        else
        {
            const unsigned selector = globals.EffectSelect - 1u;
            selected.Memory = selector / 3u;
            selected.Type = static_cast<EPerformanceEffectType>((selector % 3u) + 1u);
            selected.MemoryLoaded = m_EffectMemoryBank.Get(selected.Memory, &selected.Parameters);
            result = true;
        }
        if (result) *effect = selected;
    }

    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::SetPerformance(unsigned performanceNumber)
{
    if (performanceNumber >= PerformanceCount) return false;
    m_Lock.Acquire();
    if (!m_PerformanceValid[performanceNumber]) { m_Lock.Release(); return false; }
    CTX81ZPerformance::TGlobals previousGlobals, incomingGlobals;
    const bool havePreviousGlobals = m_CurrentPerformance.GetGlobals(&previousGlobals);
    const bool haveIncomingGlobals = m_PerformanceBank[performanceNumber].GetGlobals(&incomingGlobals);
    const bool effectChanged = havePreviousGlobals && haveIncomingGlobals
        && previousGlobals.EffectSelect != incomingGlobals.EffectSelect;
    const bool voicesCleared = effectChanged
        ? KeyOffAllChannelsForEffectChangeUnlocked()
        : ClearSlotsUnlocked();
    if (!voicesCleared) { m_Lock.Release(); return false; }
    m_CurrentPerformance = m_PerformanceBank[performanceNumber];
    if (!InitializeFirmwareInstrumentVolumesUnlocked())
    { m_Lock.Release(); return false; }
    m_CurrentPerformanceNumber = static_cast<int>(performanceNumber);
    m_bGlobalLFOProgrammed = false;
    ProgramGlobalLFOUnlocked();
    UpdateGlobalLFOControllerDepthsUnlocked();
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::LoadPerformanceEdit(const uint8_t *pcedData)
{
    CTX81ZPerformance temp;
    if (pcedData == 0 || !temp.LoadPCED(pcedData)) return false;
    m_Lock.Acquire();
    CTX81ZPerformance::TGlobals previousGlobals, incomingGlobals;
    const bool havePreviousGlobals = m_CurrentPerformance.GetGlobals(&previousGlobals);
    const bool haveIncomingGlobals = temp.GetGlobals(&incomingGlobals);
    const bool effectChanged = havePreviousGlobals && haveIncomingGlobals
        && previousGlobals.EffectSelect != incomingGlobals.EffectSelect;
    const bool voicesCleared = effectChanged
        ? KeyOffAllChannelsForEffectChangeUnlocked()
        : ClearSlotsUnlocked();
    if (!voicesCleared) { m_Lock.Release(); return false; }
    m_CurrentPerformance = temp;
    if (!InitializeFirmwareInstrumentVolumesUnlocked())
    { m_Lock.Release(); return false; }
    m_CurrentPerformanceNumber = -1; m_bGlobalLFOProgrammed = false;
    ProgramGlobalLFOUnlocked();
    UpdateGlobalLFOControllerDepthsUnlocked();
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::ExportPerformanceEdit(uint8_t *pcedData) const
{
    if (pcedData == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire(); const bool result = m_CurrentPerformance.ExportPCED(pcedData);
    self->m_Lock.Release(); return result;
}

bool CTX81ZEngine::SetLiveInstrumentVoice(unsigned instrumentNumber, const CTX81ZVoice &voice)
{
    if (instrumentNumber >= LiveInstrumentCount) return false;

    // Reject incomplete/invalid voice objects before changing the live slot.
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global)) return false;
    for (unsigned op = 0; op < CTX81ZVoice::OperatorCount; ++op)
    {
        CTX81ZVoice::TOperator decoded;
        if (!voice.GetOperator(op, &decoded)) return false;
    }

    m_Lock.Acquire();
    m_LiveInstrumentVoice[instrumentNumber] = voice;
    m_LiveInstrumentVoiceValid[instrumentNumber] = true;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::CloneLiveInstrumentVoice(unsigned sourceInstrument, unsigned destinationInstrument)
{
    if (sourceInstrument >= LiveInstrumentCount
        || destinationInstrument >= LiveInstrumentCount
        || sourceInstrument == destinationInstrument)
        return false;

    m_Lock.Acquire();
    const bool result = m_LiveInstrumentVoiceValid[sourceInstrument];
    if (result)
    {
        // The source is already a validated decoded voice. Replace the
        // destination and its validity flag together while holding the lock.
        m_LiveInstrumentVoice[destinationInstrument] = m_LiveInstrumentVoice[sourceInstrument];
        m_LiveInstrumentVoiceValid[destinationInstrument] = true;
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetLiveInstrumentVoice(unsigned instrumentNumber, CTX81ZVoice *voice) const
{
    if (instrumentNumber >= LiveInstrumentCount || voice == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    const bool result = m_LiveInstrumentVoiceValid[instrumentNumber];
    if (result) *voice = m_LiveInstrumentVoice[instrumentNumber];
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::ApplyLiveInstrumentSustain(uint8_t instrumentMask, uint8_t value, uint8_t *pedalUpMask)
{
    if (value > 127 || pedalUpMask == 0) return false;
    m_Lock.Acquire();
    uint8_t releasedMask = 0;
    for (unsigned instrument = 0; instrument < LiveInstrumentCount; ++instrument)
    {
        if ((instrumentMask & (1u << instrument)) == 0) continue;
        const CTX81ZSustainState::ETransition transition =
            m_LiveInstrumentSustain[instrument].ApplyMidiCC64(value);
        if (transition == CTX81ZSustainState::InvalidValue)
        {
            m_Lock.Release();
            return false;
        }
        if (transition == CTX81ZSustainState::PedalUp)
            releasedMask |= static_cast<uint8_t>(1u << instrument);
    }
    *pedalUpMask = releasedMask;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::GetLiveInstrumentSustain(unsigned instrumentNumber, bool *requested, bool *applied) const
{
    if (instrumentNumber >= LiveInstrumentCount || requested == 0 || applied == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    *requested = m_LiveInstrumentSustain[instrumentNumber].IsRequested();
    *applied = m_LiveInstrumentSustain[instrumentNumber].IsApplied();
    self->m_Lock.Release();
    return true;
}

bool CTX81ZEngine::GetLiveInstrumentSustainPath(unsigned instrumentNumber,
                                                        bool performanceContext,
                                                        bool assignMode,
                                                        CTX81ZAllocatorContext::EPath *path) const
{
    if (instrumentNumber >= LiveInstrumentCount || path == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    if (!m_LiveInstrumentVoiceValid[instrumentNumber])
    {
        self->m_Lock.Release();
        return false;
    }
    CTX81ZVoice::TGlobal global;
    const bool valid = m_LiveInstrumentVoice[instrumentNumber].GetGlobalParameters(&global);
    if (valid)
        *path = CTX81ZAllocatorContext::SelectSustainPath(
            performanceContext, assignMode, global.MonoMode);
    self->m_Lock.Release();
    return valid;
}

bool CTX81ZEngine::RefreshFirmwareOPZRegisterDataUnlocked(
    bool performanceMode, bool twoInstrumentEditor,
    uint8_t registerValues[8], uint8_t *validMask)
{
    uint8_t stagedValues[8];
    uint8_t stagedMask = 0;

    if (performanceMode)
    {
        CTX81ZVoice candidate[LiveInstrumentCount];
        const CTX81ZVoice *voicePointers[LiveInstrumentCount];

        // Performance mode follows COPY_NOTE_LIMITS and LOAD_INSTRUMENTS:
        // resolve all eight PCED voice targets, then derive the OPZ snapshot
        // from the same locked PCED/voice state.
        for (unsigned instrument = 0; instrument < LiveInstrumentCount; ++instrument)
        {
            CTX81ZPerformance::TPart part;
            if (!m_CurrentPerformance.GetPart(instrument, &part))
                return false;
            const unsigned target =
                static_cast<unsigned>(part.VoiceNumberMSB) * 128u + part.VoiceNumber;
            if (!GetVoiceUnlocked(target, &candidate[instrument]))
                return false;
            voicePointers[instrument] = &candidate[instrument];
        }

        if (!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
                m_CurrentPerformance, voicePointers, stagedValues, &stagedMask))
            return false;

        // Commit the complete live-instrument refresh only after the slot
        // register data has also been built successfully.
        for (unsigned instrument = 0; instrument < LiveInstrumentCount; ++instrument)
        {
            m_LiveInstrumentVoice[instrument] = candidate[instrument];
            m_LiveInstrumentVoiceValid[instrument] = true;
        }
    }
    else
    {
        // HI_CALL_0F constructs single-mode M00F6 directly from editor state:
        // ordinary single mode allocates 8 slots to instrument 0; the special
        // two-instrument editor allocates 4 slots each to instruments 0 and 1.
        // It does not copy MaxNotes from PCED performance parts.
        uint8_t maxNotes[LiveInstrumentCount] = {0};
        maxNotes[0] = twoInstrumentEditor ? 4 : 8;
        maxNotes[1] = twoInstrumentEditor ? 4 : 0;

        // Single-mode voices are the existing live instrument records, not
        // PCED-target reloads. Require the live records used by this map.
        const CTX81ZVoice *voicePointers[LiveInstrumentCount] = {0};
        if (!m_LiveInstrumentVoiceValid[0])
            return false;
        voicePointers[0] = &m_LiveInstrumentVoice[0];
        if (twoInstrumentEditor)
        {
            if (!m_LiveInstrumentVoiceValid[1])
                return false;
            voicePointers[1] = &m_LiveInstrumentVoice[1];
        }

        if (!CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
                maxNotes, voicePointers, twoInstrumentEditor,
                stagedValues, &stagedMask))
            return false;
    }

    // Firmware's OPZ map has eight slots; this is deliberately not the
    // engine's 32-channel software audio pool.
    for (unsigned slot = 0; slot < CTX81ZFirmwareOPZKey::SlotCount; ++slot)
        registerValues[slot] = stagedValues[slot];
    *validMask = stagedMask;
    return true;
}

bool CTX81ZEngine::RefreshPerformanceOPZRegisterData(
    uint8_t registerValues[8], uint8_t *validMask)
{
    if (registerValues == 0 || validMask == 0) return false;
    m_Lock.Acquire();
    const bool result = RefreshFirmwareOPZRegisterDataUnlocked(
        true, false, registerValues, validMask);
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::BuildPerformanceDelayVoiceSnapshot(
    bool performanceEditMode,
    const CTX81ZDelayVoiceSnapshot::TState *previous,
    CTX81ZDelayVoiceSnapshot::TState *result) const
{
    if (result == 0) return false;

    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();

    CTX81ZVoice candidate[PartCount];
    const CTX81ZVoice *voicePointers[PartCount] = {0};
    bool valid = true;
    for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(partNumber, &part))
        {
            valid = false;
            break;
        }
        if (part.MaxNotes == 0) continue;

        const unsigned target =
            static_cast<unsigned>(part.VoiceNumberMSB) * 128u
            + part.VoiceNumber;
        if (!GetVoiceUnlocked(target, &candidate[partNumber]))
        {
            valid = false;
            break;
        }
        voicePointers[partNumber] = &candidate[partNumber];
    }

    if (valid)
    {
        valid = CTX81ZDelayVoiceSnapshot::BuildPerformance(
            m_CurrentPerformance, voicePointers, performanceEditMode,
            previous, result);
        if (valid) result->OperatorEnableMask = m_OperatorEnableMask;
    }

    self->m_Lock.Release();
    return valid;
}

bool CTX81ZEngine::BuildChipDelayVoiceSnapshot(
    unsigned chipNumber, bool performanceEditMode,
    const CTX81ZDelayVoiceSnapshot::TState *previous,
    CTX81ZDelayVoiceSnapshot::TState *result) const
{
    if (chipNumber >= m_nChipCount || result == 0) return false;

    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();

    int8_t runtimeSlotParts[CTX81ZDelayVoiceSnapshot::SlotCount];
    CTX81ZVoice candidate[CTX81ZDelayVoiceSnapshot::SlotCount];
    const CTX81ZVoice *slotVoices[CTX81ZDelayVoiceSnapshot::SlotCount] = {0};
    uint16_t voiceTargets[CTX81ZDelayVoiceSnapshot::SlotCount] = {};
    CTX81ZVoice instrumentCandidates[PartCount];
    const CTX81ZVoice *instrumentVoices[PartCount] = {0};
    for (unsigned instrument = 0; instrument < PartCount; ++instrument)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(instrument, &part))
        {
            self->m_Lock.Release();
            return false;
        }
        if (part.MaxNotes == 0) continue;
        const unsigned voiceNumber =
            static_cast<unsigned>(part.VoiceNumberMSB) * 128u + part.VoiceNumber;
        if (!GetVoiceUnlocked(voiceNumber, &instrumentCandidates[instrument]))
        {
            self->m_Lock.Release();
            return false;
        }
        instrumentVoices[instrument] = &instrumentCandidates[instrument];
    }
    for (unsigned localSlot = 0;
         localSlot < CTX81ZDelayVoiceSnapshot::SlotCount; ++localSlot)
    {
        runtimeSlotParts[localSlot] = -1;
        const TSlot &state = m_Slots[chipNumber * ChannelsPerChip + localSlot];
        if (!state.Active) continue;
        if (state.Part >= PartCount
            || !GetVoiceUnlocked(state.VoiceNumber, &candidate[localSlot]))
        {
            self->m_Lock.Release();
            return false;
        }
        runtimeSlotParts[localSlot] = static_cast<int8_t>(state.Part);
        voiceTargets[localSlot] = state.VoiceNumber;
        slotVoices[localSlot] = &candidate[localSlot];
    }

    // Firmware M784E/M784F and M7846 resolve instrument indices through
    // the eight performance instrument records, not through the currently
    // sounding allocator channels. Supply those part-selected voices
    // separately from the per-channel snapshots used by the live note path.
    const bool resultValid = CTX81ZDelayVoiceSnapshot::BuildPerformance(
        m_CurrentPerformance, instrumentVoices, performanceEditMode, previous,
        result, runtimeSlotParts, slotVoices, voiceTargets);
    if (resultValid) result->OperatorEnableMask = m_OperatorEnableMask;
    self->m_Lock.Release();
    return resultValid;
}

bool CTX81ZEngine::RefreshSingleModeOPZRegisterData(
    bool twoInstrumentEditor, uint8_t registerValues[8], uint8_t *validMask)
{
    if (registerValues == 0 || validMask == 0) return false;
    m_Lock.Acquire();
    const bool result = RefreshFirmwareOPZRegisterDataUnlocked(
        false, twoInstrumentEditor, registerValues, validMask);
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::ProgramSingleModeFirmwareLFOOverrides(
    bool twoInstrumentEditor)
{
    m_Lock.Acquire();

    uint8_t maxNotes[LiveInstrumentCount] = {0};
    maxNotes[0] = twoInstrumentEditor ? 4u : 8u;
    maxNotes[1] = twoInstrumentEditor ? 4u : 0u;
    const CTX81ZVoice *voices[LiveInstrumentCount] = {0};
    if (m_LiveInstrumentVoiceValid[0])
        voices[0] = &m_LiveInstrumentVoice[0];
    if (twoInstrumentEditor && m_LiveInstrumentVoiceValid[1])
        voices[1] = &m_LiveInstrumentVoice[1];

    CTX81ZDelayVoiceSnapshot::TFinalLFOOverrides overrides;
    const bool built = CTX81ZDelayVoiceSnapshot::BuildSingleModeLFOOverrides(
        maxNotes, voices, &overrides);
    bool result = built;
    if (built)
    {
        // HI_CALL_0F performs the base instrument/LFO setup before F_9B02.
        // This API is only the F_9B02 side effect; it intentionally does not
        // call the performance-mode ProgramGlobalLFOUnlocked() path.
        for (unsigned chip = 0; chip < m_nChipCount; ++chip)
        {
            if (!m_Driver[chip].ProgramFirmwareLFOOverrides(
                    overrides.ValidMask, overrides.LFO1Register18,
                    overrides.LFO1LastSlot, overrides.LFO2Register16,
                    overrides.LFO2LastSlot))
            {
                result = false;
                break;
            }
        }
    }

    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::RefreshLiveInstrumentVoicesFromPerformance()
{
    CTX81ZVoice candidate[LiveInstrumentCount];
    m_Lock.Acquire();

    // Build the complete replacement first. A missing voice must not leave a
    // mixture of old and new live instruments.
    bool result = true;
    for (unsigned instrument = 0; instrument < LiveInstrumentCount; ++instrument)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(instrument, &part))
        {
            result = false;
            break;
        }
        const unsigned target =
            static_cast<unsigned>(part.VoiceNumberMSB) * 128u + part.VoiceNumber;
        if (!GetVoiceUnlocked(target, &candidate[instrument]))
        {
            result = false;
            break;
        }
    }

    if (result)
    {
        for (unsigned instrument = 0; instrument < LiveInstrumentCount; ++instrument)
        {
            m_LiveInstrumentVoice[instrument] = candidate[instrument];
            m_LiveInstrumentVoiceValid[instrument] = true;
        }
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::LoadVoiceEdit(const uint8_t *vcedData)
{
    m_Lock.Acquire();
    bool result = m_EditBufferVoice.LoadVCED(vcedData);
    if (result)
    {
        m_bEditBufferVoiceValid = true;
        m_OperatorEnableMask = 0x0F; // Firmware resets OP_ENABLE after VCED load.
        result = RefreshActiveVoiceLevelsUnlocked();
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::LoadVoiceEditWithReset(const uint8_t *vcedData, bool resetACED, bool resetACED2)
{
    if (!vcedData) return false;
    static const uint8_t emptyACED[CTX81ZVoice::ACEDSize] = {};
    static const uint8_t emptyACED2[CTX81ZVoice::ACED2Size] = {};
    m_Lock.Acquire();
    CTX81ZVoice candidate = m_EditBufferVoice;
    bool result = candidate.LoadVCED(vcedData);
    if (result && resetACED) result = candidate.LoadACED(emptyACED);
    if (result && resetACED2) result = candidate.LoadACED2(emptyACED2);
    if (result) { m_EditBufferVoice = candidate; m_bEditBufferVoiceValid = true; m_OperatorEnableMask = 0x0F; result = RefreshActiveVoiceLevelsUnlocked(); }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::LoadAdditionalVoiceEdit(const uint8_t *acedData)
{ m_Lock.Acquire(); const bool result = m_EditBufferVoice.LoadACED(acedData); if (result) m_bEditBufferVoiceValid = true; m_Lock.Release(); return result; }

bool CTX81ZEngine::LoadAdditionalVoiceEditWithReset(const uint8_t *acedData, bool resetACED2)
{
    if (!acedData) return false;
    static const uint8_t emptyACED2[CTX81ZVoice::ACED2Size] = {};
    m_Lock.Acquire();
    CTX81ZVoice candidate = m_EditBufferVoice;
    bool result = candidate.LoadACED(acedData);
    if (result && resetACED2) result = candidate.LoadACED2(emptyACED2);
    if (result) { m_EditBufferVoice = candidate; m_bEditBufferVoiceValid = true; }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::LoadAdditionalVoiceEdit2(const uint8_t *data)
{ m_Lock.Acquire(); const bool result = m_EditBufferVoice.LoadACED2(data); if (result) m_bEditBufferVoiceValid = true; m_Lock.Release(); return result; }
bool CTX81ZEngine::LoadAdditionalVoiceEdit3(const uint8_t *data)
{ m_Lock.Acquire(); const bool result = m_EditBufferVoice.LoadACED3(data); if (result) m_bEditBufferVoiceValid = true; m_Lock.Release(); return result; }
bool CTX81ZEngine::ExportVoiceEdit(uint8_t *vcedData) const
{
    if (vcedData == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire(); const bool result = m_bEditBufferVoiceValid && m_EditBufferVoice.ExportVCED(vcedData);
    self->m_Lock.Release(); return result;
}

bool CTX81ZEngine::ExportVoiceForPart(unsigned partNumber, uint8_t *vcedData) const
{
    if (partNumber >= PartCount || vcedData == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice;
    const bool result = m_CurrentPerformance.GetPart(partNumber, &part)
        && GetVoiceUnlocked(part.VoiceNumberMSB * 128u + part.VoiceNumber, &voice)
        && voice.ExportVCED(vcedData);
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::ExportAdditionalVoiceEdit(uint8_t *acedData) const
{
    if (acedData == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire(); const bool result = m_bEditBufferVoiceValid && m_EditBufferVoice.ExportACED(acedData);
    self->m_Lock.Release(); return result;
}

bool CTX81ZEngine::ExportAdditionalVoiceEdit2(uint8_t *data) const
{
    if (!data) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire(); const bool result = m_bEditBufferVoiceValid && m_EditBufferVoice.ExportACED2(data);
    self->m_Lock.Release(); return result;
}
bool CTX81ZEngine::ExportAdditionalVoiceEdit3(uint8_t *data) const
{
    if (!data) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire(); const bool result = m_bEditBufferVoiceValid && m_EditBufferVoice.ExportACED3(data);
    self->m_Lock.Release(); return result;
}
bool CTX81ZEngine::StoreEditBufferVoice(unsigned bankNumber, unsigned voiceNumber)
{
    if (bankNumber >= VoiceBankCount || voiceNumber >= VoicesPerBank) return false;
    m_Lock.Acquire(); if (!m_bEditBufferVoiceValid) { m_Lock.Release(); return false; }
    m_Voices[bankNumber][voiceNumber] = m_EditBufferVoice;
    CTX81ZVoice::TGlobal global; bool valid = m_EditBufferVoice.GetGlobalParameters(&global);
    for (unsigned op = 0; valid && op < CTX81ZVoice::OperatorCount; ++op)
    { CTX81ZVoice::TOperator decoded; valid = m_EditBufferVoice.GetOperator(op, &decoded); }
    m_VoiceValid[bankNumber][voiceNumber] = valid;
    // Replacing a stored voice affects every part using this bank entry.
    EndNotesForVoiceUnlocked(bankNumber * VoicesPerBank + voiceNumber);
    m_bGlobalLFOProgrammed = false;
    m_Lock.Release(); return valid;
}

bool CTX81ZEngine::GetVoiceName(unsigned voiceNumber, char name[11]) const
{
    if (name == 0 || voiceNumber >= VoiceBankCount * VoicesPerBank) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this); self->m_Lock.Acquire();
    const unsigned bank = voiceNumber / VoicesPerBank, index = voiceNumber % VoicesPerBank;
    const bool valid = m_VoiceValid[bank][index]; m_Voices[bank][index].GetName(name);
    self->m_Lock.Release(); return valid;
}

bool CTX81ZEngine::GetVoiceNameForPart(unsigned partNumber, char name[11]) const
{
    if (partNumber >= PartCount || name == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    const bool partValid = m_CurrentPerformance.GetPart(partNumber, &part);
    const unsigned voiceNumber = partValid ? part.VoiceNumberMSB * 128u + part.VoiceNumber : 0;
    const bool result = partValid && m_VoiceValid[voiceNumber / VoicesPerBank][voiceNumber % VoicesPerBank];
    if (result) m_Voices[voiceNumber / VoicesPerBank][voiceNumber % VoicesPerBank].GetName(name);
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetPerformanceName(char name[11]) const
{
    if (name == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this); self->m_Lock.Acquire();
    CTX81ZPerformance::TGlobals globals; const bool result = m_CurrentPerformance.GetGlobals(&globals);
    if (result) { memcpy(name, globals.Name, 10); name[10] = '\0'; }
    self->m_Lock.Release(); return result;
}

bool CTX81ZEngine::GetPart(unsigned partNumber, CTX81ZPerformance::TPart *part) const
{
    if (partNumber >= PartCount || part == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this); self->m_Lock.Acquire();
    const bool result = m_CurrentPerformance.GetPart(partNumber, part);
    self->m_Lock.Release(); return result;
}

bool CTX81ZEngine::GetFirmwareInstrumentVolume(unsigned partNumber, uint8_t *value) const
{
    if (partNumber >= PartCount || value == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    const bool result = m_InstrumentVolumeState.Get(partNumber, value);
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetFirmwareInstrumentVolumes(uint8_t values[PartCount]) const
{
    if (values == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    uint8_t staged[PartCount];
    bool result = true;
    for (unsigned part = 0; part < PartCount; ++part)
        if (!m_InstrumentVolumeState.Get(part, &staged[part]))
        {
            result = false;
            break;
        }
    if (result)
        memcpy(values, staged, sizeof(staged));
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::SetPart(unsigned partNumber, const CTX81ZPerformance::TPart *part)
{
    if (partNumber >= PartCount || part == 0) return false;
    m_Lock.Acquire();
    CTX81ZPerformance updated = m_CurrentPerformance;
    CTX81ZPerformance::TPart previousPart;
    const bool hadPreviousPart = m_CurrentPerformance.GetPart(partNumber, &previousPart);
    const unsigned previousDelayInstrument = GetDelayInstrumentUnlocked();
    bool result = updated.SetPart(partNumber, part) && updated.HasValidVoiceBudget();
    CTX81ZInstrumentVolumeState updatedInstrumentVolumes = m_InstrumentVolumeState;
    if (result && (!hadPreviousPart || previousPart.Volume != part->Volume))
        result = updatedInstrumentVolumes.ApplyPerformanceVolume(partNumber, part->Volume);
    const bool voiceChanged = !hadPreviousPart
        || previousPart.VoiceNumberMSB != part->VoiceNumberMSB
        || previousPart.VoiceNumber != part->VoiceNumber;
    if (result && voiceChanged)
    {
        // Release the old patch's voices before committing the new target or
        // clearing mono ownership. A rejected key-off leaves the old part and
        // its note bookkeeping intact so the caller can retry.
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                && m_Slots[slot].Part == partNumber
                && !ReleaseSlotUnlocked(slot))
            { result = false; break; }
    }
    if (result)
    {
        m_CurrentPerformance = updated;
        m_InstrumentVolumeState = updatedInstrumentVolumes;
        if (GetDelayInstrumentUnlocked() != previousDelayInstrument)
        {
            // M784E is derived from the first nonzero M00F6 entry. A change
            // to that instrument invalidates pending echoes and their source
            // ownership rather than rerouting old events to the new part.
            m_DelayScheduler.Reset();
            m_DelaySourceTracker.Reset();
        }
        if (voiceChanged)
        {
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
        }
        m_CurrentPerformanceNumber = -1;
        m_bGlobalLFOProgrammed = false;
        ProgramGlobalLFOUnlocked();
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetGlobals(CTX81ZPerformance::TGlobals *globals) const
{
    if (globals == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    const bool result = m_CurrentPerformance.GetGlobals(globals);
    self->m_Lock.Release();
    return result;
}

bool CTX81ZEngine::SetGlobals(const CTX81ZPerformance::TGlobals *globals)
{
    if (globals == 0) return false;
    m_Lock.Acquire();
    CTX81ZPerformance updated = m_CurrentPerformance;
    CTX81ZPerformance::TGlobals previous;
    const bool result = updated.GetGlobals(&previous) && updated.SetGlobals(globals);
    bool applied = result;
    if (applied && previous.EffectSelect != globals->EffectSelect)
        applied = KeyOffAllChannelsForEffectChangeUnlocked();
    else if (applied && previous.AssignMode != globals->AssignMode)
        applied = ClearSlotsUnlocked();
    if (applied)
    {
        m_CurrentPerformance = updated;
        m_CurrentPerformanceNumber = -1;
    }
    m_Lock.Release();
    return applied;
}

bool CTX81ZEngine::SetVoiceNameForPart(unsigned partNumber, const char *name)
{
    if (partNumber >= PartCount || name == 0)
        return false;

    m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    bool result = m_CurrentPerformance.GetPart(partNumber, &part);
    unsigned number = result ? part.VoiceNumberMSB * 128u + part.VoiceNumber : 0;
    CTX81ZVoice voice;
    result = result && GetVoiceUnlocked(number, &voice);
    if (result)
    {
        voice.SetName(name);
        // A name-only edit does not alter synthesis parameters and must not
        // interrupt notes that are currently sounding.
        m_Voices[number / VoicesPerBank][number % VoicesPerBank] = voice;
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetVoiceOperatorParameter(unsigned partNumber, unsigned op, unsigned parameter, uint8_t *value) const
{
    if (partNumber >= PartCount || value == 0)
        return false;

    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice;
    bool result = m_CurrentPerformance.GetPart(partNumber, &part)
        && GetVoiceUnlocked(part.VoiceNumberMSB * 128u + part.VoiceNumber, &voice)
        && voice.GetOperatorParameter(op, parameter, value);
    self->m_Lock.Release();
    return result;
}
bool CTX81ZEngine::SetVoiceOperatorParameter(unsigned partNumber, unsigned op, unsigned parameter, uint8_t value)
{
    if (partNumber >= PartCount)
        return false;

    m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice;
    bool result = m_CurrentPerformance.GetPart(partNumber, &part);
    unsigned number = result ? part.VoiceNumberMSB * 128u + part.VoiceNumber : 0;
    result = result && GetVoiceUnlocked(number, &voice)
        && voice.SetOperatorParameter(op, parameter, value);
    if (result)
    {
        m_Voices[number / VoicesPerBank][number % VoicesPerBank] = voice;
        // The voice is stored in the shared voice bank. Other performance
        // parts may use the same voice, so end all notes rendered from it.
        EndNotesForVoiceUnlocked(number);
    }
    m_Lock.Release();
    return result;
}
bool CTX81ZEngine::GetVoiceGlobalParameter(unsigned partNumber, unsigned parameter, uint8_t *value) const
{
    if (partNumber >= PartCount || value == 0)
        return false;

    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice;
    bool result = m_CurrentPerformance.GetPart(partNumber, &part)
        && GetVoiceUnlocked(part.VoiceNumberMSB * 128u + part.VoiceNumber, &voice)
        && voice.GetGlobalParameter(parameter, value);
    self->m_Lock.Release();
    return result;
}
bool CTX81ZEngine::SetVoiceGlobalParameter(unsigned partNumber, unsigned parameter, uint8_t value)
{
    if (partNumber >= PartCount)
        return false;

    m_Lock.Acquire();
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice;
    bool result = m_CurrentPerformance.GetPart(partNumber, &part);
    unsigned number = result ? part.VoiceNumberMSB * 128u + part.VoiceNumber : 0;
    result = result && GetVoiceUnlocked(number, &voice)
        && voice.SetGlobalParameter(parameter, value);
    if (result)
    {
        m_Voices[number / VoicesPerBank][number % VoicesPerBank] = voice;
        // The voice is stored in the shared voice bank. Other performance
        // parts may use the same voice, so end all notes rendered from it.
        EndNotesForVoiceUnlocked(number);
        m_bGlobalLFOProgrammed = false;
        ProgramGlobalLFOUnlocked();
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::GetVoiceUnlocked(unsigned voiceNumber, CTX81ZVoice *voice) const
{
    if (voice == 0 || voiceNumber >= VoiceBankCount * VoicesPerBank) return false;
    const unsigned bank = voiceNumber / VoicesPerBank, index = voiceNumber % VoicesPerBank;
    if (!m_VoiceValid[bank][index]) return false;
    *voice = m_Voices[bank][index]; return true;
}

void CTX81ZEngine::ProgramGlobalLFOUnlocked()
{
    if (m_bGlobalLFOProgrammed) return;

    CTX81ZVoice firstVoice, secondVoice;
    bool haveFirst = false, haveSecond = false;
    for (unsigned i = 0; i < PartCount; ++i)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(i, &part) || part.MaxNotes == 0)
            continue;
        const unsigned number = part.VoiceNumberMSB * 128 + part.VoiceNumber;
        CTX81ZVoice voice;
        if (!GetVoiceUnlocked(number, &voice))
            continue;
        if (!haveFirst)
        {
            firstVoice = voice;
            haveFirst = true;
        }
        else
        {
            secondVoice = voice;
            haveSecond = true;
            break;
        }
    }
    if (!haveFirst) return;

    bool programmed = true;
    for (unsigned chip = 0; chip < m_nChipCount; ++chip)
        programmed = m_Driver[chip].ProgramGlobalLFO(firstVoice,
            haveSecond ? &secondVoice : 0) && programmed;
    if (!programmed)
    {
        m_bGlobalLFOProgrammed = false;
        return;
    }

    // HI_CALL_0F's F_9B02 pass follows base global-LFO programming and uses
    // the firmware's eight configured instrument slots, not the 32-channel
    // runtime note allocator. Build from the current PCED ownership map and
    // stored voice images, then emit the final shared-register writes on
    // every independent OPZ chip in firmware slot order.
    CTX81ZVoice slotVoices[PartCount];
    unsigned configuredFirmwareSlots = 0;
    const CTX81ZVoice *voicePointers[PartCount] = {0};
    for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(partNumber, &part))
        {
            // The base LFO setup is still valid; omit only this auxiliary
            // firmware override when the performance snapshot is unavailable.
            m_bGlobalLFOProgrammed = true;
            return;
        }
        if (part.MaxNotes == 0) continue;
        configuredFirmwareSlots += part.MaxNotes;
        const unsigned target =
            static_cast<unsigned>(part.VoiceNumberMSB) * 128u
            + part.VoiceNumber;
        if (!GetVoiceUnlocked(target, &slotVoices[partNumber]))
        {
            // Missing optional bank entries must not make a different valid
            // part unplayable merely because F_9B02 cannot be snapshotted.
            m_bGlobalLFOProgrammed = true;
            return;
        }
        voicePointers[partNumber] = &slotVoices[partNumber];
    }

    // The reference firmware has one eight-slot OPZ map. The emulator can
    // allocate up to 32 notes across four chips; until that shared pool has a
    // proven per-chip firmware map, retain base LFO programming and skip this
    // eight-slot override rather than rejecting an otherwise valid performance.
    if (configuredFirmwareSlots > CTX81ZDelayVoiceSnapshot::SlotCount)
    {
        m_bGlobalLFOProgrammed = true;
        return;
    }

    CTX81ZDelayVoiceSnapshot::TState delaySnapshot;
    CTX81ZDelayVoiceSnapshot::TFinalLFOOverrides overrides;
    if (!CTX81ZDelayVoiceSnapshot::BuildPerformance(
            m_CurrentPerformance, voicePointers, false, 0, &delaySnapshot)
        || !CTX81ZDelayVoiceSnapshot::ResolveFinalLFOOverrides(
            delaySnapshot, &overrides))
    {
        // A malformed or unsupported auxiliary snapshot must not suppress
        // otherwise successful base global-LFO initialization.
        m_bGlobalLFOProgrammed = true;
        return;
    }

    for (unsigned chip = 0; chip < m_nChipCount; ++chip)
        if (!m_Driver[chip].ProgramFirmwareLFOOverrides(
                overrides.ValidMask, overrides.LFO1Register18,
                overrides.LFO1LastSlot, overrides.LFO2Register16,
                overrides.LFO2LastSlot))
        {
            m_bGlobalLFOProgrammed = false;
            return;
        }

    m_bGlobalLFOProgrammed = true;
}

// Firmware resolves the two shared LFO sources from the first two active
// performance instruments, then routes each part's LFO Select to one of those
// owners. Controller sensitivities belong to the source voice, while the
// live controller values belong to the first part selecting that resource.
// Do this once per shared resource, not once per sounding voice: otherwise a
// later part can overwrite the same global OPZ depth registers.
bool CTX81ZEngine::UpdateGlobalLFOControllerDepthsUnlocked()
{
    CTX81ZVoice ownerVoice[2];
    bool ownerValid[2] = {false, false};
    unsigned ownerCount = 0;
    for (unsigned partIndex = 0; partIndex < PartCount && ownerCount < 2; ++partIndex)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(partIndex, &part) || part.MaxNotes == 0)
            continue;
        CTX81ZVoice candidate;
        const unsigned voiceNumber =
            static_cast<unsigned>(part.VoiceNumberMSB) * 128u + part.VoiceNumber;
        if (!GetVoiceUnlocked(voiceNumber, &candidate))
            continue;
        ownerVoice[ownerCount] = candidate;
        ownerValid[ownerCount] = true;
        ++ownerCount;
    }

    bool result = true;
    for (unsigned resource = 1; resource <= 2; ++resource)
    {
        const unsigned owner = resource - 1u;
        if (!ownerValid[owner]) continue;

        for (unsigned partIndex = 0; partIndex < PartCount; ++partIndex)
        {
            CTX81ZPerformance::TPart controllerPart;
            if (!m_CurrentPerformance.GetPart(partIndex, &controllerPart)
                || controllerPart.MaxNotes == 0
                || controllerPart.LFOSelect != resource)
                continue;

            // The firmware stores the lowest-numbered part selecting each
            // resource and uses that part's live MIDI controller values.
            const TPartState &controllerState = m_PartState[partIndex];
            for (unsigned chip = 0; chip < m_nChipCount; ++chip)
                result = m_Driver[chip].SetController(0, ownerVoice[owner],
                    controllerPart, controllerState.ModWheel,
                    controllerState.Breath, controllerState.Foot,
                    controllerState.Aftertouch) && result;
            break;
        }
    }
    return result;
}


// Apply the documented DX11 Pan effect to velocity- and note-controlled
// performance parts. LFO-driven Pan is handled separately by the modulation
// update path; it must not be frozen at an arbitrary phase on Note On.
static void ApplyNativePanToPart(
    const CTX81ZSysEx::TEffectMemoryBank &bank,
    const CTX81ZPerformance::TGlobals &globals,
    CTX81ZPerformance::TPart *part, uint8_t note, uint8_t velocity,
    unsigned panRangeScalePercent)
{
    if (part == 0 || globals.EffectSelect == 0 || globals.EffectSelect > 12
        || ((globals.EffectSelect - 1u) % 3u) != 1u)
        return;

    // Pan is only applied to instruments assigned exclusively to output I or II.
    if (part->OutputAssign != 1 && part->OutputAssign != 2)
        return;

    const unsigned memory = (globals.EffectSelect - 1u) / 3u;
    CTX81ZSysEx::TEffectMemoryBank::TMemory parameters;
    if (!bank.Get(memory, &parameters)
        || parameters.PanSelect == CTX81ZPanEffect::SourceLFO)
        return;

    uint8_t position = 64;
    if (!CTX81ZPanEffect::Calculate(parameters.PanSelect,
            parameters.PanDirection, parameters.PanRange,
            note, velocity, 64, &position,
            panRangeScalePercent))
        return;
    uint8_t gain = 127;
    if (!CTX81ZPanEffect::GetPartGain(part->OutputAssign, position, &gain))
        return;
    part->Volume = static_cast<uint8_t>(
        (static_cast<unsigned>(part->Volume) * gain + 63u) / 127u);
}

bool CTX81ZEngine::ReleaseSlotUnlocked(unsigned slot, bool startPitchRelease)
{
    if (slot >= m_nChipCount * ChannelsPerChip) return false;
    TSlot &state = m_Slots[slot];
    if (!state.Active)
    {
        if (!startPitchRelease) memset(&state, 0, sizeof(state));
        return true;
    }
    // Keep allocator ownership and pitch state intact if the hardware did not
    // acknowledge key-off. A caller may retry; never pretend a sounding voice
    // was retired when the register write failed.
    if (!m_Driver[slot / ChannelsPerChip].KeyOff(slot % ChannelsPerChip))
        return false;
    state.PortamentoActive = false;
    state.PortamentoOffset = 0;
    if (startPitchRelease && state.PitchEGStage < 3)
    {
        state.Active = false;
        state.KeyDown = false;
        state.Sustained = false;
        state.PitchEGRelease = true;
        state.PitchEGStage = 2;
        state.PitchEGElapsedFrames = 0;
        return true;
    }
    memset(&state, 0, sizeof(state));
    return true;
}
void CTX81ZEngine::EndNotesForVoiceUnlocked(unsigned voiceNumber)
{
    for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(partNumber, &part)
            || part.VoiceNumberMSB * 128u + part.VoiceNumber != voiceNumber)
            continue;

        bool released = true;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                && m_Slots[slot].Part == partNumber)
                released = ReleaseSlotUnlocked(slot) && released;
        if (!released) continue;
        m_PartState[partNumber].HasLastNote = false;
        m_PartState[partNumber].MonoNoteCount = 0;
        m_DelaySourceTracker.ClearPart(static_cast<uint8_t>(partNumber));
        if (partNumber == GetDelayInstrumentUnlocked()) m_DelayScheduler.Reset();
    }
}

void CTX81ZEngine::ResetSlotOwnershipUnlocked()
{
    memset(m_Slots, 0, sizeof(m_Slots));
    m_DelayScheduler.Reset();
    m_DelaySourceTracker.Reset();
    m_PerformanceEffectMilliseconds = 0;
    m_PerformanceEffectFrameRemainder = 0;
    for (unsigned part = 0; part < PartCount; ++part)
    {
        m_PartState[part].HasLastNote = false;
        m_PartState[part].MonoNoteCount = 0;
    }
}

bool CTX81ZEngine::ClearSlotsUnlocked()
{
    // Do not discard scheduler, source-key, or mono ownership until every
    // active hardware channel has acknowledged its key-off. A failed bus
    // operation leaves the remaining channels owned and permits a retry.
    bool result = true;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        result = ReleaseSlotUnlocked(i) && result;
    if (!result) return false;
    ResetSlotOwnershipUnlocked();
    return true;
}

bool CTX81ZEngine::KeyOffAllChannelsForEffectChangeUnlocked()
{
    // The original TX81Z's HI_CALL_00 sends key-off to all eight OPZ channels
    // before reinitializing the selected performance effect. Do this on every
    // chip in the expanded host pool, and retain all host ownership until every
    // hardware key-off has been acknowledged.
    for (unsigned chip = 0; chip < m_nChipCount; ++chip)
        for (unsigned channel = 0; channel < ChannelsPerChip; ++channel)
            if (!m_Driver[chip].KeyOff(channel))
                return false;
    ResetSlotOwnershipUnlocked();
    return true;
}

bool CTX81ZEngine::StartMonoNoteUnlocked(unsigned partNumber, uint8_t note, uint8_t velocity, int slot, uint32_t noteAge)
{
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice;
    CTX81ZVoice::TGlobal global;
    CTX81ZPerformance::TGlobals performanceGlobals;
    if (!m_CurrentPerformance.GetPart(partNumber, &part)) return false;
    const unsigned voiceNumber = part.VoiceNumberMSB * 128u + part.VoiceNumber;
    if (!GetVoiceUnlocked(voiceNumber, &voice)
        || !voice.GetGlobalParameters(&global)
        || !m_CurrentPerformance.GetGlobals(&performanceGlobals)) return false;

    ApplyNativePanToPart(m_EffectMemoryBank, performanceGlobals, &part, note, velocity,
                         m_TuningParameters.PanRangeScalePercent);

    if (slot < 0)
    {
        int freeSlot = -1, oldestGlobal = -1;
        uint32_t oldestAge = 0xffffffffu;
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        {
            if (!m_Slots[i].Active && freeSlot < 0) freeSlot = static_cast<int>(i);
            if (m_Slots[i].Active && m_Slots[i].Age < oldestAge)
            { oldestAge = m_Slots[i].Age; oldestGlobal = static_cast<int>(i); }
        }
        slot = freeSlot >= 0 ? freeSlot : oldestGlobal;
    }
    if (slot < 0) return false;

    bool anotherFingeredNote = false;
    for (unsigned i = 0; i < m_PartState[partNumber].MonoNoteCount; ++i)
    {
        const TMonoNote &entry = m_PartState[partNumber].MonoNotes[i];
        if (entry.Age == noteAge || entry.Note == note)
            continue;
        if (entry.KeyDown
            || (m_FingeredPortamentoUses == FingeredSoundingNotes && entry.Sustained))
            anotherFingeredNote = true;
    }
    const bool monoMode = global.MonoMode || performanceGlobals.AssignMode != 0;
    const bool portamentoSwitch = m_PartState[partNumber].PortamentoSwitchReceived
        ? m_PartState[partNumber].PortamentoSwitch : global.PortamentoEnable;
    const bool fingeredEligible = !monoMode || global.PortamentoMode != 0 || anotherFingeredNote;
    int16_t portamentoStartOffset = 0;
    if (portamentoSwitch && global.PortamentoTime != 0
        && m_PartState[partNumber].HasLastNote && fingeredEligible)
        portamentoStartOffset = static_cast<int16_t>(
            (static_cast<int>(m_PartState[partNumber].LastNote) - static_cast<int>(note)) * 128);

    uint32_t portamentoDurationMs = 0;
    if (portamentoStartOffset != 0)
    {
        const unsigned distance = static_cast<unsigned>(portamentoStartOffset < 0
            ? -portamentoStartOffset : portamentoStartOffset);
        const uint32_t maximumDuration = m_TuningParameters.PortamentoMaximumDurationMs;
        const uint32_t fullRangeMs = 1u
            + (static_cast<uint32_t>(global.PortamentoTime) * global.PortamentoTime
               * (maximumDuration - 1u)) / 9801u;
        const uint32_t maximumDistance =
            static_cast<uint32_t>(m_TuningParameters.PortamentoMaximumIntervalSemitones) * 128u;
        const uint32_t scaledDistance = distance > maximumDistance
            ? maximumDistance : distance;
        portamentoDurationMs = (fullRangeMs * scaledDistance
                                + maximumDistance / 2u) / maximumDistance;
        if (portamentoDurationMs == 0) portamentoDurationMs = 1;
    }

    if (m_Slots[slot].Active && !ReleaseSlotUnlocked(static_cast<unsigned>(slot))) return false;
    if (!m_bGlobalLFOProgrammed)
    { ProgramGlobalLFOUnlocked(); if (!m_bGlobalLFOProgrammed) return false; }
    part.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
        * m_PartState[partNumber].Volume * m_PartState[partNumber].Expression + 8064u) / 16129u);
    const unsigned channel = static_cast<unsigned>(slot) % ChannelsPerChip;
    CTX81ZOPZDriver &driver = m_Driver[static_cast<unsigned>(slot) / ChannelsPerChip];
    uint8_t operatorEnableAttenuation[4];
    BuildOperatorEnableAttenuationUnlocked(operatorEnableAttenuation);
    if (!driver.ProgramVoice(channel, voice, part, note, velocity, m_PartState[partNumber].PitchBend)
        || !driver.SetLevel(channel, voice, part, note, velocity,
                            m_PartState[partNumber].Breath, m_PartState[partNumber].Foot,
                            false, operatorEnableAttenuation)
        || (portamentoStartOffset != 0
            && !driver.SetPitch(channel, voice, part, note, m_PartState[partNumber].PitchBend, portamentoStartOffset))
        || !driver.KeyOn(channel)) return false;

    TSlot &state = m_Slots[slot];
    memset(&state, 0, sizeof(state));
    state.Active = true; state.KeyDown = true;
    state.Part = static_cast<uint8_t>(partNumber); state.Note = note;
    state.Velocity = velocity; state.VoiceNumber = static_cast<uint8_t>(voiceNumber);
    state.Age = ++m_AgeCounter; state.MonoNoteAge = noteAge; state.PitchEGCurrentLevel = 50;
    state.PortamentoActive = portamentoStartOffset != 0;
    state.PortamentoStartOffset = portamentoStartOffset;
    state.PortamentoOffset = portamentoStartOffset;
    state.PortamentoDurationMs = portamentoDurationMs;
    m_PartState[partNumber].LastNote = note;
    m_PartState[partNumber].HasLastNote = true;
    return true;
}

bool CTX81ZEngine::SetSustainNotePriority(ESustainNotePriority priority)
{
    if (priority != PhysicalKeysOnly && priority != IncludeSustainedNotes)
        return false;
    m_Lock.Acquire();
    m_SustainNotePriority = priority;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::SetFingeredPortamentoUses(EFingeredPortamentoUses policy)
{
    if (policy != FingeredPhysicalKeysOnly && policy != FingeredSoundingNotes)
        return false;
    m_Lock.Acquire();
    m_FingeredPortamentoUses = policy;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::SetTuningParameters(const TTX81ZTuningParameters &parameters)
{
    if (parameters.PEGSemitonesPer50Levels < 1
        || parameters.PEGSemitonesPer50Levels > 72
        || parameters.PEGFastestStageMs < 1
        || parameters.PEGFastestStageMs > 2000
        || parameters.PEGLowRateStageMs < parameters.PEGFastestStageMs
        || parameters.PEGLowRateStageMs > 60000
        || parameters.DelayTimerTickMs < 1
        || parameters.DelayTimerTickMs > 100
        || parameters.PanRangeScalePercent > 200
        || parameters.PortamentoMaximumDurationMs < 1
        || parameters.PortamentoMaximumDurationMs > 60000
        || parameters.PortamentoMaximumIntervalSemitones < 1
        || parameters.PortamentoMaximumIntervalSemitones > 96)
        return false;
    m_Lock.Acquire();
    m_TuningParameters = parameters;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::RestoreMonoNoteUnlocked(unsigned partNumber)
{
    int newest = -1;
    uint32_t newestAge = 0;
    for (unsigned i = 0; i < m_PartState[partNumber].MonoNoteCount; ++i)
    {
        const TMonoNote &entry = m_PartState[partNumber].MonoNotes[i];
        const bool eligible = entry.KeyDown
            || (m_SustainNotePriority == IncludeSustainedNotes && entry.Sustained);
        if (eligible && entry.Age >= newestAge)
        { newestAge = entry.Age; newest = static_cast<int>(i); }
    }
    int slot = -1;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].Part == partNumber)
        { slot = static_cast<int>(i); break; }
    if (newest < 0)
    {
        if (slot >= 0 && !ReleaseSlotUnlocked(static_cast<unsigned>(slot), true))
            return false;
        m_PartState[partNumber].HasLastNote = false;
        return true;
    }
    const TMonoNote &entry = m_PartState[partNumber].MonoNotes[newest];
    if (slot >= 0 && m_Slots[slot].MonoNoteAge == entry.Age)
    {
        m_Slots[slot].MonoNoteAge = entry.Age;
        m_Slots[slot].KeyDown = entry.KeyDown;
        m_Slots[slot].Sustained = entry.Sustained;
        return true;
    }
    if (!StartMonoNoteUnlocked(partNumber, entry.Note, entry.Velocity, slot, entry.Age))
        return false;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].Part == partNumber
            && m_Slots[i].MonoNoteAge == entry.Age)
        {
            m_Slots[i].KeyDown = entry.KeyDown;
            m_Slots[i].Sustained = entry.Sustained;
            break;
        }
    return true;
}

bool CTX81ZEngine::NoteOn(unsigned part, uint8_t note, uint8_t velocity)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = NoteOnUnlocked(part,note,velocity); m_Lock.Release(); return r; }

bool CTX81ZEngine::NoteOnUnlocked(unsigned partNumber, uint8_t note, uint8_t velocity,
                                  bool chordGenerated, uint8_t sourceNote,
                                  uint32_t chordGroupAge, bool delayGenerated)
{
    if (velocity == 0) return NoteOffUnlocked(partNumber, note);
    CTX81ZPerformance::TPart part;
    if (!m_CurrentPerformance.GetPart(partNumber, &part) || part.MaxNotes == 0
        || (!chordGenerated && (note < part.LowNote || note > part.HighNote))) return false;
    const unsigned voiceNumber = part.VoiceNumberMSB * 128u + part.VoiceNumber;
    CTX81ZVoice voice; CTX81ZVoice::TGlobal global;
    CTX81ZPerformance::TGlobals performanceGlobals;
    if (!GetVoiceUnlocked(voiceNumber, &voice) || !voice.GetGlobalParameters(&global)
        || !m_CurrentPerformance.GetGlobals(&performanceGlobals)) return false;
    ApplyNativePanToPart(m_EffectMemoryBank, performanceGlobals, &part, note, velocity,
                         m_TuningParameters.PanRangeScalePercent);
    const bool monoMode = global.MonoMode || performanceGlobals.AssignMode != 0;

    // DX11 Chord is a performance effect for the first instrument only.
    // Expand one incoming key into four allocator notes, retaining a shared
    // source-note/group identity so note-off can release the complete chord.
    if (!chordGenerated && partNumber == GetDelayInstrumentUnlocked() && !monoMode
        && performanceGlobals.EffectSelect >= 1
        && performanceGlobals.EffectSelect <= 12
        && ((performanceGlobals.EffectSelect - 1u) % 3u) == 2u)
    {
        const unsigned memory = (performanceGlobals.EffectSelect - 1u) / 3u;
        uint8_t chordNotes[4];
        unsigned chordCount = 0;
        if (m_EffectMemoryBank.IsLoaded(memory))
        {
            if (!m_EffectMemoryBank.GetChordNotes(memory, note, chordNotes, &chordCount))
                return false; // Do not wrap generated pitches outside MIDI 0..127.
            const uint32_t groupAge = ++m_AgeCounter;
            unsigned started = 0;
            for (; started < chordCount; ++started)
                if (!NoteOnUnlocked(partNumber, chordNotes[started], velocity,
                                    true, note, groupAge))
                    break;
            if (started != chordCount)
            {
                // Roll back any notes already started for this input key.
                for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                    if (m_Slots[slot].Active && m_Slots[slot].Part == partNumber
                        && m_Slots[slot].ChordGroupAge == groupAge)
                        ReleaseSlotUnlocked(slot);
                return false;
            }
            // The source key is one logical owner even when its chord expands
            // into several allocator voices. Register only after the complete
            // expansion succeeded; rollback leaves no stale key identity.
            return true;
        }
    }

    if (monoMode)
    {
        TPartState &partState = m_PartState[partNumber];
        if (partState.MonoNoteCount == MonoNoteStackSize)
        {
            for (unsigned i = 1; i < MonoNoteStackSize; ++i)
                partState.MonoNotes[i - 1] = partState.MonoNotes[i];
            --partState.MonoNoteCount;
        }
        TMonoNote &entry = partState.MonoNotes[partState.MonoNoteCount++];
        entry.Note = note; entry.Velocity = velocity;
        entry.KeyDown = true; entry.Sustained = false; entry.Age = ++m_AgeCounter;
        int slot = -1;
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].Part == partNumber)
            { slot = static_cast<int>(i); break; }
        if (slot < 0)
        {
            unsigned activeForPart = 0;
            int oldestPart = -1, oldestGlobal = -1, freeSlot = -1;
            uint32_t oldestPartAge = 0xffffffffu, oldestGlobalAge = 0xffffffffu;
            for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            {
                if (!m_Slots[i].Active) { if (freeSlot < 0) freeSlot = static_cast<int>(i); continue; }
                if (m_Slots[i].Age < oldestGlobalAge)
                { oldestGlobalAge = m_Slots[i].Age; oldestGlobal = static_cast<int>(i); }
                if (m_Slots[i].Part == partNumber)
                {
                    ++activeForPart;
                    if (m_Slots[i].Age < oldestPartAge)
                    { oldestPartAge = m_Slots[i].Age; oldestPart = static_cast<int>(i); }
                }
            }
            slot = freeSlot >= 0 ? freeSlot : (activeForPart >= part.MaxNotes ? oldestPart : oldestGlobal);
        }
        if (!StartMonoNoteUnlocked(partNumber, note, velocity, slot, entry.Age))
        { --partState.MonoNoteCount; return false; }
        return true;
    }

    unsigned activeForPart = 0; int oldestPart = -1, freeSlot = -1, oldestGlobal = -1;
    uint32_t oldestPartAge = 0xffffffff, oldestGlobalAge = 0xffffffff;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
    {
        if (!m_Slots[i].Active) { if (freeSlot < 0) freeSlot = static_cast<int>(i); continue; }
        if (m_Slots[i].Age < oldestGlobalAge) { oldestGlobalAge = m_Slots[i].Age; oldestGlobal = static_cast<int>(i); }
        if (m_Slots[i].Part == partNumber)
        {
            ++activeForPart;
            if (m_Slots[i].Age < oldestPartAge) { oldestPartAge = m_Slots[i].Age; oldestPart = static_cast<int>(i); }
        }
    }
    int slot = freeSlot;
    if (activeForPart >= part.MaxNotes && oldestPart >= 0) slot = oldestPart;
    else if (slot < 0) slot = oldestGlobal;
    if (slot < 0) return false;

    int16_t portamentoStartOffset = 0;
    const bool portamentoSwitch = m_PartState[partNumber].PortamentoSwitchReceived
        ? m_PartState[partNumber].PortamentoSwitch : global.PortamentoEnable;
    const bool portamentoEnabled = portamentoSwitch && global.PortamentoTime != 0
        && m_PartState[partNumber].HasLastNote;
    if (portamentoEnabled)
        portamentoStartOffset = static_cast<int16_t>(
            (static_cast<int>(m_PartState[partNumber].LastNote) - static_cast<int>(note)) * 128);
    uint32_t portamentoDurationMs = 0;
    if (portamentoStartOffset != 0)
    {
        const unsigned distance = static_cast<unsigned>(portamentoStartOffset < 0
            ? -portamentoStartOffset : portamentoStartOffset);
        const uint32_t fullRangeMs = 1u + (static_cast<uint32_t>(global.PortamentoTime)
            * global.PortamentoTime * 29999u) / 9801u;
        portamentoDurationMs = (fullRangeMs * (distance > 4608u ? 4608u : distance) + 2304u) / 4608u;
        if (portamentoDurationMs == 0) portamentoDurationMs = 1;
    }
    if (m_Slots[slot].Active && !ReleaseSlotUnlocked(static_cast<unsigned>(slot)))
        return false;
    if (!m_bGlobalLFOProgrammed)
    { ProgramGlobalLFOUnlocked(); if (!m_bGlobalLFOProgrammed) return false; }
    part.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
        * m_PartState[partNumber].Volume * m_PartState[partNumber].Expression + 8064u) / 16129u);
    uint8_t operatorEnableAttenuation[4];
    BuildOperatorEnableAttenuationUnlocked(operatorEnableAttenuation);
    if (!m_Driver[slot / ChannelsPerChip].ProgramVoice(slot % ChannelsPerChip, voice, part, note, velocity, m_PartState[partNumber].PitchBend)
        || !m_Driver[slot / ChannelsPerChip].SetLevel(slot % ChannelsPerChip, voice, part, note, velocity,
            m_PartState[partNumber].Breath, m_PartState[partNumber].Foot,
            false, operatorEnableAttenuation)
        || (portamentoStartOffset != 0 && !m_Driver[slot / ChannelsPerChip].SetPitch(slot % ChannelsPerChip, voice, part, note,
            m_PartState[partNumber].PitchBend, portamentoStartOffset))
        || !m_Driver[slot / ChannelsPerChip].KeyOn(slot % ChannelsPerChip)) return false;
    TSlot &state = m_Slots[slot]; memset(&state, 0, sizeof(state));
    state.Active = true; state.KeyDown = true; state.Part = static_cast<uint8_t>(partNumber);
    state.Note = note; state.Velocity = velocity; state.VoiceNumber = static_cast<uint8_t>(voiceNumber);
    state.Age = ++m_AgeCounter; state.SourceNote = chordGenerated ? sourceNote : note;
    state.ChordGroupAge = chordGenerated ? chordGroupAge : state.Age;
    state.DelayGenerated = delayGenerated;
    state.PitchEGCurrentLevel = 50;

    // Keep the physical source-key lifetime separate from its allocator slot.
    // A later voice steal may reuse TSlot before MIDI Note Off arrives.
    bool delaySourceTracked = false;
    if (!chordGenerated && !delayGenerated
        && partNumber == GetDelayInstrumentUnlocked()
        && performanceGlobals.EffectSelect >= 1
        && performanceGlobals.EffectSelect <= 12
        && ((performanceGlobals.EffectSelect - 1u) % 3u) == 0u
        && state.ChordGroupAge != 0)
        delaySourceTracked = m_DelaySourceTracker.Register(note,
            static_cast<uint8_t>(partNumber), static_cast<uint8_t>(partNumber),
            static_cast<uint8_t>(voiceNumber), state.ChordGroupAge);

    // Native Delay is a retriggered voice event, not a sample-buffer echo.
    // This live path still uses a provisional velocity approximation. The
    // exact firmware four-record/feedback/operator-level model is tested in
    // CTX81ZDelayRecordBank and CTX81ZDelayOperatorLevel but is not yet routed
    // through the allocated OPZ voices. Keep the two paths visibly separate.
    if (!chordGenerated && partNumber == GetDelayInstrumentUnlocked()
        && delaySourceTracked
        && performanceGlobals.EffectSelect >= 1
        && performanceGlobals.EffectSelect <= 12
        && ((performanceGlobals.EffectSelect - 1u) % 3u) == 0u)
    {
        const unsigned memory = (performanceGlobals.EffectSelect - 1u) / 3u;
        CTX81ZSysEx::TEffectMemoryBank::TMemory effect;
        if (m_EffectMemoryBank.Get(memory, &effect))
        {
            const uint8_t echoVelocity = static_cast<uint8_t>(
                (static_cast<unsigned>(velocity) * effect.DelayLevel + 49u) / 99u);
            if (echoVelocity != 0)
                m_DelayScheduler.Schedule(note, echoVelocity, effect.DelayTime,
                    effect.DelayPitch, m_PerformanceEffectMilliseconds,
                    state.ChordGroupAge, m_TuningParameters.DelayTimerTickMs);
        }
    }
    state.PortamentoActive = portamentoStartOffset != 0; state.PortamentoStartOffset = portamentoStartOffset;
    state.PortamentoOffset = portamentoStartOffset; state.PortamentoDurationMs = portamentoDurationMs;
    m_PartState[partNumber].LastNote = note; m_PartState[partNumber].HasLastNote = true;
    return true;
}

bool CTX81ZEngine::NoteOff(unsigned part, uint8_t note)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = NoteOffUnlocked(part,note); m_Lock.Release(); return r; }

bool CTX81ZEngine::NoteOffUnlocked(unsigned partNumber, uint8_t note)
{
    CTX81ZPerformance::TPart part;
    CTX81ZVoice voice; CTX81ZVoice::TGlobal global;
    CTX81ZPerformance::TGlobals globals;
    const bool mono = m_CurrentPerformance.GetPart(partNumber, &part)
        && GetVoiceUnlocked(part.VoiceNumberMSB * 128u + part.VoiceNumber, &voice)
        && voice.GetGlobalParameters(&global) && m_CurrentPerformance.GetGlobals(&globals)
        && (global.MonoMode || globals.AssignMode != 0);
    if (mono)
    {
        TPartState &state = m_PartState[partNumber];
        int found = -1; uint32_t oldestAge = 0xffffffffu;
        for (unsigned i = 0; i < state.MonoNoteCount; ++i)
            if (state.MonoNotes[i].Note == note && state.MonoNotes[i].KeyDown
                && state.MonoNotes[i].Age < oldestAge)
            { oldestAge = state.MonoNotes[i].Age; found = static_cast<int>(i); }
        if (found < 0) return false;
        const TMonoNote originalEntry = state.MonoNotes[found];
        const bool retainedBySustain = global.SustainEnable && state.Sustain;
        if (retainedBySustain)
        { state.MonoNotes[found].KeyDown = false; state.MonoNotes[found].Sustained = true; }
        else
        {
            for (unsigned i = static_cast<unsigned>(found) + 1; i < state.MonoNoteCount; ++i)
                state.MonoNotes[i - 1] = state.MonoNotes[i];
            --state.MonoNoteCount;
        }
        int activeSlot = -1;
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].Part == partNumber)
            { activeSlot = static_cast<int>(i); break; }
        if (activeSlot >= 0 && m_Slots[activeSlot].MonoNoteAge == oldestAge
            && !RestoreMonoNoteUnlocked(partNumber))
        {
            // Restore the logical key if the OPZ rejected the release or
            // replacement. A repeated Note Off can then retry the transition.
            if (retainedBySustain)
                state.MonoNotes[found] = originalEntry;
            else if (state.MonoNoteCount < MonoNoteStackSize)
            {
                for (unsigned i = state.MonoNoteCount; i > static_cast<unsigned>(found); --i)
                    state.MonoNotes[i] = state.MonoNotes[i - 1];
                state.MonoNotes[found] = originalEntry;
                ++state.MonoNoteCount;
            }
            return false;
        }
        return true;
    }

    // For Delay-enabled source keys, the ledger is authoritative: a stolen
    // older key must be consumed before a newer same-pitch key still sounding
    // in the allocator. Sustain keeps the ledger entry until pedal release.
    CTX81ZDelaySourceTracker::TSource trackedSource;
    const bool tracked = partNumber == GetDelayInstrumentUnlocked()
        && m_DelaySourceTracker.FindOldest(
            static_cast<uint8_t>(partNumber), note, &trackedSource);
    uint32_t groupAge = tracked ? trackedSource.AllocatorToken : 0;
    if (tracked)
    {
        bool ownerStillAllocated = false;
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].KeyDown
                && m_Slots[i].Part == partNumber
                && m_Slots[i].ChordGroupAge == groupAge)
            { ownerStillAllocated = true; break; }
        if (!ownerStillAllocated)
        {
            // A stolen source still obeys the instrument's sustain setting.
            // Retain its generated voices and pending recurrence until pedal
            // up, even though the original allocator slot no longer exists.
            CTX81ZVoice sourceVoice;
            CTX81ZVoice::TGlobal sourceGlobal;
            if (m_PartState[partNumber].Sustain
                && GetVoiceUnlocked(trackedSource.VoiceNumber, &sourceVoice)
                && sourceVoice.GetGlobalParameters(&sourceGlobal)
                && sourceGlobal.SustainEnable)
            {
                for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
                    if (m_Slots[i].Active && m_Slots[i].DelayGenerated
                        && m_Slots[i].Part == partNumber
                        && m_Slots[i].ChordGroupAge == groupAge)
                    {
                        m_Slots[i].KeyDown = false;
                        m_Slots[i].Sustained = true;
                    }
                m_DelaySourceTracker.MarkSustained(groupAge);
                return true;
            }

            // The source allocator slot may have been stolen while one or
            // more generated Delay voices are still sounding. Retire only
            // echoes carrying this exact source generation, and keep the
            // ledger/queued recurrence intact if any OPZ key-off is rejected.
            bool releaseComplete = true;
            for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            {
                if (!m_Slots[i].Active || !m_Slots[i].DelayGenerated
                    || m_Slots[i].Part != partNumber
                    || m_Slots[i].ChordGroupAge != groupAge)
                    continue;
                if (!ReleaseSlotUnlocked(i, true))
                    releaseComplete = false;
            }
            if (!releaseComplete) return false;
            m_DelayScheduler.CancelGroup(groupAge);
            m_DelaySourceTracker.RemoveToken(groupAge);
            return true;
        }
    }
    else
    {
        uint32_t oldestGroup = 0xffffffffu;
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].KeyDown
                && m_Slots[i].Part == partNumber
                && m_Slots[i].SourceNote == note
                && m_Slots[i].Age < oldestGroup)
                oldestGroup = m_Slots[i].Age;
        if (oldestGroup == 0xffffffffu)
        {
            // Keys without a recorded owner cannot have scheduled echoes:
            // Note On skips scheduling when the bounded ledger is full.
            // Never cancel an unrelated same-pitch event by age.
            return false;
        }

        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].KeyDown
                && m_Slots[i].Part == partNumber
                && m_Slots[i].SourceNote == note
                && m_Slots[i].Age == oldestGroup)
            { groupAge = m_Slots[i].ChordGroupAge; break; }
        if (groupAge == 0) return false;
    }

    // Release/sustain only the voices owned by the selected source-key
    // generation, never a replacement which reused the physical slot.

    bool handled = false;
    bool releaseComplete = true;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
    {
        if (!m_Slots[i].Active || !m_Slots[i].KeyDown
            || m_Slots[i].Part != partNumber
            || m_Slots[i].ChordGroupAge != groupAge) continue;
        const bool sustainSupported = GetVoiceUnlocked(m_Slots[i].VoiceNumber, &voice)
            && voice.GetGlobalParameters(&global) && global.SustainEnable;
        if (sustainSupported && m_PartState[partNumber].Sustain)
        {
            m_Slots[i].KeyDown = false;
            m_Slots[i].Sustained = true;
            if (partNumber == GetDelayInstrumentUnlocked())
                m_DelaySourceTracker.MarkSustained(groupAge);
        }
        else
        {
            if (!ReleaseSlotUnlocked(i, true))
                releaseComplete = false;
        }
        handled = true;
    }
    // A chord/group may own more than one physical voice. Do not cancel
    // delayed events or remove its source token unless every key-off has
    // been acknowledged; a failed member must remain retryable.
    if (handled && releaseComplete
        && partNumber == GetDelayInstrumentUnlocked()
        && !m_PartState[partNumber].Sustain)
    {
        m_DelayScheduler.CancelGroup(groupAge);
        m_DelaySourceTracker.RemoveToken(groupAge);
    }
    return handled && releaseComplete;
}

bool CTX81ZEngine::SetSustain(unsigned part, bool enabled)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = SetSustainUnlocked(part,enabled); m_Lock.Release(); return r; }
bool CTX81ZEngine::SetSustainUnlocked(unsigned part, bool enabled)
{
    m_PartState[part].Sustain = enabled;
    if (!enabled)
    {
        bool result = true;
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].Part == part && m_Slots[i].Sustained)
            {
                if (!ReleaseSlotUnlocked(i, true))
                    result = false;
            }
        if (result && part == GetDelayInstrumentUnlocked())
        {
            // Defer cancellation until every sustained voice has acknowledged
            // key-off. The tracker retains each generation while the loop
            // releases slots, so pending echoes can be cancelled as one
            // successful transaction rather than partially on failure.
            for (unsigned sourceIndex = 0;
                 sourceIndex < m_DelaySourceTracker.GetCount(); ++sourceIndex)
            {
                CTX81ZDelaySourceTracker::TSource source;
                if (m_DelaySourceTracker.GetAt(sourceIndex, &source)
                    && source.Part == part && !source.KeyDown)
                    m_DelayScheduler.CancelGroup(source.AllocatorToken);
            }
            m_DelaySourceTracker.RemoveSustained(static_cast<uint8_t>(part));
        }
        else if (result)
            m_DelaySourceTracker.RemoveSustained(static_cast<uint8_t>(part));
        if (result)
        {
            for (unsigned i = 0; i < m_PartState[part].MonoNoteCount; )
            {
                if (m_PartState[part].MonoNotes[i].Sustained)
                {
                    for (unsigned j = i + 1; j < m_PartState[part].MonoNoteCount; ++j)
                        m_PartState[part].MonoNotes[j - 1] = m_PartState[part].MonoNotes[j];
                    --m_PartState[part].MonoNoteCount;
                }
                else ++i;
            }
            CTX81ZPerformance::TPart currentPart; CTX81ZVoice currentVoice;
            CTX81ZVoice::TGlobal currentGlobal; CTX81ZPerformance::TGlobals currentGlobals;
            const bool mono = m_CurrentPerformance.GetPart(part, &currentPart)
                && GetVoiceUnlocked(currentPart.VoiceNumberMSB * 128u + currentPart.VoiceNumber, &currentVoice)
                && currentVoice.GetGlobalParameters(&currentGlobal)
                && m_CurrentPerformance.GetGlobals(&currentGlobals)
                && (currentGlobal.MonoMode || currentGlobals.AssignMode != 0);
            if (mono) result = RestoreMonoNoteUnlocked(part) && result;
        }
        if (!result) return false;
    }
    return true;
}

bool CTX81ZEngine::PitchBend(unsigned part, int16_t value)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = PitchBendUnlocked(part,value); m_Lock.Release(); return r; }
bool CTX81ZEngine::PitchBendUnlocked(unsigned partNumber, int16_t value)
{
    if (value < -8192)
        value = -8192;
    if (value > 8191)
        value = 8191;
    m_PartState[partNumber].PitchBend = value;
    CTX81ZPerformance::TPart part; if (!m_CurrentPerformance.GetPart(partNumber, &part)) return false;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i) if (m_Slots[i].Active && m_Slots[i].Part == partNumber)
    {
        CTX81ZVoice voice;
        if (!GetVoiceUnlocked(m_Slots[i].VoiceNumber, &voice)
            || !m_Driver[i / ChannelsPerChip].SetPitch(i % ChannelsPerChip, voice, part, m_Slots[i].Note, value,
                static_cast<int16_t>(m_Slots[i].PitchEGOffset + m_Slots[i].PortamentoOffset))) return false;
    }
    return true;
}

bool CTX81ZEngine::AllNotesOff(unsigned part)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = AllNotesOffUnlocked(part); m_Lock.Release(); return r; }
bool CTX81ZEngine::AllNotesOffUnlocked(unsigned part)
{
    bool result = true;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].Part == part)
            result = ReleaseSlotUnlocked(i, true) && result;
    if (!result) return false;
    // Do not discard pending Delay ownership until every active voice has
    // acknowledged key-off; a failed OPZ write must remain retryable.
    if (part == GetDelayInstrumentUnlocked()) m_DelayScheduler.Reset();
    m_DelaySourceTracker.ClearPart(static_cast<uint8_t>(part));
    m_PartState[part].HasLastNote = false;
    m_PartState[part].MonoNoteCount = 0;
    return true;
}
bool CTX81ZEngine::AllSoundOffUnlocked(unsigned part)
{
    if (part == GetDelayInstrumentUnlocked()) m_DelayScheduler.Reset();
    m_DelaySourceTracker.ClearPart(static_cast<uint8_t>(part));
    // MIDI CC120 is an immediate mute: unlike CC123, it also discards
    // software pitch-envelope release state left by already-keyed-off notes.
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if ((m_Slots[i].Active || m_Slots[i].PitchEGRelease)
            && m_Slots[i].Part == part)
        {
            m_Driver[i / ChannelsPerChip].SilenceChannel(i % ChannelsPerChip);
            memset(&m_Slots[i], 0, sizeof(m_Slots[i]));
        }
    m_PartState[part].HasLastNote = false;
    m_PartState[part].MonoNoteCount = 0;
    return true;
}

bool CTX81ZEngine::SetControllerChangeMode(EControllerChangeMode mode, uint8_t globalChannel)
{
    if (mode != ControllerChangeOff && mode != ControllerChangeNormal
        && mode != ControllerChangeGlobal) return false;
    if (globalChannel > 15) return false;
    m_Lock.Acquire();
    m_ControllerChangeMode = mode;
    m_GlobalControllerChannel = globalChannel;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::SetPitchBendMode(EControllerChangeMode mode, uint8_t globalChannel)
{
    if (mode != ControllerChangeOff && mode != ControllerChangeNormal
        && mode != ControllerChangeGlobal) return false;
    if (globalChannel > 15) return false;
    m_Lock.Acquire();
    m_PitchBendMode = mode;
    m_GlobalPitchBendChannel = globalChannel;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::GetOperatorEnableMask(uint8_t *mask) const
{
    if (mask == 0) return false;
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    *mask = m_OperatorEnableMask;
    self->m_Lock.Release();
    return true;
}

bool CTX81ZEngine::SetOperatorEnableMask(uint8_t mask)
{
    if ((mask & 0xF0u) != 0) return false;
    m_Lock.Acquire();
    m_OperatorEnableMask = mask;
    const bool result = RefreshActiveVoiceLevelsUnlocked();
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::SetOperatorEnabled(unsigned operatorNumber, bool enabled)
{
    if (operatorNumber >= CTX81ZVoice::OperatorCount) return false;
    m_Lock.Acquire();
    const uint8_t bit = static_cast<uint8_t>(1u << operatorNumber);
    m_OperatorEnableMask = enabled
        ? static_cast<uint8_t>(m_OperatorEnableMask | bit)
        : static_cast<uint8_t>(m_OperatorEnableMask & ~bit);
    const bool result = RefreshActiveVoiceLevelsUnlocked();
    m_Lock.Release();
    return result;
}

void CTX81ZEngine::BuildOperatorEnableAttenuationUnlocked(
    uint8_t attenuation[4]) const
{
    static const uint8_t OperatorMap[4] = { 3, 1, 2, 0 };
    for (unsigned loopOperator = 0; loopOperator < 4; ++loopOperator)
        attenuation[loopOperator] =
            (m_OperatorEnableMask & (1u << OperatorMap[loopOperator])) != 0
                ? 0u : 127u;
}

bool CTX81ZEngine::RefreshActiveVoiceLevelsUnlocked()
{
    uint8_t attenuation[4];
    BuildOperatorEnableAttenuationUnlocked(attenuation);
    bool result = true;
    for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
    {
        const TSlot &state = m_Slots[slot];
        if (!state.Active) continue;
        if (state.Part >= PartCount)
        {
            result = false;
            continue;
        }
        CTX81ZPerformance::TPart part;
        CTX81ZVoice voice;
        if (!m_CurrentPerformance.GetPart(state.Part, &part)
            || !GetVoiceUnlocked(state.VoiceNumber, &voice))
        {
            result = false;
            continue;
        }
        CTX81ZPerformance::TGlobals globals;
        if (m_CurrentPerformance.GetGlobals(&globals))
            ApplyNativePanToPart(m_EffectMemoryBank, globals, &part,
                state.Note, state.Velocity,
                m_TuningParameters.PanRangeScalePercent);
        part.Volume = static_cast<uint8_t>(
            (static_cast<unsigned>(part.Volume)
             * m_PartState[state.Part].Volume
             * m_PartState[state.Part].Expression + 8064u) / 16129u);
        if (!m_Driver[slot / ChannelsPerChip].SetLevel(
                slot % ChannelsPerChip, voice, part, state.Note,
                state.Velocity, m_PartState[state.Part].Breath,
                m_PartState[state.Part].Foot, false, attenuation))
            result = false;
    }
    return result;
}

bool CTX81ZEngine::SetAftertouchToBreath(bool enabled)
{
    m_Lock.Acquire();
    m_AftertouchToBreath = enabled;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::SetNoteSwitch(uint8_t mode)
{
    if (mode > 2) return false;
    m_Lock.Acquire();
    m_NoteSwitch = mode;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::ApplySystemSetup(const CTX81ZSysEx::TSystemSetup &setup)
{
    if (setup.ControllerChangeSwitch > 17 || setup.PitchBendSwitch > 17
        || setup.NoteSwitch > 2 || setup.AftertouchEnable > 1) return false;
    const EControllerChangeMode controllerMode = setup.ControllerChangeSwitch == 0
        ? ControllerChangeOff
        : (setup.ControllerChangeSwitch == 1 ? ControllerChangeNormal : ControllerChangeGlobal);
    const EControllerChangeMode pitchMode = setup.PitchBendSwitch == 0
        ? ControllerChangeOff
        : (setup.PitchBendSwitch == 1 ? ControllerChangeNormal : ControllerChangeGlobal);
    const uint8_t controllerChannel = setup.ControllerChangeSwitch >= 2
        ? setup.ControllerChangeSwitch - 2 : 0;
    const uint8_t pitchChannel = setup.PitchBendSwitch >= 2
        ? setup.PitchBendSwitch - 2 : 0;

    // Apply the three coupled runtime switches atomically with respect to MIDI input.
    m_Lock.Acquire();
    m_ControllerChangeMode = controllerMode;
    m_GlobalControllerChannel = controllerChannel;
    m_PitchBendMode = pitchMode;
    m_GlobalPitchBendChannel = pitchChannel;
    m_AftertouchToBreath = setup.AftertouchEnable != 0;
    m_NoteSwitch = setup.NoteSwitch;
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::SetController(unsigned part, uint8_t controller, uint8_t value)
{
    if (part >= PartCount || value > 127) return false;
    m_Lock.Acquire(); bool result = true;
    switch (controller)
    {
    case 1: m_PartState[part].ModWheel = value; break;
    case 2: m_PartState[part].Breath = value; break;
    case 4: m_PartState[part].Foot = value; break;
    case 7:
        m_PartState[part].Volume = value;
        result = m_InstrumentVolumeState.ApplyMidiCC7(part, value);
        break;
    case 11: m_PartState[part].Expression = value; break;
    case 64: result = SetSustainUnlocked(part, value >= 64); break;
    case 65: m_PartState[part].PortamentoSwitchReceived = true; m_PartState[part].PortamentoSwitch = value >= 64; break;
    case 120: result = AllSoundOffUnlocked(part); break;
    case 123: result = AllNotesOffUnlocked(part); break;
    default: break;
    }
    if (controller == 1 || controller == 2 || controller == 4)
        result = UpdateGlobalLFOControllerDepthsUnlocked() && result;
    m_Lock.Release(); return result;
}

static int16_t PitchLevelToOffset(uint8_t level,
                                  const TTX81ZTuningParameters &tuning)
{
    // Convert the provisional logarithmic PL scale to YM2414 pitch units.
    // The span is configurable pending real-instrument calibration.
    if (level > 99) level = 99;
    const int32_t unitsPer50Levels =
        static_cast<int32_t>(tuning.PEGSemitonesPer50Levels) * 128;
    return static_cast<int16_t>(
        (static_cast<int>(level) - 50) * unitsPer50Levels / 50);
}

unsigned CTX81ZEngine::GetDelayInstrumentUnlocked() const
{
    // HI_CALL_0F stores the first nonzero M00F6 instrument index in M784E.
    // The host's shared allocator may assign that instrument to any chip
    // channel, but the performance instrument identity remains the PCED part.
    for (unsigned instrument = 0; instrument < PartCount; ++instrument)
    {
        CTX81ZPerformance::TPart part;
        if (m_CurrentPerformance.GetPart(instrument, &part)
            && part.MaxNotes != 0)
            return instrument;
    }
    return PartCount;
}

void CTX81ZEngine::ProcessPerformanceDelayUnlocked(uint32_t frames, uint32_t sampleRate)
{
    // Carry the fractional millisecond remainder so small audio blocks do not
    // accumulate timing drift. The engine clock is monotonic modulo uint32_t.
    const uint64_t numerator = static_cast<uint64_t>(frames) * 1000u
        + m_PerformanceEffectFrameRemainder;
    m_PerformanceEffectMilliseconds += static_cast<uint32_t>(numerator / sampleRate);
    m_PerformanceEffectFrameRemainder = static_cast<uint32_t>(numerator % sampleRate);

    // A post-start Delay-cap retirement can fail after the new echo has
    // already started. Retry any resulting over-cap state on the next audio
    // block, even when no further echo event becomes due.
    for (;;)
    {
        unsigned activeDelayed = 0;
        int oldestDelayedSlot = -1;
        uint32_t oldestDelayedAge = 0xffffffffu;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
        {
            if (!m_Slots[slot].Active || !m_Slots[slot].DelayGenerated) continue;
            ++activeDelayed;
            if (m_Slots[slot].Age < oldestDelayedAge)
            {
                oldestDelayedAge = m_Slots[slot].Age;
                oldestDelayedSlot = static_cast<int>(slot);
            }
        }
        if (activeDelayed <= 4 || oldestDelayedSlot < 0) break;
        if (!ReleaseSlotUnlocked(static_cast<unsigned>(oldestDelayedSlot), true))
            return;
    }

    CTX81ZDelayScheduler::TEvent event;
    while (m_DelayScheduler.PeekDue(m_PerformanceEffectMilliseconds, &event))
    {
        // Keep the event queued until its generated voice has been accepted.
        // This prevents a transient allocation/OPZ failure from silently
        // consuming a due echo and losing it permanently.
        uint8_t shifted = 0;
        const unsigned pitchParameter =
            static_cast<unsigned>(event.PitchSemitones + 24);
        if (!CTX81ZDelayPitch::Calculate(event.Note, pitchParameter,
                                         event.EchoCount, &shifted))
            break;
        // Generated echoes retain their source-note/group identity. This lets
        // Note Off and sustain release the original and its delayed retrigger
        // together, while preventing the echo from recursively scheduling.
        // Preserve the oldest generated voice until the replacement has
        // completed its OPZ start sequence. NoteOnUnlocked reserves only a
        // free physical channel for generated echoes.
        int oldestDelayedSlot = -1;
        uint32_t oldestDelayedAge = 0xffffffffu;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
        {
            if (!m_Slots[slot].Active || !m_Slots[slot].DelayGenerated) continue;
            if (m_Slots[slot].Age < oldestDelayedAge)
            {
                oldestDelayedAge = m_Slots[slot].Age;
                oldestDelayedSlot = static_cast<int>(slot);
            }
        }

        bool retiredForCapacity = false;
        bool hasFreeSlot = false;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if (!m_Slots[slot].Active) { hasFreeSlot = true; break; }

        // When the hardware pool is full and all four Delay voices are
        // occupied, the oldest echo itself is the only reusable channel that
        // preserves the four-echo cap. Its key-off must be acknowledged before
        // the allocator can reuse it. If key-off fails, leave the event queued.
        // (A failed subsequent programming sequence cannot restore the old
        // sound; the OPZ interface has no atomic voice-swap primitive.)
        if (!hasFreeSlot && oldestDelayedSlot >= 0)
        {
            if (!ReleaseSlotUnlocked(static_cast<unsigned>(oldestDelayedSlot), true))
                break;
            retiredForCapacity = true;
        }

        if (!NoteOnUnlocked(GetDelayInstrumentUnlocked(), shifted, event.Velocity,
                            true, event.Note, event.Group, true))
            break;

        // With spare hardware capacity, preserve the old echo until the new
        // voice has started, then enforce the four-voice limit.
        if (!retiredForCapacity)
        {
            unsigned activeDelayed = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if (m_Slots[slot].Active && m_Slots[slot].DelayGenerated)
                    ++activeDelayed;
            if (activeDelayed > 4 && oldestDelayedSlot >= 0
                && m_Slots[oldestDelayedSlot].Active
                && m_Slots[oldestDelayedSlot].DelayGenerated
                && m_Slots[oldestDelayedSlot].Age == oldestDelayedAge)
            {
                // If the OPZ rejects this key-off, the next audio block retries
                // the cap cleanup before processing another due event.
                if (!ReleaseSlotUnlocked(static_cast<unsigned>(oldestDelayedSlot), true))
                {
                    // The new echo is already sounding, so its due event must
                    // still be committed. Do not start further echoes in this
                    // block while the four-voice cap is unresolved; the retry
                    // pass at the next block will retire the oldest voice.
                    if (!m_DelayScheduler.CommitDue(
                            m_PerformanceEffectMilliseconds, event))
                        break;
                    break;
                }
            }
        }

        // NoteOnUnlocked has completed its allocator and OPZ start sequence.
        // The engine lock prevents another path from replacing this queue
        // entry between PeekDue and CommitDue.
        if (!m_DelayScheduler.CommitDue(m_PerformanceEffectMilliseconds, event))
            break;
    }
}

void CTX81ZEngine::AdvancePitchEnvelope(uint32_t frames, uint32_t sampleRate)
{
    if (frames == 0 || sampleRate == 0) return;
    m_Lock.Acquire();
    for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
    {
        TSlot &state = m_Slots[slot];
        const bool releasing = state.PitchEGRelease;
        const bool advancePEG = releasing || (state.Active && state.PitchEGStage < 2);
        const bool advancePortamento = state.Active && state.PortamentoActive;
        if ((!state.Active && !releasing) || (!advancePEG && !advancePortamento))
            continue;

        CTX81ZVoice voice;
        CTX81ZPerformance::TPart part;
        if (!GetVoiceUnlocked(state.VoiceNumber, &voice)
            || !m_CurrentPerformance.GetPart(state.Part, &part)) continue;

        bool pitchChanged = false;
        if (advancePEG)
        {
            uint32_t remainingFrames = frames;
            while (remainingFrames != 0)
            {
                if (state.Active && state.PitchEGStage >= 2) break;
                if (!state.Active && !state.PitchEGRelease) break;
                if (state.PitchEGStage >= 3) break;

                const unsigned stage = state.PitchEGStage;
                uint8_t rate = 0, target = 50;
                if (!voice.GetGlobalParameter(25 + stage, &rate)
                    || !voice.GetGlobalParameter(28 + stage, &target)) break;
                const uint8_t start = state.PitchEGCurrentLevel;

                // DX11 rates are logarithmic. This bounded approximation maps PR=0
                // to about 3.05 seconds and PR=99 to about 50 milliseconds.
                const uint32_t fastestMs = m_TuningParameters.PEGFastestStageMs;
                const uint32_t durationSpanMs =
                    m_TuningParameters.PEGLowRateStageMs - fastestMs;
                const uint32_t durationMs = fastestMs
                    + ((99u - rate) * (99u - rate) * durationSpanMs) / 9801u;
                uint32_t duration = (durationMs * sampleRate) / 1000u;
                if (duration == 0) duration = 1;
                if (state.PitchEGElapsedFrames >= duration)
                    state.PitchEGElapsedFrames = duration;

                const uint32_t stageRemaining = duration - state.PitchEGElapsedFrames;
                if (remainingFrames >= stageRemaining)
                {
                    state.PitchEGElapsedFrames = 0;
                    state.PitchEGCurrentLevel = target;
                    state.PitchEGOffset = PitchLevelToOffset(target, m_TuningParameters);
                    ++state.PitchEGStage;
                    remainingFrames -= stageRemaining;
                    pitchChanged = true;
                    // PL2 is held for as long as the key is down. PR3 starts only
                    // after NoteOff has moved this slot into PitchEGRelease.
                    if (state.Active && state.PitchEGStage >= 2) break;
                    if (state.PitchEGStage >= 3)
                    {
                        state.PitchEGRelease = false;
                        break;
                    }
                }
                else
                {
                    state.PitchEGElapsedFrames += remainingFrames;
                    const int level = static_cast<int>(start)
                        + (static_cast<int>(target) - static_cast<int>(start))
                          * static_cast<int>(state.PitchEGElapsedFrames)
                          / static_cast<int>(duration);
                    state.PitchEGCurrentLevel = static_cast<uint8_t>(level);
                    state.PitchEGOffset = PitchLevelToOffset(static_cast<uint8_t>(level), m_TuningParameters);
                    remainingFrames = 0;
                    pitchChanged = true;
                }
            }
        }

        if (advancePortamento)
        {
            if (state.PortamentoDurationFrames == 0)
            {
                uint64_t duration = static_cast<uint64_t>(state.PortamentoDurationMs)
                    * sampleRate / 1000u;
                if (duration == 0) duration = 1;
                if (duration > 0xffffffffu) duration = 0xffffffffu;
                state.PortamentoDurationFrames = static_cast<uint32_t>(duration);
            }
            const uint32_t remaining = state.PortamentoDurationFrames
                - state.PortamentoElapsedFrames;
            state.PortamentoElapsedFrames += frames < remaining ? frames : remaining;
            const int32_t scaled = static_cast<int32_t>(state.PortamentoStartOffset)
                * static_cast<int32_t>(state.PortamentoDurationFrames
                                       - state.PortamentoElapsedFrames);
            state.PortamentoOffset = static_cast<int16_t>(
                scaled / static_cast<int32_t>(state.PortamentoDurationFrames));
            if (state.PortamentoElapsedFrames >= state.PortamentoDurationFrames)
            {
                state.PortamentoOffset = 0;
                state.PortamentoActive = false;
            }
            pitchChanged = true;
        }

        if (pitchChanged)
        {
            // PEG and portamento are independent pitch contributions. Sum them
            // only at the register boundary so either trajectory can progress
            // without resetting the other.
            const int combinedOffset = static_cast<int>(state.PitchEGOffset)
                + static_cast<int>(state.PortamentoOffset);
            if (!m_Driver[slot / ChannelsPerChip].SetPitch(
                    slot % ChannelsPerChip, voice, part, state.Note,
                    m_PartState[state.Part].PitchBend,
                    static_cast<int16_t>(combinedOffset)))
            {
                // Keep the last valid frequency if the register queue is full.
            }
        }
    }
    // Native DX11 Pan with LFO source follows the live primary YM2414
    // LFO sample. The LLE backend exposes its unscaled waveform; a backend
    // without that capability leaves this effect inactive rather than
    // substituting a guessed oscillator.
    CTX81ZPerformance::TGlobals performanceGlobals;
    if (m_CurrentPerformance.GetGlobals(&performanceGlobals)
        && performanceGlobals.EffectSelect >= 1
        && performanceGlobals.EffectSelect <= 12
        && ((performanceGlobals.EffectSelect - 1u) % 3u) == 1u)
    {
        const unsigned memory = (performanceGlobals.EffectSelect - 1u) / 3u;
        CTX81ZSysEx::TEffectMemoryBank::TMemory effect;
        uint8_t lfoValue = 64;
        if (m_EffectMemoryBank.Get(memory, &effect)
            && effect.PanSelect == CTX81ZPanEffect::SourceLFO
            && m_Driver[0].GetLFOValue(&lfoValue))
        {
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            {
                const TSlot &state = m_Slots[slot];
                if (!state.Active) continue;
                CTX81ZPerformance::TPart part;
                CTX81ZVoice voice;
                if (!m_CurrentPerformance.GetPart(state.Part, &part)
                    || (part.OutputAssign != 1 && part.OutputAssign != 2)
                    || !GetVoiceUnlocked(state.VoiceNumber, &voice))
                    continue;

                uint8_t position = 64, gain = 127;
                if (!CTX81ZPanEffect::Calculate(effect.PanSelect,
                        effect.PanDirection, effect.PanRange,
                        state.Note, state.Velocity, lfoValue, &position,
                        m_TuningParameters.PanRangeScalePercent)
                    || !CTX81ZPanEffect::GetPartGain(part.OutputAssign,
                        position, &gain))
                    continue;

                // Rebuild from the unpanned PCED volume every block; never
                // compound attenuation from the previous LFO sample.
                part.Volume = static_cast<uint8_t>(
                    (static_cast<unsigned>(part.Volume)
                     * m_PartState[state.Part].Volume
                     * m_PartState[state.Part].Expression + 8064u) / 16129u);
                part.Volume = static_cast<uint8_t>(
                    (static_cast<unsigned>(part.Volume) * gain + 63u) / 127u);
                uint8_t operatorEnableAttenuation[4];
                BuildOperatorEnableAttenuationUnlocked(operatorEnableAttenuation);
                m_Driver[slot / ChannelsPerChip].SetLevel(
                    slot % ChannelsPerChip, voice, part, state.Note,
                    state.Velocity, m_PartState[state.Part].Breath,
                    m_PartState[state.Part].Foot, true,
                    operatorEnableAttenuation);
            }
        }
    }

    // Events due within this block are started at the block boundary;
    // they must not have their pitch envelope advanced retroactively.
    ProcessPerformanceDelayUnlocked(frames, sampleRate);
    m_Lock.Release();
}

unsigned CTX81ZEngine::GetActiveVoiceCount() const
{
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this); self->m_Lock.Acquire();
    unsigned count = 0; for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i) if (m_Slots[i].Active) ++count;
    self->m_Lock.Release(); return count;
}

unsigned CTX81ZEngine::GetActiveChipCount() const
{
    CTX81ZEngine *self = const_cast<CTX81ZEngine *>(this);
    self->m_Lock.Acquire();
    bool active[ChipCount] = {};
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active) active[i / ChannelsPerChip] = true;
    unsigned count = 0;
    for (unsigned i = 0; i < ChipCount; ++i) if (active[i]) ++count;
    self->m_Lock.Release();
    return count;
}

bool CTX81ZEngine::NoteOnChannel(uint8_t channel, uint8_t note, uint8_t velocity)
{
    if (channel > 15 || note > 127) return false;
    m_Lock.Acquire();
    if ((m_NoteSwitch == 1 && (note & 1) == 0)
        || (m_NoteSwitch == 2 && (note & 1) != 0))
    { m_Lock.Release(); return false; }
    CTX81ZPerformance::TGlobals globals;
    bool handled = false, result = m_CurrentPerformance.GetGlobals(&globals);
    for (unsigned p = 0; result && p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (m_CurrentPerformance.GetPart(p, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16))
        { handled = true; if (!NoteOnUnlocked(p, note, velocity)) result = false; }

        // Firmware F_995A stops building the channel mask after the first
        // part whenever PFM_EDIT_ASSIGN is set, even if that part is inactive
        // or does not receive this channel. The resulting M00DA mask is used
        // by RX_NOTE_ON, so later parts must not be considered here.
        if (globals.AssignMode != 0) break;
    }
    m_Lock.Release(); return handled && result;
}

bool CTX81ZEngine::NoteOffChannel(uint8_t channel, uint8_t note)
{
    if (channel > 15 || note > 127) return false;
    m_Lock.Acquire();
    if ((m_NoteSwitch == 1 && (note & 1) == 0)
        || (m_NoteSwitch == 2 && (note & 1) != 0))
    { m_Lock.Release(); return false; }
    CTX81ZPerformance::TGlobals globals;
    bool handled = false;
    bool result = m_CurrentPerformance.GetGlobals(&globals);
    for (unsigned p = 0; result && p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (m_CurrentPerformance.GetPart(p, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16))
        {
            if (NoteOffUnlocked(p, note)) handled = true;
        }

        // RX_NOTE_OFF consumes the same M00DA mask as RX_NOTE_ON.
        if (globals.AssignMode != 0) break;
    }
    m_Lock.Release(); return handled;
}

bool CTX81ZEngine::PitchBendChannel(uint8_t channel, int16_t value)
{
    if (channel > 15) return false;
    m_Lock.Acquire();
    if (m_PitchBendMode == ControllerChangeOff)
    { m_Lock.Release(); return false; }
    const bool globalBroadcast = m_PitchBendMode == ControllerChangeGlobal
        && channel == m_GlobalPitchBendChannel;
    bool handled = false, result = true;
    for (unsigned p = 0; p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (m_CurrentPerformance.GetPart(p, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16 || globalBroadcast))
        { handled = true; if (!PitchBendUnlocked(p, value)) result = false; }
    }
    m_Lock.Release(); return handled && result;
}

bool CTX81ZEngine::ControllerChannel(uint8_t channel, uint8_t controller, uint8_t value)
{
    if (channel > 15 || value > 127) return false;
    m_Lock.Acquire();

    // The TX81Z system switch can disable ordinary controller reception while
    // leaving sustain active. Aftertouch-to-breath is a source substitution:
    // it suppresses CC#2 and maps channel pressure onto the same breath path.
    if (m_ControllerChangeMode == ControllerChangeOff
        && controller != 64 && controller != 123 && controller != 126 && controller != 127)
    { m_Lock.Release(); return false; }
    const bool aftertouchAsBreath = controller == 0xd0 && m_AftertouchToBreath;
    const uint8_t effectiveController = aftertouchAsBreath ? 2
        : (controller == 2 && m_AftertouchToBreath ? 0xff : controller);
    const bool globalBroadcast = m_ControllerChangeMode == ControllerChangeGlobal
        && channel == m_GlobalControllerChannel;

    bool handled = false, result = true;
    for (unsigned p = 0; p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(p, &part) || part.MaxNotes == 0
            || (part.ReceiveChannel != channel && part.ReceiveChannel != 16 && !globalBroadcast))
            continue;

        handled = true;
        switch (effectiveController)
        {
        case 1: m_PartState[p].ModWheel = value; break;
        case 7:
            m_PartState[p].Volume = value;
            result = m_InstrumentVolumeState.ApplyMidiCC7(p, value) && result;
            break;
        case 0: if (value == 0) m_PartState[p].Bank = 0; break;
        case 32: m_PartState[p].Bank = value < VoiceBankCount ? value : 0; break;
        case 2: m_PartState[p].Breath = value; break;
        case 4: m_PartState[p].Foot = value; break;
        case 11: m_PartState[p].Expression = value; break;
        case 0xd0: m_PartState[p].Aftertouch = value; break;
        case 64: result = SetSustainUnlocked(p, value >= 64) && result; break;
        case 65: m_PartState[p].PortamentoSwitchReceived = true; m_PartState[p].PortamentoSwitch = value >= 64; break;
        case 120: result = AllSoundOffUnlocked(p) && result; break;
        case 123: result = AllNotesOffUnlocked(p) && result; break;
        default: break;
        }

        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
        {
            if (!m_Slots[slot].Active || m_Slots[slot].Part != p) continue;
            CTX81ZVoice voice;
            if (!GetVoiceUnlocked(m_Slots[slot].VoiceNumber, &voice))
            { result = false; continue; }
            if (effectiveController == 2 || effectiveController == 4
                || effectiveController == 7 || effectiveController == 11)
            {
                CTX81ZPerformance::TPart activePart = part;
                activePart.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
                    * m_PartState[p].Volume * m_PartState[p].Expression + 8064u) / 16129u);
                uint8_t operatorEnableAttenuation[4];
                BuildOperatorEnableAttenuationUnlocked(operatorEnableAttenuation);
                result = m_Driver[slot / ChannelsPerChip].SetLevel(slot % ChannelsPerChip, voice,
                    activePart, m_Slots[slot].Note, m_Slots[slot].Velocity,
                    m_PartState[p].Breath, m_PartState[p].Foot, true,
                    operatorEnableAttenuation) && result;
            }
        }
    }

    // The OPZ has two shared modulation-depth register pairs. Recompute them
    // once after the matching part controller state has been updated.
    if (handled && (effectiveController == 1 || effectiveController == 2 || effectiveController == 4))
        result = UpdateGlobalLFOControllerDepthsUnlocked() && result;

    m_Lock.Release();
    return handled && result;
}

bool CTX81ZEngine::ProgramChangeChannel(uint8_t channel, uint8_t program, unsigned bankOffset)
{
    if (channel > 15 || program > 31 || bankOffset >= VoiceBankCount) return false;
    m_Lock.Acquire();
    CTX81ZPerformance updated = m_CurrentPerformance;
    bool changed[PartCount] = {};
    bool handled = false;
    bool result = true;

    // Prepare every matching part first. The performance is committed only
    // after all old voices have acknowledged key-off.
    for (unsigned p = 0; p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (updated.GetPart(p, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16))
        {
            handled = true;
            const unsigned selectedBank = (m_PartState[p].Bank + bankOffset) % VoiceBankCount;
            const unsigned voice = selectedBank * VoicesPerBank + program;
            part.VoiceNumberMSB = static_cast<uint8_t>(voice / 128);
            part.VoiceNumber = static_cast<uint8_t>(voice % 128);
            result = updated.SetPart(p, &part) && result;
            changed[p] = result;
        }
    }

    result = result && handled && updated.HasValidVoiceBudget();
    for (unsigned p = 0; result && p < PartCount; ++p)
    {
        if (!changed[p]) continue;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                && m_Slots[slot].Part == p
                && !ReleaseSlotUnlocked(slot))
            { result = false; break; }
    }

    if (result)
    {
        m_CurrentPerformance = updated;
        for (unsigned p = 0; p < PartCount; ++p)
            if (changed[p])
            {
                m_PartState[p].HasLastNote = false;
                m_PartState[p].MonoNoteCount = 0;
            }
        m_bGlobalLFOProgrammed = false;
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::ProgramChangeVoiceTarget(unsigned partNumber, unsigned voiceTarget)
{
    if (partNumber >= PartCount || voiceTarget >= 160) return false;
    m_Lock.Acquire();
    CTX81ZPerformance updated = m_CurrentPerformance;
    CTX81ZPerformance::TPart part;
    bool result = updated.GetPart(partNumber, &part);
    const unsigned previousVoice = result
        ? static_cast<unsigned>(part.VoiceNumberMSB) * 128u + part.VoiceNumber : 0;
    if (result)
    {
        part.VoiceNumberMSB = static_cast<uint8_t>(voiceTarget / 128u);
        part.VoiceNumber = static_cast<uint8_t>(voiceTarget % 128u);
        result = updated.SetPart(partNumber, &part) && updated.HasValidVoiceBudget();
    }
    if (result && previousVoice != voiceTarget)
    {
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                && m_Slots[slot].Part == partNumber
                && !ReleaseSlotUnlocked(slot))
            { result = false; break; }
    }
    if (result)
    {
        m_CurrentPerformance = updated;
        if (previousVoice != voiceTarget)
        {
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
        }
        m_CurrentPerformanceNumber = -1;
        m_bGlobalLFOProgrammed = false;
        ProgramGlobalLFOUnlocked();
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::ProgramChangeCommonVoiceTarget(unsigned voiceTarget)
{
    if (voiceTarget >= 160) return false;
    m_Lock.Acquire();
    CTX81ZVoice selectedVoice;
    bool result = GetVoiceUnlocked(voiceTarget, &selectedVoice);
    if (result)
    {
        // Firmware F_B784 selects the global voice edit buffer. It does not
        // modify any PCED performance-part voice targets.
        m_EditBufferVoice = selectedVoice;
        m_bEditBufferVoiceValid = true;
        m_OperatorEnableMask = 0x0F; // Firmware HI_CALL_1B reloads all operators enabled.
        const bool levelsRefreshed = RefreshActiveVoiceLevelsUnlocked();
        if (!levelsRefreshed) result = false;
    }
    m_Lock.Release();
    return result;
}

bool CTX81ZEngine::ProgramChangeIndividualChannel(uint8_t channel, unsigned voiceTarget)
{
    if (channel > 15 || voiceTarget >= 160) return false;
    m_Lock.Acquire();

    CTX81ZPerformance::TGlobals globals;
    CTX81ZPerformance updated = m_CurrentPerformance;
    bool result = updated.GetGlobals(&globals);
    bool changed[PartCount] = {};
    bool handled = false;

    for (unsigned partNumber = 0; result && partNumber < PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        if (updated.GetPart(partNumber, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16))
        {
            handled = true;
            const unsigned previousVoice =
                static_cast<unsigned>(part.VoiceNumberMSB) * 128u + part.VoiceNumber;
            part.VoiceNumberMSB = static_cast<uint8_t>(voiceTarget / 128u);
            part.VoiceNumber = static_cast<uint8_t>(voiceTarget % 128u);
            result = updated.SetPart(partNumber, &part);
            changed[partNumber] = result && previousVoice != voiceTarget;
        }

        // Firmware F_995A tests PFM_EDIT_ASSIGN after every part iteration,
        // including inactive/nonmatching parts. In Assign mode only part 0
        // contributes to the channel mask.
        if (globals.AssignMode != 0) break;
    }

    result = result && handled && updated.HasValidVoiceBudget();
    if (result)
    {
        for (unsigned partNumber = 0; partNumber < PartCount && result; ++partNumber)
        {
            if (!changed[partNumber]) continue;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber
                    && !ReleaseSlotUnlocked(slot))
                { result = false; break; }
        }
    }
    if (result)
    {
        m_CurrentPerformance = updated;
        for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
        {
            if (!changed[partNumber]) continue;
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
        }
        m_CurrentPerformanceNumber = -1;
        m_bGlobalLFOProgrammed = false;
        ProgramGlobalLFOUnlocked();
    }
    m_Lock.Release();
    return result;
}

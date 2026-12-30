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
#include <string.h>

CTX81ZEngine::CTX81ZEngine(CTX81ZRegisterSink *sink)
: m_Driver{CTX81ZOPZDriver(sink), CTX81ZOPZDriver(0),
           CTX81ZOPZDriver(0), CTX81ZOPZDriver(0)},
  m_nChipCount(1), m_AgeCounter(0), m_CurrentPerformanceNumber(-1),
  m_bGlobalLFOProgrammed(false), m_bEditBufferVoiceValid(false),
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
}

CTX81ZEngine::CTX81ZEngine(CTX81ZRegisterSink *const sinks[ChipCount])
: m_Driver{CTX81ZOPZDriver(sinks[0]), CTX81ZOPZDriver(sinks[1]),
           CTX81ZOPZDriver(sinks[2]), CTX81ZOPZDriver(sinks[3])},
  m_nChipCount(ChipCount), m_AgeCounter(0), m_CurrentPerformanceNumber(-1),
  m_bGlobalLFOProgrammed(false), m_bEditBufferVoiceValid(false),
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
}

bool CTX81ZEngine::LoadVoiceBank(unsigned bankNumber, const CTX81ZSysEx::TVoiceBank &bank)
{
    if (bankNumber >= VoiceBankCount) return false;
    m_Lock.Acquire();
    ClearSlotsUnlocked();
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

bool CTX81ZEngine::SetPerformance(unsigned performanceNumber)
{
    if (performanceNumber >= PerformanceCount) return false;
    m_Lock.Acquire();
    if (!m_PerformanceValid[performanceNumber]) { m_Lock.Release(); return false; }
    ClearSlotsUnlocked();
    m_CurrentPerformance = m_PerformanceBank[performanceNumber];
    m_CurrentPerformanceNumber = static_cast<int>(performanceNumber);
    m_bGlobalLFOProgrammed = false;
    ProgramGlobalLFOUnlocked();
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::LoadPerformanceEdit(const uint8_t *pcedData)
{
    CTX81ZPerformance temp;
    if (pcedData == 0 || !temp.LoadPCED(pcedData)) return false;
    m_Lock.Acquire(); ClearSlotsUnlocked(); m_CurrentPerformance = temp;
    m_CurrentPerformanceNumber = -1; m_bGlobalLFOProgrammed = false;
    ProgramGlobalLFOUnlocked(); m_Lock.Release();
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
{ m_Lock.Acquire(); const bool result = m_EditBufferVoice.LoadVCED(vcedData); if (result) m_bEditBufferVoiceValid = true; m_Lock.Release(); return result; }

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
    if (result) { m_EditBufferVoice = candidate; m_bEditBufferVoiceValid = true; }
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

bool CTX81ZEngine::SetPart(unsigned partNumber, const CTX81ZPerformance::TPart *part)
{
    if (partNumber >= PartCount || part == 0) return false;
    m_Lock.Acquire();
    CTX81ZPerformance updated = m_CurrentPerformance;
    CTX81ZPerformance::TPart previousPart;
    const bool hadPreviousPart = m_CurrentPerformance.GetPart(partNumber, &previousPart);
    const bool result = updated.SetPart(partNumber, part) && updated.HasValidVoiceBudget();
    if (result)
    {
        m_CurrentPerformance = updated;
        if (!hadPreviousPart || previousPart.VoiceNumberMSB != part->VoiceNumberMSB
            || previousPart.VoiceNumber != part->VoiceNumber)
        {
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
            // Match ProgramChangeChannel: a voice change terminates notes
            // programmed with the previous voice. In mono mode this also
            // prevents stale note-stack entries from becoming un-releasable.
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber)
                    ReleaseSlotUnlocked(slot);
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
    if (result)
    {
        if (previous.AssignMode != globals->AssignMode)
            ClearSlotsUnlocked();
        m_CurrentPerformance = updated;
        m_CurrentPerformanceNumber = -1;
    }
    m_Lock.Release();
    return result;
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
    for (unsigned i = 0; i < PartCount; ++i)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(i, &part) || part.MaxNotes == 0) continue;
        const unsigned number = part.VoiceNumberMSB * 128 + part.VoiceNumber;
        CTX81ZVoice voice;
        if (!GetVoiceUnlocked(number, &voice)) continue;
        bool programmed = true;
        for (unsigned chip = 0; chip < m_nChipCount; ++chip)
            programmed = m_Driver[chip].ProgramGlobalLFO(voice) && programmed;
        m_bGlobalLFOProgrammed = programmed;
        return;
    }
}

void CTX81ZEngine::ReleaseSlotUnlocked(unsigned slot, bool startPitchRelease)
{
    if (slot >= m_nChipCount * ChannelsPerChip) return;
    TSlot &state = m_Slots[slot];
    if (!state.Active)
    {
        if (!startPitchRelease) memset(&state, 0, sizeof(state));
        return;
    }
    m_Driver[slot / ChannelsPerChip].KeyOff(slot % ChannelsPerChip);
    state.PortamentoActive = false;
    state.PortamentoOffset = 0;
    if (startPitchRelease && state.PitchEGStage < 3)
    {
        // Keep the slot's pitch state after key-off so PR3 can continue
        // while the YM2414 amplitude envelope is in its release phase.
        state.Active = false;
        state.KeyDown = false;
        state.Sustained = false;
        state.PitchEGRelease = true;
        state.PitchEGStage = 2;
        state.PitchEGElapsedFrames = 0;
        return;
    }
    memset(&state, 0, sizeof(state));
}
void CTX81ZEngine::EndNotesForVoiceUnlocked(unsigned voiceNumber)
{
    for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(partNumber, &part)
            || part.VoiceNumberMSB * 128u + part.VoiceNumber != voiceNumber)
            continue;

        m_PartState[partNumber].HasLastNote = false;
        m_PartState[partNumber].MonoNoteCount = 0;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                && m_Slots[slot].Part == partNumber)
                ReleaseSlotUnlocked(slot);
    }
}

void CTX81ZEngine::ClearSlotsUnlocked()
{
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        ReleaseSlotUnlocked(i);
    for (unsigned part = 0; part < PartCount; ++part)
    {
        m_PartState[part].HasLastNote = false;
        m_PartState[part].MonoNoteCount = 0;
    }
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
        const uint32_t fullRangeMs = 1u
            + (static_cast<uint32_t>(global.PortamentoTime) * global.PortamentoTime * 29999u) / 9801u;
        portamentoDurationMs = (fullRangeMs * (distance > 4608u ? 4608u : distance) + 2304u) / 4608u;
        if (portamentoDurationMs == 0) portamentoDurationMs = 1;
    }

    if (m_Slots[slot].Active) ReleaseSlotUnlocked(static_cast<unsigned>(slot));
    if (!m_bGlobalLFOProgrammed)
    { ProgramGlobalLFOUnlocked(); if (!m_bGlobalLFOProgrammed) return false; }
    part.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
        * m_PartState[partNumber].Volume * m_PartState[partNumber].Expression + 8064u) / 16129u);
    const unsigned channel = static_cast<unsigned>(slot) % ChannelsPerChip;
    CTX81ZOPZDriver &driver = m_Driver[static_cast<unsigned>(slot) / ChannelsPerChip];
    if (!driver.ProgramVoice(channel, voice, part, note, velocity, m_PartState[partNumber].PitchBend)
        || !driver.SetLevel(channel, voice, part, note, velocity,
                            m_PartState[partNumber].Breath, m_PartState[partNumber].Foot)
        || (portamentoStartOffset != 0
            && !driver.SetPitch(channel, voice, part, note, m_PartState[partNumber].PitchBend, portamentoStartOffset))
        || ((m_PartState[partNumber].ModWheel || m_PartState[partNumber].Breath
             || m_PartState[partNumber].Foot || m_PartState[partNumber].Aftertouch)
            && !driver.SetController(channel, voice, m_PartState[partNumber].ModWheel,
                m_PartState[partNumber].Breath, m_PartState[partNumber].Foot,
                m_PartState[partNumber].Aftertouch))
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
        if (slot >= 0) ReleaseSlotUnlocked(static_cast<unsigned>(slot), true);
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

bool CTX81ZEngine::NoteOnUnlocked(unsigned partNumber, uint8_t note, uint8_t velocity)
{
    if (velocity == 0) return NoteOffUnlocked(partNumber, note);
    CTX81ZPerformance::TPart part;
    if (!m_CurrentPerformance.GetPart(partNumber, &part) || part.MaxNotes == 0
        || note < part.LowNote || note > part.HighNote) return false;
    const unsigned voiceNumber = part.VoiceNumberMSB * 128u + part.VoiceNumber;
    CTX81ZVoice voice; CTX81ZVoice::TGlobal global;
    CTX81ZPerformance::TGlobals performanceGlobals;
    if (!GetVoiceUnlocked(voiceNumber, &voice) || !voice.GetGlobalParameters(&global)
        || !m_CurrentPerformance.GetGlobals(&performanceGlobals)) return false;
    const bool monoMode = global.MonoMode || performanceGlobals.AssignMode != 0;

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
    if (m_Slots[slot].Active) ReleaseSlotUnlocked(slot);
    if (!m_bGlobalLFOProgrammed)
    { ProgramGlobalLFOUnlocked(); if (!m_bGlobalLFOProgrammed) return false; }
    part.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
        * m_PartState[partNumber].Volume * m_PartState[partNumber].Expression + 8064u) / 16129u);
    if (!m_Driver[slot / ChannelsPerChip].ProgramVoice(slot % ChannelsPerChip, voice, part, note, velocity, m_PartState[partNumber].PitchBend)
        || !m_Driver[slot / ChannelsPerChip].SetLevel(slot % ChannelsPerChip, voice, part, note, velocity,
            m_PartState[partNumber].Breath, m_PartState[partNumber].Foot)
        || (portamentoStartOffset != 0 && !m_Driver[slot / ChannelsPerChip].SetPitch(slot % ChannelsPerChip, voice, part, note,
            m_PartState[partNumber].PitchBend, portamentoStartOffset))
        || !m_Driver[slot / ChannelsPerChip].KeyOn(slot % ChannelsPerChip)) return false;
    TSlot &state = m_Slots[slot]; memset(&state, 0, sizeof(state));
    state.Active = true; state.KeyDown = true; state.Part = static_cast<uint8_t>(partNumber);
    state.Note = note; state.Velocity = velocity; state.VoiceNumber = static_cast<uint8_t>(voiceNumber);
    state.Age = ++m_AgeCounter; state.PitchEGCurrentLevel = 50;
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
        TMonoNote &entry = state.MonoNotes[found];
        if (global.SustainEnable && state.Sustain)
        { entry.KeyDown = false; entry.Sustained = true; }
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
        if (activeSlot >= 0 && m_Slots[activeSlot].MonoNoteAge == oldestAge)
            return RestoreMonoNoteUnlocked(partNumber);
        return true;
    }

    int slot = -1; uint32_t oldest = 0xffffffff;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].KeyDown && m_Slots[i].Part == partNumber
            && m_Slots[i].Note == note && m_Slots[i].Age < oldest)
        { oldest = m_Slots[i].Age; slot = static_cast<int>(i); }
    if (slot < 0) return false;
    const bool sustainSupported = GetVoiceUnlocked(m_Slots[slot].VoiceNumber, &voice)
        && voice.GetGlobalParameters(&global) && global.SustainEnable;
    if (sustainSupported && m_PartState[partNumber].Sustain)
    { m_Slots[slot].KeyDown = false; m_Slots[slot].Sustained = true; }
    else ReleaseSlotUnlocked(slot, true);
    return true;
}

bool CTX81ZEngine::SetSustain(unsigned part, bool enabled)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = SetSustainUnlocked(part,enabled); m_Lock.Release(); return r; }
bool CTX81ZEngine::SetSustainUnlocked(unsigned part, bool enabled)
{
    m_PartState[part].Sustain = enabled;
    if (!enabled)
    {
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].Part == part && m_Slots[i].Sustained)
                ReleaseSlotUnlocked(i, true);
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
        if (mono) RestoreMonoNoteUnlocked(part);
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
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].Part == part)
            ReleaseSlotUnlocked(i, true);
    m_PartState[part].HasLastNote = false;
    m_PartState[part].MonoNoteCount = 0;
    return true;
}
bool CTX81ZEngine::AllSoundOffUnlocked(unsigned part)
{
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
    case 11: m_PartState[part].Expression = value; break;
    case 64: result = SetSustainUnlocked(part, value >= 64); break;
    case 65: m_PartState[part].PortamentoSwitchReceived = true; m_PartState[part].PortamentoSwitch = value >= 64; break;
    case 120: result = AllSoundOffUnlocked(part); break;
    case 123: result = AllNotesOffUnlocked(part); break;
    default: break;
    }
    m_Lock.Release(); return result;
}

static int16_t PitchLevelToOffset(uint8_t level)
{
    // DeicsOnze models DX11 PL=0..100 as a pitch ratio of 1/8..8,
    // i.e. a six-octave span around PL=50. Convert that logarithmic
    // ratio to YM2414 semitone units (128 units per semitone).
    if (level > 99) level = 99;
    return static_cast<int16_t>(
        (static_cast<int>(level) - 50) * 4608 / 50);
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
                const uint32_t durationMs = 50u
                    + ((99u - rate) * (99u - rate) * 3000u) / 9801u;
                uint32_t duration = (durationMs * sampleRate) / 1000u;
                if (duration == 0) duration = 1;
                if (state.PitchEGElapsedFrames >= duration)
                    state.PitchEGElapsedFrames = duration;

                const uint32_t stageRemaining = duration - state.PitchEGElapsedFrames;
                if (remainingFrames >= stageRemaining)
                {
                    state.PitchEGElapsedFrames = 0;
                    state.PitchEGCurrentLevel = target;
                    state.PitchEGOffset = PitchLevelToOffset(target);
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
                    state.PitchEGOffset = PitchLevelToOffset(static_cast<uint8_t>(level));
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
        case 7: m_PartState[p].Volume = value; break;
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
            if (effectiveController == 1 || effectiveController == 2
                || effectiveController == 4 || effectiveController == 0xd0)
                result = m_Driver[slot / ChannelsPerChip].SetController(slot % ChannelsPerChip, voice,
                    m_PartState[p].ModWheel, m_PartState[p].Breath, m_PartState[p].Foot,
                    m_PartState[p].Aftertouch) && result;
            if (effectiveController == 2 || effectiveController == 4
                || effectiveController == 7 || effectiveController == 11)
            {
                CTX81ZPerformance::TPart activePart = part;
                activePart.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
                    * m_PartState[p].Volume * m_PartState[p].Expression + 8064u) / 16129u);
                result = m_Driver[slot / ChannelsPerChip].SetLevel(slot % ChannelsPerChip, voice,
                    activePart, m_Slots[slot].Note, m_Slots[slot].Velocity,
                    m_PartState[p].Breath, m_PartState[p].Foot, true) && result;
            }
        }
    }
    m_Lock.Release();
    return handled && result;
}

bool CTX81ZEngine::ProgramChangeChannel(uint8_t channel, uint8_t program, unsigned bankOffset)
{
    if (channel > 15 || program > 31 || bankOffset >= VoiceBankCount) return false;
    m_Lock.Acquire(); bool handled = false, result = true;
    for (unsigned p = 0; p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (m_CurrentPerformance.GetPart(p, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16))
        {
            handled = true;
            const unsigned selectedBank = (m_PartState[p].Bank + bankOffset) % VoiceBankCount;
            const unsigned voice = selectedBank * VoicesPerBank + program;
            part.VoiceNumberMSB = static_cast<uint8_t>(voice / 128);
            part.VoiceNumber = static_cast<uint8_t>(voice % 128);
            result = m_CurrentPerformance.SetPart(p, &part) && result;
            m_PartState[p].HasLastNote = false;
            m_PartState[p].MonoNoteCount = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == p) ReleaseSlotUnlocked(slot);
        }
    }
    m_bGlobalLFOProgrammed = false;
    m_Lock.Release(); return handled && result;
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
    if (result)
    {
        m_CurrentPerformance = updated;
        if (previousVoice != voiceTarget)
        {
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber)
                    ReleaseSlotUnlocked(slot);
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
    const bool result = GetVoiceUnlocked(voiceTarget, &selectedVoice);
    if (result)
    {
        // Firmware F_B784 selects the global voice edit buffer. It does not
        // modify any PCED performance-part voice targets.
        m_EditBufferVoice = selectedVoice;
        m_bEditBufferVoiceValid = true;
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
        m_CurrentPerformance = updated;
        for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
        {
            if (!changed[partNumber]) continue;
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber)
                    ReleaseSlotUnlocked(slot);
        }
        m_CurrentPerformanceNumber = -1;
        m_bGlobalLFOProgrammed = false;
        ProgramGlobalLFOUnlocked();
    }
    m_Lock.Release();
    return result;
}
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

bool CTX81ZEngine::SetPerformance(unsigned performanceNumber)
{
    if (performanceNumber >= PerformanceCount) return false;
    m_Lock.Acquire();
    if (!m_PerformanceValid[performanceNumber]) { m_Lock.Release(); return false; }
    ClearSlotsUnlocked();
    m_CurrentPerformance = m_PerformanceBank[performanceNumber];
    m_CurrentPerformanceNumber = static_cast<int>(performanceNumber);
    m_bGlobalLFOProgrammed = false;
    ProgramGlobalLFOUnlocked();
    m_Lock.Release();
    return true;
}

bool CTX81ZEngine::LoadPerformanceEdit(const uint8_t *pcedData)
{
    CTX81ZPerformance temp;
    if (pcedData == 0 || !temp.LoadPCED(pcedData)) return false;
    m_Lock.Acquire(); ClearSlotsUnlocked(); m_CurrentPerformance = temp;
    m_CurrentPerformanceNumber = -1; m_bGlobalLFOProgrammed = false;
    ProgramGlobalLFOUnlocked(); m_Lock.Release();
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
{ m_Lock.Acquire(); const bool result = m_EditBufferVoice.LoadVCED(vcedData); if (result) m_bEditBufferVoiceValid = true; m_Lock.Release(); return result; }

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
    if (result) { m_EditBufferVoice = candidate; m_bEditBufferVoiceValid = true; }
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

bool CTX81ZEngine::SetPart(unsigned partNumber, const CTX81ZPerformance::TPart *part)
{
    if (partNumber >= PartCount || part == 0) return false;
    m_Lock.Acquire();
    CTX81ZPerformance updated = m_CurrentPerformance;
    CTX81ZPerformance::TPart previousPart;
    const bool hadPreviousPart = m_CurrentPerformance.GetPart(partNumber, &previousPart);
    const bool result = updated.SetPart(partNumber, part) && updated.HasValidVoiceBudget();
    if (result)
    {
        m_CurrentPerformance = updated;
        if (!hadPreviousPart || previousPart.VoiceNumberMSB != part->VoiceNumberMSB
            || previousPart.VoiceNumber != part->VoiceNumber)
        {
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
            // Match ProgramChangeChannel: a voice change terminates notes
            // programmed with the previous voice. In mono mode this also
            // prevents stale note-stack entries from becoming un-releasable.
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber)
                    ReleaseSlotUnlocked(slot);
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
    if (result)
    {
        if (previous.AssignMode != globals->AssignMode)
            ClearSlotsUnlocked();
        m_CurrentPerformance = updated;
        m_CurrentPerformanceNumber = -1;
    }
    m_Lock.Release();
    return result;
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
    for (unsigned i = 0; i < PartCount; ++i)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(i, &part) || part.MaxNotes == 0) continue;
        const unsigned number = part.VoiceNumberMSB * 128 + part.VoiceNumber;
        CTX81ZVoice voice;
        if (!GetVoiceUnlocked(number, &voice)) continue;
        bool programmed = true;
        for (unsigned chip = 0; chip < m_nChipCount; ++chip)
            programmed = m_Driver[chip].ProgramGlobalLFO(voice) && programmed;
        m_bGlobalLFOProgrammed = programmed;
        return;
    }
}

void CTX81ZEngine::ReleaseSlotUnlocked(unsigned slot, bool startPitchRelease)
{
    if (slot >= m_nChipCount * ChannelsPerChip) return;
    TSlot &state = m_Slots[slot];
    if (!state.Active)
    {
        if (!startPitchRelease) memset(&state, 0, sizeof(state));
        return;
    }
    m_Driver[slot / ChannelsPerChip].KeyOff(slot % ChannelsPerChip);
    state.PortamentoActive = false;
    state.PortamentoOffset = 0;
    if (startPitchRelease && state.PitchEGStage < 3)
    {
        // Keep the slot's pitch state after key-off so PR3 can continue
        // while the YM2414 amplitude envelope is in its release phase.
        state.Active = false;
        state.KeyDown = false;
        state.Sustained = false;
        state.PitchEGRelease = true;
        state.PitchEGStage = 2;
        state.PitchEGElapsedFrames = 0;
        return;
    }
    memset(&state, 0, sizeof(state));
}
void CTX81ZEngine::EndNotesForVoiceUnlocked(unsigned voiceNumber)
{
    for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        if (!m_CurrentPerformance.GetPart(partNumber, &part)
            || part.VoiceNumberMSB * 128u + part.VoiceNumber != voiceNumber)
            continue;

        m_PartState[partNumber].HasLastNote = false;
        m_PartState[partNumber].MonoNoteCount = 0;
        for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
            if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                && m_Slots[slot].Part == partNumber)
                ReleaseSlotUnlocked(slot);
    }
}

void CTX81ZEngine::ClearSlotsUnlocked()
{
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        ReleaseSlotUnlocked(i);
    for (unsigned part = 0; part < PartCount; ++part)
    {
        m_PartState[part].HasLastNote = false;
        m_PartState[part].MonoNoteCount = 0;
    }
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
        const uint32_t fullRangeMs = 1u
            + (static_cast<uint32_t>(global.PortamentoTime) * global.PortamentoTime * 29999u) / 9801u;
        portamentoDurationMs = (fullRangeMs * (distance > 4608u ? 4608u : distance) + 2304u) / 4608u;
        if (portamentoDurationMs == 0) portamentoDurationMs = 1;
    }

    if (m_Slots[slot].Active) ReleaseSlotUnlocked(static_cast<unsigned>(slot));
    if (!m_bGlobalLFOProgrammed)
    { ProgramGlobalLFOUnlocked(); if (!m_bGlobalLFOProgrammed) return false; }
    part.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
        * m_PartState[partNumber].Volume * m_PartState[partNumber].Expression + 8064u) / 16129u);
    const unsigned channel = static_cast<unsigned>(slot) % ChannelsPerChip;
    CTX81ZOPZDriver &driver = m_Driver[static_cast<unsigned>(slot) / ChannelsPerChip];
    if (!driver.ProgramVoice(channel, voice, part, note, velocity, m_PartState[partNumber].PitchBend)
        || !driver.SetLevel(channel, voice, part, note, velocity,
                            m_PartState[partNumber].Breath, m_PartState[partNumber].Foot)
        || (portamentoStartOffset != 0
            && !driver.SetPitch(channel, voice, part, note, m_PartState[partNumber].PitchBend, portamentoStartOffset))
        || ((m_PartState[partNumber].ModWheel || m_PartState[partNumber].Breath
             || m_PartState[partNumber].Foot || m_PartState[partNumber].Aftertouch)
            && !driver.SetController(channel, voice, m_PartState[partNumber].ModWheel,
                m_PartState[partNumber].Breath, m_PartState[partNumber].Foot,
                m_PartState[partNumber].Aftertouch))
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
        if (slot >= 0) ReleaseSlotUnlocked(static_cast<unsigned>(slot), true);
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

bool CTX81ZEngine::NoteOnUnlocked(unsigned partNumber, uint8_t note, uint8_t velocity)
{
    if (velocity == 0) return NoteOffUnlocked(partNumber, note);
    CTX81ZPerformance::TPart part;
    if (!m_CurrentPerformance.GetPart(partNumber, &part) || part.MaxNotes == 0
        || note < part.LowNote || note > part.HighNote) return false;
    const unsigned voiceNumber = part.VoiceNumberMSB * 128u + part.VoiceNumber;
    CTX81ZVoice voice; CTX81ZVoice::TGlobal global;
    CTX81ZPerformance::TGlobals performanceGlobals;
    if (!GetVoiceUnlocked(voiceNumber, &voice) || !voice.GetGlobalParameters(&global)
        || !m_CurrentPerformance.GetGlobals(&performanceGlobals)) return false;
    const bool monoMode = global.MonoMode || performanceGlobals.AssignMode != 0;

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
    if (m_Slots[slot].Active) ReleaseSlotUnlocked(slot);
    if (!m_bGlobalLFOProgrammed)
    { ProgramGlobalLFOUnlocked(); if (!m_bGlobalLFOProgrammed) return false; }
    part.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
        * m_PartState[partNumber].Volume * m_PartState[partNumber].Expression + 8064u) / 16129u);
    if (!m_Driver[slot / ChannelsPerChip].ProgramVoice(slot % ChannelsPerChip, voice, part, note, velocity, m_PartState[partNumber].PitchBend)
        || !m_Driver[slot / ChannelsPerChip].SetLevel(slot % ChannelsPerChip, voice, part, note, velocity,
            m_PartState[partNumber].Breath, m_PartState[partNumber].Foot)
        || (portamentoStartOffset != 0 && !m_Driver[slot / ChannelsPerChip].SetPitch(slot % ChannelsPerChip, voice, part, note,
            m_PartState[partNumber].PitchBend, portamentoStartOffset))
        || !m_Driver[slot / ChannelsPerChip].KeyOn(slot % ChannelsPerChip)) return false;
    TSlot &state = m_Slots[slot]; memset(&state, 0, sizeof(state));
    state.Active = true; state.KeyDown = true; state.Part = static_cast<uint8_t>(partNumber);
    state.Note = note; state.Velocity = velocity; state.VoiceNumber = static_cast<uint8_t>(voiceNumber);
    state.Age = ++m_AgeCounter; state.PitchEGCurrentLevel = 50;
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
        TMonoNote &entry = state.MonoNotes[found];
        if (global.SustainEnable && state.Sustain)
        { entry.KeyDown = false; entry.Sustained = true; }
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
        if (activeSlot >= 0 && m_Slots[activeSlot].MonoNoteAge == oldestAge)
            return RestoreMonoNoteUnlocked(partNumber);
        return true;
    }

    int slot = -1; uint32_t oldest = 0xffffffff;
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].KeyDown && m_Slots[i].Part == partNumber
            && m_Slots[i].Note == note && m_Slots[i].Age < oldest)
        { oldest = m_Slots[i].Age; slot = static_cast<int>(i); }
    if (slot < 0) return false;
    const bool sustainSupported = GetVoiceUnlocked(m_Slots[slot].VoiceNumber, &voice)
        && voice.GetGlobalParameters(&global) && global.SustainEnable;
    if (sustainSupported && m_PartState[partNumber].Sustain)
    { m_Slots[slot].KeyDown = false; m_Slots[slot].Sustained = true; }
    else ReleaseSlotUnlocked(slot, true);
    return true;
}

bool CTX81ZEngine::SetSustain(unsigned part, bool enabled)
{ if (part >= PartCount) return false; m_Lock.Acquire(); bool r = SetSustainUnlocked(part,enabled); m_Lock.Release(); return r; }
bool CTX81ZEngine::SetSustainUnlocked(unsigned part, bool enabled)
{
    m_PartState[part].Sustain = enabled;
    if (!enabled)
    {
        for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
            if (m_Slots[i].Active && m_Slots[i].Part == part && m_Slots[i].Sustained)
                ReleaseSlotUnlocked(i, true);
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
        if (mono) RestoreMonoNoteUnlocked(part);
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
    for (unsigned i = 0; i < m_nChipCount * ChannelsPerChip; ++i)
        if (m_Slots[i].Active && m_Slots[i].Part == part)
            ReleaseSlotUnlocked(i, true);
    m_PartState[part].HasLastNote = false;
    m_PartState[part].MonoNoteCount = 0;
    return true;
}
bool CTX81ZEngine::AllSoundOffUnlocked(unsigned part)
{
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
    case 11: m_PartState[part].Expression = value; break;
    case 64: result = SetSustainUnlocked(part, value >= 64); break;
    case 65: m_PartState[part].PortamentoSwitchReceived = true; m_PartState[part].PortamentoSwitch = value >= 64; break;
    case 120: result = AllSoundOffUnlocked(part); break;
    case 123: result = AllNotesOffUnlocked(part); break;
    default: break;
    }
    m_Lock.Release(); return result;
}

static int16_t PitchLevelToOffset(uint8_t level)
{
    // DeicsOnze models DX11 PL=0..100 as a pitch ratio of 1/8..8,
    // i.e. a six-octave span around PL=50. Convert that logarithmic
    // ratio to YM2414 semitone units (128 units per semitone).
    if (level > 99) level = 99;
    return static_cast<int16_t>(
        (static_cast<int>(level) - 50) * 4608 / 50);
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
                const uint32_t durationMs = 50u
                    + ((99u - rate) * (99u - rate) * 3000u) / 9801u;
                uint32_t duration = (durationMs * sampleRate) / 1000u;
                if (duration == 0) duration = 1;
                if (state.PitchEGElapsedFrames >= duration)
                    state.PitchEGElapsedFrames = duration;

                const uint32_t stageRemaining = duration - state.PitchEGElapsedFrames;
                if (remainingFrames >= stageRemaining)
                {
                    state.PitchEGElapsedFrames = 0;
                    state.PitchEGCurrentLevel = target;
                    state.PitchEGOffset = PitchLevelToOffset(target);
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
                    state.PitchEGOffset = PitchLevelToOffset(static_cast<uint8_t>(level));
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
        case 7: m_PartState[p].Volume = value; break;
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
            if (effectiveController == 1 || effectiveController == 2
                || effectiveController == 4 || effectiveController == 0xd0)
                result = m_Driver[slot / ChannelsPerChip].SetController(slot % ChannelsPerChip, voice,
                    m_PartState[p].ModWheel, m_PartState[p].Breath, m_PartState[p].Foot,
                    m_PartState[p].Aftertouch) && result;
            if (effectiveController == 2 || effectiveController == 4
                || effectiveController == 7 || effectiveController == 11)
            {
                CTX81ZPerformance::TPart activePart = part;
                activePart.Volume = static_cast<uint8_t>((static_cast<unsigned>(part.Volume)
                    * m_PartState[p].Volume * m_PartState[p].Expression + 8064u) / 16129u);
                result = m_Driver[slot / ChannelsPerChip].SetLevel(slot % ChannelsPerChip, voice,
                    activePart, m_Slots[slot].Note, m_Slots[slot].Velocity,
                    m_PartState[p].Breath, m_PartState[p].Foot, true) && result;
            }
        }
    }
    m_Lock.Release();
    return handled && result;
}

bool CTX81ZEngine::ProgramChangeChannel(uint8_t channel, uint8_t program, unsigned bankOffset)
{
    if (channel > 15 || program > 31 || bankOffset >= VoiceBankCount) return false;
    m_Lock.Acquire(); bool handled = false, result = true;
    for (unsigned p = 0; p < PartCount; ++p)
    {
        CTX81ZPerformance::TPart part;
        if (m_CurrentPerformance.GetPart(p, &part) && part.MaxNotes != 0
            && (part.ReceiveChannel == channel || part.ReceiveChannel == 16))
        {
            handled = true;
            const unsigned selectedBank = (m_PartState[p].Bank + bankOffset) % VoiceBankCount;
            const unsigned voice = selectedBank * VoicesPerBank + program;
            part.VoiceNumberMSB = static_cast<uint8_t>(voice / 128);
            part.VoiceNumber = static_cast<uint8_t>(voice % 128);
            result = m_CurrentPerformance.SetPart(p, &part) && result;
            m_PartState[p].HasLastNote = false;
            m_PartState[p].MonoNoteCount = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == p) ReleaseSlotUnlocked(slot);
        }
    }
    m_bGlobalLFOProgrammed = false;
    m_Lock.Release(); return handled && result;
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
    if (result)
    {
        m_CurrentPerformance = updated;
        if (previousVoice != voiceTarget)
        {
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber)
                    ReleaseSlotUnlocked(slot);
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
    const bool result = GetVoiceUnlocked(voiceTarget, &selectedVoice);
    if (result)
    {
        // Firmware F_B784 selects the global voice edit buffer. It does not
        // modify any PCED performance-part voice targets.
        m_EditBufferVoice = selectedVoice;
        m_bEditBufferVoiceValid = true;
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
        m_CurrentPerformance = updated;
        for (unsigned partNumber = 0; partNumber < PartCount; ++partNumber)
        {
            if (!changed[partNumber]) continue;
            m_PartState[partNumber].HasLastNote = false;
            m_PartState[partNumber].MonoNoteCount = 0;
            for (unsigned slot = 0; slot < m_nChipCount * ChannelsPerChip; ++slot)
                if ((m_Slots[slot].Active || m_Slots[slot].PitchEGRelease)
                    && m_Slots[slot].Part == partNumber)
                    ReleaseSlotUnlocked(slot);
        }
        m_CurrentPerformanceNumber = -1;
        m_bGlobalLFOProgrammed = false;
        ProgramGlobalLFOUnlocked();
    }
    m_Lock.Release();
    return result;
}

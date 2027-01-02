//
// tx81zengine.h
//
// Eight-part TX81Z performance/voice allocator. Audio generation is supplied
// by the selected YM2414 register-sink backend.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zengine_h
#define _tx81zengine_h

#include <stdint.h>
#include <circle/spinlock.h>
#include "tx81zregister.h"
#include "tx81zopzdriver.h"
#include "tx81zsysex.h"
#include "tx81zperformance.h"
#include "tx81zsustain.h"
#include "tx81zalloccontext.h"
#include "tx81zperformanceeffects.h"
#include "tx81zdelayvoicesnapshot.h"
#include "tx81ztuning.h"

class CTX81ZEngine
{
public:
    static const unsigned PartCount = 8;
    static const unsigned LiveInstrumentCount = 8;
    static const unsigned VoiceBankCount = 5;
    static const unsigned VoicesPerBank = 32;
    static const unsigned ChipCount = 4;
    static const unsigned ChannelsPerChip = 8;
    static const unsigned SlotCount = ChipCount * ChannelsPerChip;
    static const unsigned PerformanceCount = 32;

    enum EPerformanceEffectType { PerformanceEffectOff = 0, PerformanceEffectDelay = 1, PerformanceEffectPan = 2, PerformanceEffectChord = 3 };
    struct TSelectedEffect
    {
        EPerformanceEffectType Type;
        unsigned Memory; // 0..3, corresponding to EFG1..EFG4
        bool MemoryLoaded;
        CTX81ZSysEx::TEffectMemoryBank::TMemory Parameters;
    };
    enum ESustainNotePriority { PhysicalKeysOnly = 0, IncludeSustainedNotes = 1 };
    enum EFingeredPortamentoUses { FingeredPhysicalKeysOnly = 0, FingeredSoundingNotes = 1 };
    enum EControllerChangeMode { ControllerChangeOff = 0, ControllerChangeNormal = 1, ControllerChangeGlobal = 2 };
    bool SetControllerChangeMode(EControllerChangeMode mode, uint8_t globalChannel = 0);
    bool SetPitchBendMode(EControllerChangeMode mode, uint8_t globalChannel = 0);
    bool SetAftertouchToBreath(bool enabled);
    bool SetNoteSwitch(uint8_t mode);
    // Global transient editor state: one four-operator OP_ENABLE array,
    // shared by the firmware voice path and deliberately not stored in VCED.
    bool GetOperatorEnableMask(uint8_t *mask) const;
    bool SetOperatorEnableMask(uint8_t mask);
    bool SetOperatorEnabled(unsigned operatorNumber, bool enabled);
    bool ApplySystemSetup(const CTX81ZSysEx::TSystemSetup &setup);
    bool SetSustainNotePriority(ESustainNotePriority priority);
    bool SetFingeredPortamentoUses(EFingeredPortamentoUses policy);
    bool SetTuningParameters(const TTX81ZTuningParameters &parameters);

    explicit CTX81ZEngine(CTX81ZRegisterSink *sink);
    explicit CTX81ZEngine(CTX81ZRegisterSink *const sinks[ChipCount]);
    bool LoadVoiceBank(unsigned bankNumber, const CTX81ZSysEx::TVoiceBank &bank);
    bool LoadPerformanceBank(const CTX81ZSysEx::TPerformanceBank &bank);
    // Retain one of the four native DX11 EFG performance-effect memories.
    bool LoadEffectGroup(unsigned group, const uint8_t *message, size_t length);
    bool SetEffectParameter(unsigned group, unsigned parameter, uint8_t value);
    bool GetEffectMemory(unsigned group, CTX81ZSysEx::TEffectMemoryBank::TMemory *memory) const;
    bool IsEffectMemoryLoaded(unsigned group) const;
    // Resolve the active PCED EFSEL value (0=off, 1..12=Delay/Pan/Chord across EFG1..4).
    bool GetSelectedEffect(TSelectedEffect *effect) const;
    bool SetPerformance(unsigned performanceNumber);
    bool LoadPerformanceEdit(const uint8_t *pcedData);
    bool ExportPerformanceEdit(uint8_t *pcedData) const;
    bool LoadVoiceEdit(const uint8_t *vcedData);
    // Atomically apply a VCED group and Yamaha's optional supplementary-group resets.
    bool LoadVoiceEditWithReset(const uint8_t *vcedData, bool resetACED, bool resetACED2);
    bool LoadAdditionalVoiceEdit(const uint8_t *acedData);
    bool LoadAdditionalVoiceEditWithReset(const uint8_t *acedData, bool resetACED2);
    bool LoadAdditionalVoiceEdit2(const uint8_t *aced2Data);
    bool LoadAdditionalVoiceEdit3(const uint8_t *aced3Data);
    bool ExportVoiceEdit(uint8_t *vcedData) const;
    bool ExportVoiceForPart(unsigned partNumber, uint8_t *vcedData) const;
    // Firmware's eight live VCED instrument records are separate from Performance parts.
    bool SetLiveInstrumentVoice(unsigned instrumentNumber, const CTX81ZVoice &voice);
    // Copy one initialized live voice object into another live slot (firmware F_B90E analogue).
    bool CloneLiveInstrumentVoice(unsigned sourceInstrument, unsigned destinationInstrument);
    bool GetLiveInstrumentVoice(unsigned instrumentNumber, CTX81ZVoice *voice) const;
    // Apply CC64 to a firmware-selected live-instrument mask. Returns instruments
    // whose sustain state transitioned up; slot release remains a separate step.
    bool ApplyLiveInstrumentSustain(uint8_t instrumentMask, uint8_t value, uint8_t *pedalUpMask);
    bool GetLiveInstrumentSustain(unsigned instrumentNumber, bool *requested, bool *applied) const;
    // Select firmware CC64 release path using caller-supplied operating context
    // and the selected live voice Mono Mode parameter.
    bool GetLiveInstrumentSustainPath(unsigned instrumentNumber, bool performanceContext,
                                      bool assignMode, CTX81ZAllocatorContext::EPath *path) const;
    // Mirrors firmware LOAD_INSTRUMENTS: refresh all eight slots from current PCED targets.
    bool RefreshLiveInstrumentVoicesFromPerformance();
    // Atomically reload live voices, derive firmware slot ownership and build the
    // performance-mode M7913 register snapshot. No OPZ bus writes are performed.
    bool RefreshPerformanceOPZRegisterData(uint8_t registerValues[8], uint8_t *validMask);
    // Build a coherent firmware Delay voice-table snapshot from the current
    // PCED and voice bank. This is data preparation only; no live audio path
    // or OPZ bus state is changed.
    bool BuildPerformanceDelayVoiceSnapshot(
        bool performanceEditMode,
        const CTX81ZDelayVoiceSnapshot::TState *previous,
        CTX81ZDelayVoiceSnapshot::TState *result) const;
    // Build one chip-local eight-channel snapshot from the actual shared
    // allocator. Inactive channels remain unallocated; voice identity follows
    // the voice captured by each active channel, not the current PCED target.
    bool BuildChipDelayVoiceSnapshot(
        unsigned chipNumber, bool performanceEditMode,
        const CTX81ZDelayVoiceSnapshot::TState *previous,
        CTX81ZDelayVoiceSnapshot::TState *result) const;
    // Single-mode counterpart. twoInstrumentEditor is the firmware UI-state
    // predicate (M7774 == 0x1A && M7788 != 0), supplied by the caller.
    bool RefreshSingleModeOPZRegisterData(bool twoInstrumentEditor,
                                           uint8_t registerValues[8], uint8_t *validMask);
    // Execute the F_9B02 shared-LFO register writes for a completed
    // single-mode instrument preparation. The caller supplies the firmware
    // UI predicate; this does not run on note-on/off.
    bool ProgramSingleModeFirmwareLFOOverrides(bool twoInstrumentEditor);
    bool ExportAdditionalVoiceEdit(uint8_t *acedData) const;
    bool ExportAdditionalVoiceEdit2(uint8_t *aced2Data) const;
    bool ExportAdditionalVoiceEdit3(uint8_t *aced3Data) const;
    bool StoreEditBufferVoice(unsigned bankNumber, unsigned voiceNumber);
    bool GetVoiceName(unsigned voiceNumber, char name[11]) const;
    bool GetVoiceNameForPart(unsigned partNumber, char name[11]) const;
    bool SetVoiceNameForPart(unsigned partNumber, const char *name);
    bool GetVoiceOperatorParameter(unsigned partNumber,unsigned op,unsigned parameter,uint8_t *value) const;
    bool SetVoiceOperatorParameter(unsigned partNumber,unsigned op,unsigned parameter,uint8_t value);
    bool GetVoiceGlobalParameter(unsigned partNumber,unsigned parameter,uint8_t *value) const;
    bool SetVoiceGlobalParameter(unsigned partNumber,unsigned parameter,uint8_t value);
    bool GetPerformanceName(char name[11]) const;
    bool GetPart(unsigned partNumber, CTX81ZPerformance::TPart *part) const;
    // Return the firmware INST_VOLUME byte used by native Delay refreshes.
    // This is PCED-scaled until overridden by a received MIDI CC7.
    bool GetFirmwareInstrumentVolume(unsigned partNumber, uint8_t *value) const;
    // Atomically snapshot all eight effective firmware INST_VOLUME bytes for
    // construction of a coherent native Delay global-controller input.
    bool GetFirmwareInstrumentVolumes(uint8_t values[PartCount]) const;
    bool SetPart(unsigned partNumber, const CTX81ZPerformance::TPart *part);
    bool GetGlobals(CTX81ZPerformance::TGlobals *globals) const;
    bool SetGlobals(const CTX81ZPerformance::TGlobals *globals);
    bool NoteOn(unsigned partNumber, uint8_t note, uint8_t velocity);
    bool NoteOnChannel(uint8_t midiChannel, uint8_t note, uint8_t velocity);
    bool NoteOffChannel(uint8_t midiChannel, uint8_t note);
    bool PitchBendChannel(uint8_t midiChannel, int16_t value);
    bool ControllerChannel(uint8_t midiChannel, uint8_t controller, uint8_t value);
    bool ProgramChangeChannel(uint8_t midiChannel, uint8_t program, unsigned bankOffset = 0);
    // Select one absolute TX81Z flat voice target (0..159) for a specific part.
    bool ProgramChangeVoiceTarget(unsigned partNumber, unsigned voiceTarget);
    // Load one absolute target into the global VCED edit buffer (Common mode).
    // Does not rewrite any of the eight performance part assignments.
    bool ProgramChangeCommonVoiceTarget(unsigned voiceTarget);
    // Apply a table-mapped voice target to the Performance-mode channel mask.
    // PFM_EDIT_ASSIGN limits the mask scan to the first part, matching firmware.
    bool ProgramChangeIndividualChannel(uint8_t midiChannel, unsigned voiceTarget);
    bool NoteOff(unsigned partNumber, uint8_t note);
    bool SetSustain(unsigned partNumber, bool enabled);
    bool PitchBend(unsigned partNumber, int16_t value);
    bool AllNotesOff(unsigned partNumber);
    bool SetController(unsigned partNumber, uint8_t controller, uint8_t value);
    unsigned GetActiveVoiceCount() const;
    unsigned GetActiveChipCount() const;
    // Advance software PEG state from the audio-generation path.
    void AdvancePitchEnvelope(uint32_t frames, uint32_t sampleRate);
private:
    static const unsigned MonoNoteStackSize = 5;
    struct TMonoNote { uint8_t Note, Velocity; bool KeyDown, Sustained; uint32_t Age; };
    struct TPartState { bool Sustain, HasLastNote, PortamentoSwitchReceived, PortamentoSwitch; uint8_t LastNote; int16_t PitchBend; uint8_t ModWheel, Breath, Foot, Aftertouch, Expression, Volume, Bank; uint8_t MonoNoteCount; TMonoNote MonoNotes[MonoNoteStackSize]; };
    struct TSlot { bool Active, KeyDown, Sustained, PitchEGRelease, PortamentoActive, DelayGenerated; uint8_t Part, Note, Velocity, VoiceNumber, SourceNote; uint32_t Age, ChordGroupAge, MonoNoteAge, PitchEGElapsedFrames, PortamentoElapsedFrames, PortamentoDurationFrames, PortamentoDurationMs; uint8_t PitchEGStage, PitchEGCurrentLevel; int16_t PitchEGOffset, PortamentoStartOffset, PortamentoOffset; };
    bool NoteOnUnlocked(unsigned partNumber, uint8_t note, uint8_t velocity,
                        bool chordGenerated = false, uint8_t sourceNote = 0,
                        uint32_t chordGroupAge = 0, bool delayGenerated = false);
    bool StartMonoNoteUnlocked(unsigned partNumber, uint8_t note, uint8_t velocity, int slot, uint32_t noteAge);
    bool RestoreMonoNoteUnlocked(unsigned partNumber);
    bool NoteOffUnlocked(unsigned partNumber, uint8_t note);
    bool SetSustainUnlocked(unsigned partNumber, bool enabled);
    bool PitchBendUnlocked(unsigned partNumber, int16_t value);
    bool AllNotesOffUnlocked(unsigned partNumber);
    bool AllSoundOffUnlocked(unsigned partNumber);
    bool ClearSlotsUnlocked();
    void ResetSlotOwnershipUnlocked();
    bool KeyOffAllChannelsForEffectChangeUnlocked();
    void EndNotesForVoiceUnlocked(unsigned voiceNumber);
    bool ReleaseSlotUnlocked(unsigned slotNumber, bool startPitchRelease = false);
    bool GetVoiceUnlocked(unsigned voiceNumber, CTX81ZVoice *voice) const;
    bool InitializeFirmwareInstrumentVolumesUnlocked();
    void BuildOperatorEnableAttenuationUnlocked(uint8_t attenuation[4]) const;
    bool RefreshActiveVoiceLevelsUnlocked();
    bool RefreshFirmwareOPZRegisterDataUnlocked(bool performanceMode,
                                                       bool twoInstrumentEditor,
                                                       uint8_t registerValues[8],
                                                       uint8_t *validMask);
    void ProgramGlobalLFOUnlocked();
    bool UpdateGlobalLFOControllerDepthsUnlocked();
    unsigned GetDelayInstrumentUnlocked() const;
    void ProcessPerformanceDelayUnlocked(uint32_t frames, uint32_t sampleRate);
    CTX81ZOPZDriver m_Driver[ChipCount];
    unsigned m_nChipCount;
    CSpinLock m_Lock;
    CTX81ZVoice m_Voices[VoiceBankCount][VoicesPerBank];
    bool m_VoiceValid[VoiceBankCount][VoicesPerBank];
    CTX81ZPerformance m_PerformanceBank[PerformanceCount];
    bool m_PerformanceValid[PerformanceCount];
    CTX81ZPerformance m_CurrentPerformance;
    CTX81ZSysEx::TEffectMemoryBank m_EffectMemoryBank;
    CTX81ZInstrumentVolumeState m_InstrumentVolumeState;
    CTX81ZVoice m_EditBufferVoice;
    CTX81ZVoice m_LiveInstrumentVoice[LiveInstrumentCount];
    bool m_LiveInstrumentVoiceValid[LiveInstrumentCount];
    CTX81ZSustainState m_LiveInstrumentSustain[LiveInstrumentCount];
    TPartState m_PartState[PartCount];
    TSlot m_Slots[SlotCount];
    TTX81ZTuningParameters m_TuningParameters;
    uint32_t m_AgeCounter;
    uint32_t m_PerformanceEffectMilliseconds;
    uint32_t m_PerformanceEffectFrameRemainder;
    CTX81ZDelayScheduler m_DelayScheduler;
    CTX81ZDelaySourceTracker m_DelaySourceTracker;
    int m_CurrentPerformanceNumber;
    bool m_bGlobalLFOProgrammed;
    bool m_bEditBufferVoiceValid;
    uint8_t m_OperatorEnableMask;
    ESustainNotePriority m_SustainNotePriority;
    EFingeredPortamentoUses m_FingeredPortamentoUses;
    EControllerChangeMode m_ControllerChangeMode;
    uint8_t m_GlobalControllerChannel;
    EControllerChangeMode m_PitchBendMode;
    uint8_t m_GlobalPitchBendChannel;
    uint8_t m_NoteSwitch;
    bool m_AftertouchToBreath;
};

#endif // _tx81zengine_h

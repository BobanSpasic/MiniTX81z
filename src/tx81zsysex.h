//
// tx81zsysex.h
//
// TX81Z bulk SysEx format helpers for MiniDexed.
// The parser preserves native TX81Z data; it does not convert patches to DX7.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zsysex_h
#define _tx81zsysex_h

#include <stddef.h>
#include <stdint.h>

class CTX81ZSysEx
{
public:
    static const unsigned VoicesPerBank = 32;
    static const unsigned VoiceSize = 128;
    static const unsigned PerformanceSize = 76;
    static const unsigned PerformanceCount = 32; // 24 user + 8 initial
    static const unsigned VoiceEditSize = 93;     // VCED
    static const unsigned AdditionalVoiceEditSize = 23; // ACED
    static const unsigned AdditionalVoiceEdit2Size = 10; // ACED2 (DX11/V50 family)
    static const unsigned AdditionalVoiceEdit3Size = 20; // ACED3 (V50 family)
    static const unsigned PerformanceEditSize = 110; // PCED parameters, excluding the 10-byte bulk header
    static const unsigned PerformanceEditBulkSize = 120;

    enum TResult
    {
        ResultOK = 0,
        ResultNull,
        ResultLength,
        ResultHeader,
        ResultDataByte,
        ResultChecksum,
        ResultEndOfExclusive,
        ResultCapacity
    };

    struct TVoiceBank
    {
        uint8_t Voice[VoicesPerBank][VoiceSize];
    };

    struct TPerformanceBank
    {
        uint8_t Performance[PerformanceCount][PerformanceSize];
    };

    static TResult ParseVoiceBank(const uint8_t *message, size_t length, TVoiceBank *bank);
    static TResult ParsePerformanceBank(const uint8_t *message, size_t length, TPerformanceBank *bank);
    static TResult ParsePerformanceEdit(const uint8_t *message, size_t length, uint8_t *performance110);
    static TResult ParseVoiceEdit(const uint8_t *message, size_t length, uint8_t *voice93);
    static TResult ParseAdditionalVoiceEdit(const uint8_t *message, size_t length, uint8_t *additional23);
    static TResult ParseAdditionalVoiceEdit2(const uint8_t *message, size_t length, uint8_t *additional10);
    static TResult ParseAdditionalVoiceEdit3(const uint8_t *message, size_t length, uint8_t *additional20);
    // DX11 system-setup data. Payloads exclude the 10-byte Yamaha LM identifier.
    static const unsigned MicroTuningOctaveSize = 24;
    static const unsigned MicroTuningFullSize = 256;
    static const unsigned EffectGroupSize = 55;
    static const unsigned SystemSetupSize = 27;
    // TX81Z Program Change Table (S1): 128 8-bit entries, packed as two 7-bit bytes each.
    static const unsigned ProgramChangeTableSize = 128;

    struct TSystemSetup
    {
        uint8_t MasterTune;
        uint8_t BasicReceiveChannel;
        uint8_t TransmitChannel;
        uint8_t ProgramChangeSwitch;
        uint8_t ControllerChangeSwitch;
        uint8_t PitchBendSwitch;
        uint8_t NoteSwitch;
        uint8_t SysExEnable;
        uint8_t MemoryProtect;
        uint8_t Combine;
        uint8_t AftertouchEnable;
        uint8_t DeviceID[16];
    };

    static TResult ParseMicroTuningOctave(const uint8_t *message, size_t length, uint8_t data[MicroTuningOctaveSize]);
    static TResult ParseMicroTuningFull(const uint8_t *message, size_t length, uint8_t data[MicroTuningFullSize]);
    static TResult ParseEffectGroup(unsigned group, const uint8_t *message, size_t length, uint8_t data[EffectGroupSize]);
    static TResult ParseSystemSetup(const uint8_t *message, size_t length, TSystemSetup *setup);
    static TResult ParseProgramChangeTable(const uint8_t *message, size_t length, uint8_t table[ProgramChangeTableSize]);
    static TResult BuildProgramChangeTable(const uint8_t table[ProgramChangeTableSize], uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    // TX81Z Basic Receive Channel: 0..15 selects one MIDI channel; 16 is Omni.
    static bool MatchesBasicReceiveChannel(uint8_t basicReceiveChannel, uint8_t messageChannel);
    // TX81Z group 4/subgroup 0, parameter 123: one SYS byte per message.
    struct TOperatorEnableChange { uint8_t Channel; uint8_t Data; };
    static TResult ParseOperatorEnableChange(const uint8_t *message, size_t length, TOperatorEnableChange *change);
    struct TSystemParameterChange { uint8_t Channel; uint8_t Parameter; uint8_t Data; };
    static TResult ParseSystemParameterChange(const uint8_t *message, size_t length, TSystemParameterChange *change);
    struct TEffectParameterChange { uint8_t Channel; uint8_t Group; uint8_t Parameter; uint8_t Data; };
    static TResult ParseEffectParameterChange(const uint8_t *message, size_t length, TEffectParameterChange *change);
    static TResult BuildEffectParameterChange(uint8_t channel, uint8_t group, uint8_t parameter, uint8_t data,
                                              uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildSystemParameterChange(uint8_t channel, uint8_t parameter, uint8_t data,
                                              uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildMicroTuningOctave(const uint8_t data[MicroTuningOctaveSize], uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildMicroTuningFull(const uint8_t data[MicroTuningFullSize], uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildEffectGroup(unsigned group, const uint8_t data[EffectGroupSize], uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildSystemSetup(const TSystemSetup *setup, uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static uint8_t CalculateChecksum(const uint8_t *data, size_t length);
    static bool CheckChecksum(const uint8_t *data, size_t length, uint8_t checksum);
    static TResult BuildVoiceBank(const TVoiceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildPerformanceBank(const TPerformanceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildVoiceEdit(const uint8_t *voice93, uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildPerformanceEdit(const uint8_t *performance110, uint8_t channel, uint8_t *message, size_t capacity, size_t *written);
    static TResult BuildUniversalEdit(const char *magic10, const uint8_t *parameters, size_t parameterLength,
                                      uint8_t channel, uint8_t *message, size_t capacity, size_t *written);

    // Per-tone-generator runtime copy of the TX81Z S1 Program Change Table.
    // Construction/reset follows firmware identity initialization (0..127).
    class TProgramChangeTable
    {
    public:
        TProgramChangeTable();
        void Reset();
        // Parse into a temporary buffer first; invalid SysEx never changes live entries.
        bool Load(const uint8_t *message, size_t length);
        bool Get(unsigned program, uint8_t *target) const;
    private:
        uint8_t m_Entries[ProgramChangeTableSize];
    };

    // Per-tone-generator copies of the two user microtuning memories.
    // Each entry is the firmware's two-byte target-pitch representation:
    // encoded semitone byte (biased by 0x0D) plus a raw six-bit fraction byte.
    // The SysEx receiver preserves the payload; semantic normalization is
    // deliberately deferred until the complete table-selection path is traced.
    class TUserMicroTuning
    {
    public:
        struct TEntry { uint8_t EncodedSemitone; uint8_t Fraction; };
        TUserMicroTuning();
        void Reset();
        bool LoadOctave(const uint8_t *message, size_t length);
        bool LoadFull(const uint8_t *message, size_t length);
        bool IsOctaveLoaded() const { return m_OctaveLoaded; }
        bool IsFullLoaded() const { return m_FullLoaded; }
        bool GetOctaveEntry(unsigned key, TEntry *entry) const;
        bool GetFullEntry(unsigned key, TEntry *entry) const;
    private:
        uint8_t m_Octave[MicroTuningOctaveSize];
        uint8_t m_Full[MicroTuningFullSize];
        bool m_OctaveLoaded;
        bool m_FullLoaded;
    };

    // Yamaha DX11 receive semantics for consecutive ACED2 -> ACED -> VCED groups.
    // Any intervening unrelated SysEx message must call BreakSequence().
    struct TVoiceEditReset { bool ClearACED; bool ClearACED2; };
    class TVoiceEditSequence
    {
    public:
        TVoiceEditSequence() : m_State(StateNone) {}
        void BreakSequence() { m_State = StateNone; }
        void ReceiveACED2() { m_State = StateACED2; }
        TVoiceEditReset ReceiveACED()
        {
            const bool keepACED2 = m_State == StateACED2;
            m_State = keepACED2 ? StateACED2ACED : StateACED;
            return { false, !keepACED2 };
        }
        TVoiceEditReset ReceiveVCED()
        {
            const bool keepACED = m_State == StateACED || m_State == StateACED2ACED;
            const bool keepACED2 = m_State == StateACED2ACED;
            BreakSequence();
            return { !keepACED, !keepACED2 };
        }
    private:
        enum EState { StateNone, StateACED2, StateACED, StateACED2ACED };
        EState m_State;
    };


    // Semantic DX11 performance-effect memories. Each 55-byte EFG payload
    // contains Delay (0..3), Pan (4..6), and 12 four-note chord mappings
    // (7..54). Values remain in Yamaha's encoded representation.
    class TEffectMemoryBank
    {
    public:
        struct TMemory
        {
            uint8_t DelayTime;       // 0..127, units of 10 ms
            uint8_t DelayPitch;      // 0..48, centre 24
            uint8_t DelayFeedback;   // 0..7
            uint8_t DelayLevel;      // 0..99
            uint8_t PanSelect;       // 0=LFO, 1=velocity, 2=note
            uint8_t PanDirection;    // 0=I->II, 1=II->I
            uint8_t PanRange;        // 0..99
            uint8_t ChordNotes[12][4]; // C3..B3, four encoded note values per key
        };

        TEffectMemoryBank();
        void Reset();
        bool Load(unsigned memory, const uint8_t data[EffectGroupSize]);
        bool LoadSysEx(unsigned memory, const uint8_t *message, size_t length);
        bool SetParameter(unsigned memory, unsigned parameter, uint8_t value);
        bool Get(unsigned memory, TMemory *result) const;
        // Chord bytes are semitone offsets biased by 24: 24=unison, 16=-8, 49=+25.
        bool GetChordInterval(unsigned memory, unsigned keyIndex, unsigned chordNote, int8_t *semitones) const;
        // Expand the selected pitch-class row into four absolute MIDI pitches.
        // Returns false rather than wrapping any pitch outside MIDI 0..127.
        bool GetChordNotes(unsigned memory, uint8_t playedNote, uint8_t notes[4], unsigned *count) const;
        bool IsLoaded(unsigned memory) const;
    private:
        TMemory m_Memories[4];
        bool m_Loaded[4];
    };

private:
    static TResult ValidateBulk(const uint8_t *message, size_t length, uint8_t format,
                                uint16_t dataLength, uint8_t sizeHigh, uint8_t sizeLow,
                                const char *magic10,
                                size_t magicOffset, const uint8_t **payload);
};

#endif // _tx81zsysex_h

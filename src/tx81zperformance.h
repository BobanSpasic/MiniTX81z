//
// tx81zperformance.h
//
// Native TX81Z PCED performance edit-buffer model.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zperformance_h
#define _tx81zperformance_h

#include <stdint.h>

class CTX81ZPerformance
{
public:
    static const unsigned PartCount = 8;
    static const unsigned ParametersPerPart = 12;
    static const unsigned GlobalOffset = 96;
    static const unsigned GlobalParameterCount = 14;
    static const unsigned DataSize = 110;
    static const unsigned PerformanceMemorySize = 76;

    struct TPart
    {
        uint8_t MaxNotes;
        // VoiceNumberMSB is bit 7 of the single raw PCED voice target at +2;
        // VoiceNumber is its low seven bits. Raw PCED byte +1 is always zero.
        uint8_t VoiceNumberMSB;
        uint8_t VoiceNumber;
        uint8_t ReceiveChannel;
        uint8_t LowNote;
        uint8_t HighNote;
        uint8_t Detune;
        uint8_t NoteShift;
        uint8_t Volume;
        uint8_t OutputAssign;
        uint8_t LFOSelect;
        uint8_t MicroTuneEnable;
    };

    struct TGlobals
    {
        uint8_t MicroTuneTable;
        uint8_t AssignMode;
        uint8_t EffectSelect;
        uint8_t Key;
        char Name[11];
    };

    CTX81ZPerformance();
    bool LoadPCED(const uint8_t data[DataSize]);
    bool ExportPCED(uint8_t data[DataSize]) const;
    bool LoadPMEM(const uint8_t data[PerformanceMemorySize]);
    bool ExportPMEM(uint8_t data[PerformanceMemorySize]) const;
    bool GetPart(unsigned part, TPart *result) const;
    bool SetPart(unsigned part, const TPart *value);
    bool GetGlobals(TGlobals *result) const;
    bool SetGlobals(const TGlobals *value);
    unsigned GetTotalMaxNotes() const;
    bool HasValidVoiceBudget() const { return GetTotalMaxNotes() <= 32; }
    const uint8_t *GetRawData() const { return m_Data; }

private:
    static bool ValidatePart(const TPart &part);
    static bool ValidateGlobals(const TGlobals &globals);
    static void DecodePart(const uint8_t *data, TPart *part);
    static void EncodePart(const TPart &part, uint8_t *data);
    uint8_t m_Data[DataSize];
};

#endif // _tx81zperformance_h

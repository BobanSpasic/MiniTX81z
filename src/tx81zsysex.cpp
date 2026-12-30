//
// tx81zsysex.cpp
//
// TX81Z native bulk SysEx validation and extraction.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zsysex.h"
#include <string.h>

uint8_t CTX81ZSysEx::CalculateChecksum(const uint8_t *data, size_t length)
{
    unsigned sum = 0;
    if (data == 0) return 0;
    for (size_t i = 0; i < length; ++i) sum += data[i];
    return static_cast<uint8_t>((0u - sum) & 0x7fu);
}

bool CTX81ZSysEx::CheckChecksum(const uint8_t *data, size_t length, uint8_t checksum)
{
    return data != 0 && checksum < 0x80 && CalculateChecksum(data, length) == checksum;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ValidateBulk(
    const uint8_t *message, size_t length, uint8_t format, uint16_t dataLength, uint8_t sizeHigh, uint8_t sizeLow,
    const char *magic10, size_t magicOffset, const uint8_t **payload)
{
    if (message == 0 || payload == 0) return ResultNull;
    if (length != 8u + dataLength) return ResultLength;

    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x00 || message[3] != format
        || message[4] != sizeHigh || message[5] != sizeLow)
        return ResultHeader;

    const uint8_t *data = message + 6;
    if (magic10 != 0 && (magicOffset + 10u > dataLength
        || memcmp(data + magicOffset, magic10, 10) != 0)) return ResultHeader;

    for (size_t i = 0; i < dataLength; ++i)
        if (data[i] & 0x80) return ResultDataByte;
    if (message[6u + dataLength] & 0x80) return ResultDataByte;
    if (message[7u + dataLength] != 0xf7) return ResultEndOfExclusive;
    if (!CheckChecksum(data, dataLength, message[6u + dataLength])) return ResultChecksum;

    *payload = data;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseVoiceBank(
    const uint8_t *message, size_t length, TVoiceBank *bank)
{
    if (bank == 0) return ResultNull;
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x04, 4096, 0x20, 0x00, 0, 0, &payload);
    if (result != ResultOK) return result;
    // DX11 VMEM stores PEG PR1..PR3 and PL1..PL3 at offsets 67..72.
    for (unsigned voice = 0; voice < 32; ++voice)
        for (unsigned parameter = 67; parameter <= 72; ++parameter)
            if (payload[voice * 128u + parameter] > 99) return ResultDataByte;
    memcpy(bank->Voice, payload, sizeof(bank->Voice));
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParsePerformanceBank(
    const uint8_t *message, size_t length, TPerformanceBank *bank)
{
    if (bank == 0) return ResultNull;
    static const char magic[11] = "LM  8976PM";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 2442, 0x13, 0x0a, magic, 0, &payload);
    if (result != ResultOK) return result;
    memcpy(bank->Performance, payload + 10, sizeof(bank->Performance));
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParsePerformanceEdit(
    const uint8_t *message, size_t length, uint8_t *performance110)
{
    if (performance110 == 0) return ResultNull;
    static const char magic[11] = "LM  8976PE";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, PerformanceEditBulkSize, 0x00, 0x78, magic, 0, &payload);
    if (result != ResultOK) return result;

    // Yamaha's PCED wire format packs the high bit of the 0..159 voice
    // target into bit 0 of wire byte 1. Firmware C_D830 restores it to bit 7
    // of raw byte 2; raw byte 1 is clamped to zero by SET_PCED_RANGE.
    uint8_t decoded[PerformanceEditSize];
    memcpy(decoded, payload + 10, sizeof(decoded));
    for (unsigned part = 0; part < 8; ++part)
    {
        const unsigned offset = part * 12;
        const uint8_t packedMSB = decoded[offset + 1];
        if (packedMSB > 1) return ResultDataByte;
        decoded[offset + 1] = 0;
        decoded[offset + 2] |= static_cast<uint8_t>(packedMSB << 7);
        if (decoded[offset + 2] > 159) return ResultDataByte;
    }
    memcpy(performance110, decoded, sizeof(decoded));
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseVoiceEdit(
    const uint8_t *message, size_t length, uint8_t *voice93)
{
    if (voice93 == 0) return ResultNull;
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x03, 93, 0x00, 0x5d, 0, 0, &payload);
    if (result != ResultOK) return result;
    // DX11 VCED extension: PR1..PR3 and PL1..PL3 occupy bytes 87..92.
    for (unsigned i = 87; i < 93; ++i)
        if (payload[i] > 99) return ResultDataByte;
    memcpy(voice93, payload, VoiceEditSize);
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseAdditionalVoiceEdit(
    const uint8_t *message, size_t length, uint8_t *additional23)
{
    if (additional23 == 0) return ResultNull;
    static const char magic[11] = "LM  8976AE";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 33, 0x00, 0x21, magic, 0, &payload);
    if (result != ResultOK) return result;
    const uint8_t *p = payload + 10;
    for (unsigned op = 0; op < 4; ++op)
    {
        const uint8_t *v = p + op * 5;
        if (v[0] > 1 || v[1] > 7 || v[2] > 15 || v[3] > 7 || v[4] > 3)
            return ResultDataByte;
    }
    if (p[20] > 7 || p[21] > 99 || p[22] > 99) return ResultDataByte;
    memcpy(additional23, p, AdditionalVoiceEditSize);
    return ResultOK;
}

 
// DX11/V50 family extension edit dumps. The ten-byte LM identifier is part
// of the universal-dump payload and is not part of the returned parameter data.
CTX81ZSysEx::TResult CTX81ZSysEx::ParseAdditionalVoiceEdit2(
    const uint8_t *message, size_t length, uint8_t *additional10)
{
    if (additional10 == 0) return ResultNull;
    static const char magic[11] = "LM  8023AE";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 20, 0x00, 0x14, magic, 0, &payload);
    if (result != ResultOK) return result;
    const uint8_t *p = payload + 10;
    if (p[0] > 99 || p[1] > 99 || p[2] > 100 || p[3] > 99
        || p[4] > 1 || p[5] > 1 || p[6] > 1 || p[7] > 1 || p[8] > 15 || p[9] > 99)
        return ResultDataByte;
    memcpy(additional10, p, AdditionalVoiceEdit2Size);
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseAdditionalVoiceEdit3(
    const uint8_t *message, size_t length, uint8_t *additional20)
{
    if (additional20 == 0) return ResultNull;
    static const char magic[11] = "LM  8073AE";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 30, 0x00, 0x1e, magic, 0, &payload);
    if (result != ResultOK) return result;
    const uint8_t *p = payload + 10;
    if (p[0] > 32 || p[1] > 100 || p[2] > 100 || p[3] > 1
        || p[4] > 75 || p[5] > 99 || p[6] > 99 || p[7] > 2)
        return ResultDataByte;
    memcpy(additional20, p, AdditionalVoiceEdit3Size);
    return ResultOK;
}

/*
 * DX11 system setup dumps (service manual, Table 2).
 *
 * OCT and FULL are separate bulk messages. Effect group numbers 0..3 map
 * to Yamaha identifiers S2..S5. Keep these payloads opaque here: their
 * internal parameter packing is model-specific and is decoded by the
 * effect/tuning model, not by the generic SysEx framing layer.
 */
CTX81ZSysEx::TResult CTX81ZSysEx::ParseMicroTuningOctave(
    const uint8_t *message, size_t length, uint8_t data[MicroTuningOctaveSize])
{
    if (!data) return ResultNull;
    static const char magic[11] = "LM  MCRTE0";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 34, 0x00, 0x22, magic, 0, &payload);
    if (result == ResultOK) memcpy(data, payload + 10, MicroTuningOctaveSize);
    return result;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseMicroTuningFull(
    const uint8_t *message, size_t length, uint8_t data[MicroTuningFullSize])
{
    if (!data) return ResultNull;
    static const char magic[11] = "LM  MCRTE1";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 266, 0x02, 0x0a, magic, 0, &payload);
    if (result == ResultOK) memcpy(data, payload + 10, MicroTuningFullSize);
    return result;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseEffectGroup(
    unsigned group, const uint8_t *message, size_t length, uint8_t data[EffectGroupSize])
{
    if (!data) return ResultNull;
    if (group > 3) return ResultHeader;
    char magic[11] = "LM  8976S2";
    magic[9] = static_cast<char>('2' + group);
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, 65, 0x00, 0x41, magic, 0, &payload);
    if (result == ResultOK) memcpy(data, payload + 10, EffectGroupSize);
    return result;
}


CTX81ZSysEx::TEffectMemoryBank::TEffectMemoryBank()
{
    Reset();
}

void CTX81ZSysEx::TEffectMemoryBank::Reset()
{
    memset(m_Memories, 0, sizeof(m_Memories));
    memset(m_Loaded, 0, sizeof(m_Loaded));
}

bool CTX81ZSysEx::TEffectMemoryBank::Load(unsigned memory, const uint8_t data[EffectGroupSize])
{
    if (memory >= 4 || data == 0) return false;
    for (unsigned i = 0; i < EffectGroupSize; ++i)
        if (data[i] & 0x80) return false;

    if (data[0] > 127 || data[1] > 48 || data[2] > 7 || data[3] > 99
        || data[4] > 2 || data[5] > 1 || data[6] > 99)
        return false;
    for (unsigned i = 7; i < EffectGroupSize; ++i)
        if (data[i] > 49) return false;

    TMemory decoded = {};
    decoded.DelayTime = data[0];
    decoded.DelayPitch = data[1];
    decoded.DelayFeedback = data[2];
    decoded.DelayLevel = data[3];
    decoded.PanSelect = data[4];
    decoded.PanDirection = data[5];
    decoded.PanRange = data[6];
    for (unsigned key = 0; key < 12; ++key)
        for (unsigned note = 0; note < 4; ++note)
            decoded.ChordNotes[key][note] = data[7 + key * 4 + note];

    // Commit only after every parameter has passed validation.
    m_Memories[memory] = decoded;
    m_Loaded[memory] = true;
    return true;
}

bool CTX81ZSysEx::TEffectMemoryBank::LoadSysEx(
    unsigned memory, const uint8_t *message, size_t length)
{
    if (memory >= 4) return false;
    uint8_t data[EffectGroupSize];
    if (ParseEffectGroup(memory, message, length, data) != ResultOK) return false;
    return Load(memory, data);
}


bool CTX81ZSysEx::TEffectMemoryBank::SetParameter(
    unsigned memory, unsigned parameter, uint8_t value)
{
    if (memory >= 4 || parameter >= EffectGroupSize || !m_Loaded[memory]
        || (value & 0x80)) return false;

    TMemory updated = m_Memories[memory];
    if (parameter == 0) { if (value > 127) return false; updated.DelayTime = value; }
    else if (parameter == 1) { if (value > 48) return false; updated.DelayPitch = value; }
    else if (parameter == 2) { if (value > 7) return false; updated.DelayFeedback = value; }
    else if (parameter == 3) { if (value > 99) return false; updated.DelayLevel = value; }
    else if (parameter == 4) { if (value > 2) return false; updated.PanSelect = value; }
    else if (parameter == 5) { if (value > 1) return false; updated.PanDirection = value; }
    else if (parameter == 6) { if (value > 99) return false; updated.PanRange = value; }
    else
    {
        if (value > 49) return false;
        const unsigned chordIndex = parameter - 7;
        updated.ChordNotes[chordIndex / 4][chordIndex % 4] = value;
    }
    m_Memories[memory] = updated;
    return true;
}

bool CTX81ZSysEx::TEffectMemoryBank::Get(unsigned memory, TMemory *result) const
{
    if (memory >= 4 || result == 0 || !m_Loaded[memory]) return false;
    *result = m_Memories[memory];
    return true;
}

bool CTX81ZSysEx::TEffectMemoryBank::IsLoaded(unsigned memory) const
{
    return memory < 4 && m_Loaded[memory];
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseSystemSetup(
    const uint8_t *message, size_t length, TSystemSetup *setup)
{
    if (!setup) return ResultNull;
    static const char magic[11] = "LM..8976S0";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, SystemSetupSize + 10,
        0x00, 0x25, magic, 0, &payload);
    if (result != ResultOK) return result;

    const uint8_t *data = payload + 10;
    if (data[1] > 16 || data[2] > 15 || data[3] > 2
        || data[4] > 17 || data[5] > 17 || data[6] > 2
        || data[7] > 1 || data[8] > 1 || data[9] > 1 || data[10] > 1)
        return ResultDataByte;
    for (unsigned i = 0; i < 16; ++i)
        if (data[11 + i] < 32) return ResultDataByte;

    setup->MasterTune = data[0];
    setup->BasicReceiveChannel = data[1];
    setup->TransmitChannel = data[2];
    setup->ProgramChangeSwitch = data[3];
    setup->ControllerChangeSwitch = data[4];
    setup->PitchBendSwitch = data[5];
    setup->NoteSwitch = data[6];
    setup->SysExEnable = data[7];
    setup->MemoryProtect = data[8];
    setup->Combine = data[9];
    setup->AftertouchEnable = data[10];
    memcpy(setup->DeviceID, data + 11, sizeof(setup->DeviceID));
    return ResultOK;
}

bool CTX81ZSysEx::MatchesBasicReceiveChannel(uint8_t basicReceiveChannel, uint8_t messageChannel)
{
    return basicReceiveChannel <= 16 && messageChannel <= 15
        && (basicReceiveChannel == 16 || basicReceiveChannel == messageChannel);
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseProgramChangeTable(
    const uint8_t *message, size_t length, uint8_t table[ProgramChangeTableSize])
{
    if (!table) return ResultNull;
    static const char magic[11] = "LM  8976S1";
    const uint8_t *payload = 0;
    // Ten-byte Yamaha LM identifier followed by 128 pairs: high-bit flag, low 7 bits.
    TResult result = ValidateBulk(message, length, 0x7e, 266, 0x02, 0x0a,
        magic, 0, &payload);
    if (result != ResultOK) return result;

    const uint8_t *packed = payload + 10;
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
    {
        const uint8_t highBit = packed[i * 2];
        if (highBit > 1) return ResultDataByte;
        table[i] = static_cast<uint8_t>((highBit << 7) | packed[i * 2 + 1]);
    }
    return ResultOK;
}


CTX81ZSysEx::TResult CTX81ZSysEx::ParseEffectParameterChange(
    const uint8_t *message, size_t length, TEffectParameterChange *change)
{
    if (message == 0 || change == 0) return ResultNull;
    if (length != 8) return ResultLength;
    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x10 || message[3] != 0x20
        || message[7] != 0xf7)
        return ResultHeader;
    if (message[5] > 54 || message[6] > 0x7f) return ResultDataByte;

    unsigned group;
    switch (message[4])
    {
    case 124: group = 0; break; // EFG1
    case 120: group = 1; break; // EFG2
    case 121: group = 2; break; // EFG3
    case 122: group = 3; break; // EFG4
    default: return ResultHeader;
    }
    TEffectParameterChange parsed = {
        static_cast<uint8_t>(message[2] & 0x0f),
        static_cast<uint8_t>(group), message[5], message[6]
    };
    *change = parsed;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseSystemParameterChange(
    const uint8_t *message, size_t length, TSystemParameterChange *change)
{
    if (!message || !change) return ResultNull;
    if (length != 8) return ResultLength;
    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x10 || message[3] != 0x20
        || message[4] != 0x7b || message[7] != 0xf7)
        return ResultHeader;
    if (message[5] > 26 || message[6] > 0x7f)
        return ResultDataByte;
    change->Channel = message[2] & 0x0f;
    change->Parameter = message[5];
    change->Data = message[6];
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemParameterChange(
    uint8_t channel, uint8_t parameter, uint8_t data,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!message || !written) return ResultNull;
    if (capacity < 8) return ResultCapacity;
    if (channel > 15 || parameter > 26 || data > 0x7f)
        return ResultDataByte;
    message[0] = 0xf0;
    message[1] = 0x43;
    message[2] = static_cast<uint8_t>(0x10 | channel);
    message[3] = 0x20; // Group 4, subgroup 0.
    message[4] = 0x7b; // System Parameter Change.
    message[5] = parameter;
    message[6] = data;
    message[7] = 0xf7;
    *written = 8;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningOctave(
    const uint8_t data[MicroTuningOctaveSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE0";
    return BuildUniversalEdit(magic, data, MicroTuningOctaveSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningFull(
    const uint8_t data[MicroTuningFullSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE1";
    return BuildUniversalEdit(magic, data, MicroTuningFullSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildEffectGroup(
    unsigned group, const uint8_t data[EffectGroupSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (group > 3) return ResultHeader;
    char magic[11] = "LM  8976S2";
    magic[9] = static_cast<char>('2' + group);
    return BuildUniversalEdit(magic, data, EffectGroupSize,
        channel, message, capacity, written);
}


CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemSetup(
    const TSystemSetup *setup, uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!setup) return ResultNull;
    if (setup->BasicReceiveChannel > 16 || setup->TransmitChannel > 15
        || setup->ProgramChangeSwitch > 2 || setup->ControllerChangeSwitch > 17
        || setup->PitchBendSwitch > 17 || setup->NoteSwitch > 2
        || setup->SysExEnable > 1 || setup->MemoryProtect > 1
        || setup->Combine > 1 || setup->AftertouchEnable > 1)
        return ResultDataByte;
    uint8_t data[SystemSetupSize];
    data[0] = setup->MasterTune;
    data[1] = setup->BasicReceiveChannel;
    data[2] = setup->TransmitChannel;
    data[3] = setup->ProgramChangeSwitch;
    data[4] = setup->ControllerChangeSwitch;
    data[5] = setup->PitchBendSwitch;
    data[6] = setup->NoteSwitch;
    data[7] = setup->SysExEnable;
    data[8] = setup->MemoryProtect;
    data[9] = setup->Combine;
    data[10] = setup->AftertouchEnable;
    memcpy(data + 11, setup->DeviceID, sizeof(setup->DeviceID));
    for (unsigned i = 0; i < 16; ++i)
        if (data[11 + i] < 32 || data[11 + i] > 127) return ResultDataByte;
    static const char magic[11] = "LM..8976S0";
    return BuildUniversalEdit(magic, data, sizeof(data),
        channel, message, capacity, written);
}

CTX81ZSysEx::TProgramChangeTable::TProgramChangeTable()
{
    Reset();
}

void CTX81ZSysEx::TProgramChangeTable::Reset()
{
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
        m_Entries[i] = static_cast<uint8_t>(i);
}

bool CTX81ZSysEx::TProgramChangeTable::Load(const uint8_t *message, size_t length)
{
    uint8_t candidate[ProgramChangeTableSize];
    if (ParseProgramChangeTable(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Entries, candidate, sizeof(m_Entries));
    return true;
}

bool CTX81ZSysEx::TProgramChangeTable::Get(unsigned program, uint8_t *target) const
{
    if (program >= ProgramChangeTableSize || !target)
        return false;
    *target = m_Entries[program];
    return true;
}

CTX81ZSysEx::TUserMicroTuning::TUserMicroTuning()
{
    Reset();
}

void CTX81ZSysEx::TUserMicroTuning::Reset()
{
    memset(m_Octave, 0, sizeof(m_Octave));
    memset(m_Full, 0, sizeof(m_Full));
    m_OctaveLoaded = false;
    m_FullLoaded = false;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadOctave(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningOctaveSize];
    if (ParseMicroTuningOctave(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Octave, candidate, sizeof(m_Octave));
    m_OctaveLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadFull(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningFullSize];
    if (ParseMicroTuningFull(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Full, candidate, sizeof(m_Full));
    m_FullLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetOctaveEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_OctaveLoaded || key >= 12 || !entry)
        return false;
    entry->EncodedSemitone = m_Octave[key * 2];
    entry->Fraction = m_Octave[key * 2 + 1];
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetFullEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_FullLoaded || key >= 128 || !entry)
        return false;
    entry->EncodedSemitone = m_Full[key * 2];
    entry->Fraction = m_Full[key * 2 + 1];
    return true;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildProgramChangeTable(
    const uint8_t table[ProgramChangeTableSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!table) return ResultNull;
    uint8_t packed[ProgramChangeTableSize * 2];
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
    {
        packed[i * 2] = static_cast<uint8_t>((table[i] >> 7) & 1);
        packed[i * 2 + 1] = static_cast<uint8_t>(table[i] & 0x7f);
    }
    static const char magic[11] = "LM  8976S1";
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

static CTX81ZSysEx::TResult BuildMessage(
    uint8_t channel, uint8_t format, uint8_t sizeHigh, uint8_t sizeLow,
    const uint8_t *payload, size_t payloadLength,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!payload || !message || !written || channel > 15) return CTX81ZSysEx::ResultNull;
    const size_t total = payloadLength + 8;
    if (capacity < total) return CTX81ZSysEx::ResultCapacity;
    for (size_t i = 0; i < payloadLength; ++i)
        if (payload[i] & 0x80) return CTX81ZSysEx::ResultDataByte;
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = format; message[4] = sizeHigh; message[5] = sizeLow;
    memcpy(message + 6, payload, payloadLength);
    message[6 + payloadLength] = CTX81ZSysEx::CalculateChecksum(payload, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return CTX81ZSysEx::ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceBank(
    const TVoiceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank) return ResultNull;
    for (unsigned voice = 0; voice < VoicesPerBank; ++voice)
        for (unsigned i = 67; i <= 72; ++i)
            if (bank->Voice[voice][i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x04, 0x20, 0x00,
        &bank->Voice[0][0], sizeof(bank->Voice), message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceEdit(
    const uint8_t *voice93, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!voice93) return ResultNull;
    for (unsigned i = 87; i < 93; ++i) if (voice93[i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x03, 0x00, 0x5d,
        voice93, VoiceEditSize, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceBank(
    const TPerformanceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank || !message || !written || channel > 15) return ResultNull;
    const size_t payloadLength = 10 + sizeof(bank->Performance);
    const size_t total = payloadLength + 8;
    if (capacity < total) return ResultCapacity;
    static const char magic[11] = "LM  8976PM";
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = 0x7e; message[4] = 0x13; message[5] = 0x0a;
    memcpy(message + 6, magic, 10);
    const uint8_t *data = &bank->Performance[0][0];
    for (size_t i = 0; i < sizeof(bank->Performance); ++i)
    {
        if (data[i] & 0x80) return ResultDataByte;
        message[16 + i] = data[i];
    }
    message[6 + payloadLength] = CalculateChecksum(message + 6, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceEdit(
    const uint8_t *performance110, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (performance110 == 0) return ResultNull;
    static const char magic[11] = "LM  8976PE";
    // In-memory PCED stores the complete 0..159 voice target in byte +2;
    // byte +1 is zero. Yamaha's 7-bit wire format moves target bit 7 into
    // byte +1 bit 0 (the inverse of firmware C_D830).
    uint8_t packed[PerformanceEditSize];
    memcpy(packed, performance110, sizeof(packed));
    for (unsigned part = 0; part < 8; ++part)
    {
        const unsigned offset = part * 12;
        if (packed[offset + 1] != 0 || packed[offset + 2] > 159)
            return ResultDataByte;
        const uint8_t voiceTarget = packed[offset + 2];
        packed[offset + 1] = voiceTarget >> 7;
        packed[offset + 2] = voiceTarget & 0x7f;
    }
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildUniversalEdit(
    const char *magic10, const uint8_t *parameters, size_t parameterLength,
    uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!magic10 || (!parameters && parameterLength != 0)) return ResultNull;
    if (parameterLength > 0x3fff - 10) return ResultLength;
    const size_t payloadLength = parameterLength + 10;
    uint8_t payload[10 + 256];
    if (parameterLength > 256) return ResultLength;
    memcpy(payload, magic10, 10);
    if (parameterLength) memcpy(payload + 10, parameters, parameterLength);
    return BuildMessage(channel, 0x7e,
        static_cast<uint8_t>((payloadLength >> 7) & 0x7f),
        static_cast<uint8_t>(payloadLength & 0x7f),
        payload, payloadLength, message, capacity, written);
}

    const uint8_t *message, size_t length, TSystemParameterChange *change)
{
    if (!message || !change) return ResultNull;
    if (length != 8) return ResultLength;
    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x10 || message[3] != 0x20
        || message[4] != 0x7b || message[7] != 0xf7)
        return ResultHeader;
    if (message[5] > 26 || message[6] > 0x7f)
        return ResultDataByte;
    change->Channel = message[2] & 0x0f;
    change->Parameter = message[5];
    change->Data = message[6];
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemParameterChange(
    uint8_t channel, uint8_t parameter, uint8_t data,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!message || !written) return ResultNull;
    if (capacity < 8) return ResultCapacity;
    if (channel > 15 || parameter > 26 || data > 0x7f)
        return ResultDataByte;
    message[0] = 0xf0;
    message[1] = 0x43;
    message[2] = static_cast<uint8_t>(0x10 | channel);
    message[3] = 0x20; // Group 4, subgroup 0.
    message[4] = 0x7b; // System Parameter Change.
    message[5] = parameter;
    message[6] = data;
    message[7] = 0xf7;
    *written = 8;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningOctave(
    const uint8_t data[MicroTuningOctaveSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE0";
    return BuildUniversalEdit(magic, data, MicroTuningOctaveSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningFull(
    const uint8_t data[MicroTuningFullSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE1";
    return BuildUniversalEdit(magic, data, MicroTuningFullSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildEffectGroup(
    unsigned group, const uint8_t data[EffectGroupSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (group > 3) return ResultHeader;
    char magic[11] = "LM  8976S2";
    magic[9] = static_cast<char>('2' + group);
    return BuildUniversalEdit(magic, data, EffectGroupSize,
        channel, message, capacity, written);
}


CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemSetup(
    const TSystemSetup *setup, uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!setup) return ResultNull;
    if (setup->BasicReceiveChannel > 16 || setup->TransmitChannel > 15
        || setup->ProgramChangeSwitch > 2 || setup->ControllerChangeSwitch > 17
        || setup->PitchBendSwitch > 17 || setup->NoteSwitch > 2
        || setup->SysExEnable > 1 || setup->MemoryProtect > 1
        || setup->Combine > 1 || setup->AftertouchEnable > 1)
        return ResultDataByte;
    uint8_t data[SystemSetupSize];
    data[0] = setup->MasterTune;
    data[1] = setup->BasicReceiveChannel;
    data[2] = setup->TransmitChannel;
    data[3] = setup->ProgramChangeSwitch;
    data[4] = setup->ControllerChangeSwitch;
    data[5] = setup->PitchBendSwitch;
    data[6] = setup->NoteSwitch;
    data[7] = setup->SysExEnable;
    data[8] = setup->MemoryProtect;
    data[9] = setup->Combine;
    data[10] = setup->AftertouchEnable;
    memcpy(data + 11, setup->DeviceID, sizeof(setup->DeviceID));
    for (unsigned i = 0; i < 16; ++i)
        if (data[11 + i] < 32 || data[11 + i] > 127) return ResultDataByte;
    static const char magic[11] = "LM..8976S0";
    return BuildUniversalEdit(magic, data, sizeof(data),
        channel, message, capacity, written);
}

CTX81ZSysEx::TProgramChangeTable::TProgramChangeTable()
{
    Reset();
}

void CTX81ZSysEx::TProgramChangeTable::Reset()
{
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
        m_Entries[i] = static_cast<uint8_t>(i);
}

bool CTX81ZSysEx::TProgramChangeTable::Load(const uint8_t *message, size_t length)
{
    uint8_t candidate[ProgramChangeTableSize];
    if (ParseProgramChangeTable(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Entries, candidate, sizeof(m_Entries));
    return true;
}

bool CTX81ZSysEx::TProgramChangeTable::Get(unsigned program, uint8_t *target) const
{
    if (program >= ProgramChangeTableSize || !target)
        return false;
    *target = m_Entries[program];
    return true;
}

CTX81ZSysEx::TUserMicroTuning::TUserMicroTuning()
{
    Reset();
}

void CTX81ZSysEx::TUserMicroTuning::Reset()
{
    memset(m_Octave, 0, sizeof(m_Octave));
    memset(m_Full, 0, sizeof(m_Full));
    m_OctaveLoaded = false;
    m_FullLoaded = false;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadOctave(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningOctaveSize];
    if (ParseMicroTuningOctave(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Octave, candidate, sizeof(m_Octave));
    m_OctaveLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadFull(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningFullSize];
    if (ParseMicroTuningFull(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Full, candidate, sizeof(m_Full));
    m_FullLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetOctaveEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_OctaveLoaded || key >= 12 || !entry)
        return false;
    entry->EncodedSemitone = m_Octave[key * 2];
    entry->Fraction = m_Octave[key * 2 + 1];
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetFullEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_FullLoaded || key >= 128 || !entry)
        return false;
    entry->EncodedSemitone = m_Full[key * 2];
    entry->Fraction = m_Full[key * 2 + 1];
    return true;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildProgramChangeTable(
    const uint8_t table[ProgramChangeTableSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!table) return ResultNull;
    uint8_t packed[ProgramChangeTableSize * 2];
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
    {
        packed[i * 2] = static_cast<uint8_t>((table[i] >> 7) & 1);
        packed[i * 2 + 1] = static_cast<uint8_t>(table[i] & 0x7f);
    }
    static const char magic[11] = "LM  8976S1";
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

static CTX81ZSysEx::TResult BuildMessage(
    uint8_t channel, uint8_t format, uint8_t sizeHigh, uint8_t sizeLow,
    const uint8_t *payload, size_t payloadLength,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!payload || !message || !written || channel > 15) return CTX81ZSysEx::ResultNull;
    const size_t total = payloadLength + 8;
    if (capacity < total) return CTX81ZSysEx::ResultCapacity;
    for (size_t i = 0; i < payloadLength; ++i)
        if (payload[i] & 0x80) return CTX81ZSysEx::ResultDataByte;
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = format; message[4] = sizeHigh; message[5] = sizeLow;
    memcpy(message + 6, payload, payloadLength);
    message[6 + payloadLength] = CTX81ZSysEx::CalculateChecksum(payload, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return CTX81ZSysEx::ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceBank(
    const TVoiceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank) return ResultNull;
    for (unsigned voice = 0; voice < VoicesPerBank; ++voice)
        for (unsigned i = 67; i <= 72; ++i)
            if (bank->Voice[voice][i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x04, 0x20, 0x00,
        &bank->Voice[0][0], sizeof(bank->Voice), message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceEdit(
    const uint8_t *voice93, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!voice93) return ResultNull;
    for (unsigned i = 87; i < 93; ++i) if (voice93[i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x03, 0x00, 0x5d,
        voice93, VoiceEditSize, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceBank(
    const TPerformanceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank || !message || !written || channel > 15) return ResultNull;
    const size_t payloadLength = 10 + sizeof(bank->Performance);
    const size_t total = payloadLength + 8;
    if (capacity < total) return ResultCapacity;
    static const char magic[11] = "LM  8976PM";
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = 0x7e; message[4] = 0x13; message[5] = 0x0a;
    memcpy(message + 6, magic, 10);
    const uint8_t *data = &bank->Performance[0][0];
    for (size_t i = 0; i < sizeof(bank->Performance); ++i)
    {
        if (data[i] & 0x80) return ResultDataByte;
        message[16 + i] = data[i];
    }
    message[6 + payloadLength] = CalculateChecksum(message + 6, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceEdit(
    const uint8_t *performance110, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (performance110 == 0) return ResultNull;
    static const char magic[11] = "LM  8976PE";
    // In-memory PCED stores the complete 0..159 voice target in byte +2;
    // byte +1 is zero. Yamaha's 7-bit wire format moves target bit 7 into
    // byte +1 bit 0 (the inverse of firmware C_D830).
    uint8_t packed[PerformanceEditSize];
    memcpy(packed, performance110, sizeof(packed));
    for (unsigned part = 0; part < 8; ++part)
    {
        const unsigned offset = part * 12;
        if (packed[offset + 1] != 0 || packed[offset + 2] > 159)
            return ResultDataByte;
        const uint8_t voiceTarget = packed[offset + 2];
        packed[offset + 1] = voiceTarget >> 7;
        packed[offset + 2] = voiceTarget & 0x7f;
    }
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildUniversalEdit(
    const char *magic10, const uint8_t *parameters, size_t parameterLength,
    uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!magic10 || (!parameters && parameterLength != 0)) return ResultNull;
    if (parameterLength > 0x3fff - 10) return ResultLength;
    const size_t payloadLength = parameterLength + 10;
    uint8_t payload[10 + 256];
    if (parameterLength > 256) return ResultLength;
    memcpy(payload, magic10, 10);
    if (parameterLength) memcpy(payload + 10, parameters, parameterLength);
    return BuildMessage(channel, 0x7e,
        static_cast<uint8_t>((payloadLength >> 7) & 0x7f),
        static_cast<uint8_t>(payloadLength & 0x7f),
        payload, payloadLength, message, capacity, written);
}
{
    if (memory >= 4 || result == 0 || !m_Loaded[memory]) return false;
    *result = m_Memories[memory];
    return true;
}

bool CTX81ZSysEx::TEffectMemoryBank::IsLoaded(unsigned memory) const
{
    return memory < 4 && m_Loaded[memory];
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseSystemSetup(
    const uint8_t *message, size_t length, TSystemSetup *setup)
{
    if (!setup) return ResultNull;
    static const char magic[11] = "LM..8976S0";
    const uint8_t *payload = 0;
    TResult result = ValidateBulk(message, length, 0x7e, SystemSetupSize + 10,
        0x00, 0x25, magic, 0, &payload);
    if (result != ResultOK) return result;

    const uint8_t *data = payload + 10;
    if (data[1] > 16 || data[2] > 15 || data[3] > 2
        || data[4] > 17 || data[5] > 17 || data[6] > 2
        || data[7] > 1 || data[8] > 1 || data[9] > 1 || data[10] > 1)
        return ResultDataByte;
    for (unsigned i = 0; i < 16; ++i)
        if (data[11 + i] < 32) return ResultDataByte;

    setup->MasterTune = data[0];
    setup->BasicReceiveChannel = data[1];
    setup->TransmitChannel = data[2];
    setup->ProgramChangeSwitch = data[3];
    setup->ControllerChangeSwitch = data[4];
    setup->PitchBendSwitch = data[5];
    setup->NoteSwitch = data[6];
    setup->SysExEnable = data[7];
    setup->MemoryProtect = data[8];
    setup->Combine = data[9];
    setup->AftertouchEnable = data[10];
    memcpy(setup->DeviceID, data + 11, sizeof(setup->DeviceID));
    return ResultOK;
}

bool CTX81ZSysEx::MatchesBasicReceiveChannel(uint8_t basicReceiveChannel, uint8_t messageChannel)
{
    return basicReceiveChannel <= 16 && messageChannel <= 15
        && (basicReceiveChannel == 16 || basicReceiveChannel == messageChannel);
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseProgramChangeTable(
    const uint8_t *message, size_t length, uint8_t table[ProgramChangeTableSize])
{
    if (!table) return ResultNull;
    static const char magic[11] = "LM  8976S1";
    const uint8_t *payload = 0;
    // Ten-byte Yamaha LM identifier followed by 128 pairs: high-bit flag, low 7 bits.
    TResult result = ValidateBulk(message, length, 0x7e, 266, 0x02, 0x0a,
        magic, 0, &payload);
    if (result != ResultOK) return result;

    const uint8_t *packed = payload + 10;
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
    {
        const uint8_t highBit = packed[i * 2];
        if (highBit > 1) return ResultDataByte;
        table[i] = static_cast<uint8_t>((highBit << 7) | packed[i * 2 + 1]);
    }
    return ResultOK;
}


CTX81ZSysEx::TResult CTX81ZSysEx::ParseEffectParameterChange(
    const uint8_t *message, size_t length, TEffectParameterChange *change)
{
    if (message == 0 || change == 0) return ResultNull;
    if (length != 8) return ResultLength;
    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x10 || message[3] != 0x20
        || message[7] != 0xf7)
        return ResultHeader;
    if (message[5] > 54 || message[6] > 0x7f) return ResultDataByte;

    unsigned group;
    switch (message[4])
    {
    case 124: group = 0; break; // EFG1
    case 120: group = 1; break; // EFG2
    case 121: group = 2; break; // EFG3
    case 122: group = 3; break; // EFG4
    default: return ResultHeader;
    }
    TEffectParameterChange parsed = {
        static_cast<uint8_t>(message[2] & 0x0f),
        static_cast<uint8_t>(group), message[5], message[6]
    };
    *change = parsed;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::ParseSystemParameterChange(
    const uint8_t *message, size_t length, TSystemParameterChange *change)
{
    if (!message || !change) return ResultNull;
    if (length != 8) return ResultLength;
    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x10 || message[3] != 0x20
        || message[4] != 0x7b || message[7] != 0xf7)
        return ResultHeader;
    if (message[5] > 26 || message[6] > 0x7f)
        return ResultDataByte;
    change->Channel = message[2] & 0x0f;
    change->Parameter = message[5];
    change->Data = message[6];
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemParameterChange(
    uint8_t channel, uint8_t parameter, uint8_t data,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!message || !written) return ResultNull;
    if (capacity < 8) return ResultCapacity;
    if (channel > 15 || parameter > 26 || data > 0x7f)
        return ResultDataByte;
    message[0] = 0xf0;
    message[1] = 0x43;
    message[2] = static_cast<uint8_t>(0x10 | channel);
    message[3] = 0x20; // Group 4, subgroup 0.
    message[4] = 0x7b; // System Parameter Change.
    message[5] = parameter;
    message[6] = data;
    message[7] = 0xf7;
    *written = 8;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningOctave(
    const uint8_t data[MicroTuningOctaveSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE0";
    return BuildUniversalEdit(magic, data, MicroTuningOctaveSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningFull(
    const uint8_t data[MicroTuningFullSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE1";
    return BuildUniversalEdit(magic, data, MicroTuningFullSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildEffectGroup(
    unsigned group, const uint8_t data[EffectGroupSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (group > 3) return ResultHeader;
    char magic[11] = "LM  8976S2";
    magic[9] = static_cast<char>('2' + group);
    return BuildUniversalEdit(magic, data, EffectGroupSize,
        channel, message, capacity, written);
}


CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemSetup(
    const TSystemSetup *setup, uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!setup) return ResultNull;
    if (setup->BasicReceiveChannel > 16 || setup->TransmitChannel > 15
        || setup->ProgramChangeSwitch > 2 || setup->ControllerChangeSwitch > 17
        || setup->PitchBendSwitch > 17 || setup->NoteSwitch > 2
        || setup->SysExEnable > 1 || setup->MemoryProtect > 1
        || setup->Combine > 1 || setup->AftertouchEnable > 1)
        return ResultDataByte;
    uint8_t data[SystemSetupSize];
    data[0] = setup->MasterTune;
    data[1] = setup->BasicReceiveChannel;
    data[2] = setup->TransmitChannel;
    data[3] = setup->ProgramChangeSwitch;
    data[4] = setup->ControllerChangeSwitch;
    data[5] = setup->PitchBendSwitch;
    data[6] = setup->NoteSwitch;
    data[7] = setup->SysExEnable;
    data[8] = setup->MemoryProtect;
    data[9] = setup->Combine;
    data[10] = setup->AftertouchEnable;
    memcpy(data + 11, setup->DeviceID, sizeof(setup->DeviceID));
    for (unsigned i = 0; i < 16; ++i)
        if (data[11 + i] < 32 || data[11 + i] > 127) return ResultDataByte;
    static const char magic[11] = "LM..8976S0";
    return BuildUniversalEdit(magic, data, sizeof(data),
        channel, message, capacity, written);
}

CTX81ZSysEx::TProgramChangeTable::TProgramChangeTable()
{
    Reset();
}

void CTX81ZSysEx::TProgramChangeTable::Reset()
{
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
        m_Entries[i] = static_cast<uint8_t>(i);
}

bool CTX81ZSysEx::TProgramChangeTable::Load(const uint8_t *message, size_t length)
{
    uint8_t candidate[ProgramChangeTableSize];
    if (ParseProgramChangeTable(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Entries, candidate, sizeof(m_Entries));
    return true;
}

bool CTX81ZSysEx::TProgramChangeTable::Get(unsigned program, uint8_t *target) const
{
    if (program >= ProgramChangeTableSize || !target)
        return false;
    *target = m_Entries[program];
    return true;
}

CTX81ZSysEx::TUserMicroTuning::TUserMicroTuning()
{
    Reset();
}

void CTX81ZSysEx::TUserMicroTuning::Reset()
{
    memset(m_Octave, 0, sizeof(m_Octave));
    memset(m_Full, 0, sizeof(m_Full));
    m_OctaveLoaded = false;
    m_FullLoaded = false;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadOctave(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningOctaveSize];
    if (ParseMicroTuningOctave(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Octave, candidate, sizeof(m_Octave));
    m_OctaveLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadFull(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningFullSize];
    if (ParseMicroTuningFull(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Full, candidate, sizeof(m_Full));
    m_FullLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetOctaveEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_OctaveLoaded || key >= 12 || !entry)
        return false;
    entry->EncodedSemitone = m_Octave[key * 2];
    entry->Fraction = m_Octave[key * 2 + 1];
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetFullEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_FullLoaded || key >= 128 || !entry)
        return false;
    entry->EncodedSemitone = m_Full[key * 2];
    entry->Fraction = m_Full[key * 2 + 1];
    return true;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildProgramChangeTable(
    const uint8_t table[ProgramChangeTableSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!table) return ResultNull;
    uint8_t packed[ProgramChangeTableSize * 2];
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
    {
        packed[i * 2] = static_cast<uint8_t>((table[i] >> 7) & 1);
        packed[i * 2 + 1] = static_cast<uint8_t>(table[i] & 0x7f);
    }
    static const char magic[11] = "LM  8976S1";
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

static CTX81ZSysEx::TResult BuildMessage(
    uint8_t channel, uint8_t format, uint8_t sizeHigh, uint8_t sizeLow,
    const uint8_t *payload, size_t payloadLength,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!payload || !message || !written || channel > 15) return CTX81ZSysEx::ResultNull;
    const size_t total = payloadLength + 8;
    if (capacity < total) return CTX81ZSysEx::ResultCapacity;
    for (size_t i = 0; i < payloadLength; ++i)
        if (payload[i] & 0x80) return CTX81ZSysEx::ResultDataByte;
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = format; message[4] = sizeHigh; message[5] = sizeLow;
    memcpy(message + 6, payload, payloadLength);
    message[6 + payloadLength] = CTX81ZSysEx::CalculateChecksum(payload, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return CTX81ZSysEx::ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceBank(
    const TVoiceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank) return ResultNull;
    for (unsigned voice = 0; voice < VoicesPerBank; ++voice)
        for (unsigned i = 67; i <= 72; ++i)
            if (bank->Voice[voice][i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x04, 0x20, 0x00,
        &bank->Voice[0][0], sizeof(bank->Voice), message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceEdit(
    const uint8_t *voice93, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!voice93) return ResultNull;
    for (unsigned i = 87; i < 93; ++i) if (voice93[i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x03, 0x00, 0x5d,
        voice93, VoiceEditSize, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceBank(
    const TPerformanceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank || !message || !written || channel > 15) return ResultNull;
    const size_t payloadLength = 10 + sizeof(bank->Performance);
    const size_t total = payloadLength + 8;
    if (capacity < total) return ResultCapacity;
    static const char magic[11] = "LM  8976PM";
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = 0x7e; message[4] = 0x13; message[5] = 0x0a;
    memcpy(message + 6, magic, 10);
    const uint8_t *data = &bank->Performance[0][0];
    for (size_t i = 0; i < sizeof(bank->Performance); ++i)
    {
        if (data[i] & 0x80) return ResultDataByte;
        message[16 + i] = data[i];
    }
    message[6 + payloadLength] = CalculateChecksum(message + 6, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceEdit(
    const uint8_t *performance110, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (performance110 == 0) return ResultNull;
    static const char magic[11] = "LM  8976PE";
    // In-memory PCED stores the complete 0..159 voice target in byte +2;
    // byte +1 is zero. Yamaha's 7-bit wire format moves target bit 7 into
    // byte +1 bit 0 (the inverse of firmware C_D830).
    uint8_t packed[PerformanceEditSize];
    memcpy(packed, performance110, sizeof(packed));
    for (unsigned part = 0; part < 8; ++part)
    {
        const unsigned offset = part * 12;
        if (packed[offset + 1] != 0 || packed[offset + 2] > 159)
            return ResultDataByte;
        const uint8_t voiceTarget = packed[offset + 2];
        packed[offset + 1] = voiceTarget >> 7;
        packed[offset + 2] = voiceTarget & 0x7f;
    }
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildUniversalEdit(
    const char *magic10, const uint8_t *parameters, size_t parameterLength,
    uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!magic10 || (!parameters && parameterLength != 0)) return ResultNull;
    if (parameterLength > 0x3fff - 10) return ResultLength;
    const size_t payloadLength = parameterLength + 10;
    uint8_t payload[10 + 256];
    if (parameterLength > 256) return ResultLength;
    memcpy(payload, magic10, 10);
    if (parameterLength) memcpy(payload + 10, parameters, parameterLength);
    return BuildMessage(channel, 0x7e,
        static_cast<uint8_t>((payloadLength >> 7) & 0x7f),
        static_cast<uint8_t>(payloadLength & 0x7f),
        payload, payloadLength, message, capacity, written);
}

    const uint8_t *message, size_t length, TSystemParameterChange *change)
{
    if (!message || !change) return ResultNull;
    if (length != 8) return ResultLength;
    if (message[0] != 0xf0 || message[1] != 0x43
        || (message[2] & 0xf0) != 0x10 || message[3] != 0x20
        || message[4] != 0x7b || message[7] != 0xf7)
        return ResultHeader;
    if (message[5] > 26 || message[6] > 0x7f)
        return ResultDataByte;
    change->Channel = message[2] & 0x0f;
    change->Parameter = message[5];
    change->Data = message[6];
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemParameterChange(
    uint8_t channel, uint8_t parameter, uint8_t data,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!message || !written) return ResultNull;
    if (capacity < 8) return ResultCapacity;
    if (channel > 15 || parameter > 26 || data > 0x7f)
        return ResultDataByte;
    message[0] = 0xf0;
    message[1] = 0x43;
    message[2] = static_cast<uint8_t>(0x10 | channel);
    message[3] = 0x20; // Group 4, subgroup 0.
    message[4] = 0x7b; // System Parameter Change.
    message[5] = parameter;
    message[6] = data;
    message[7] = 0xf7;
    *written = 8;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningOctave(
    const uint8_t data[MicroTuningOctaveSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE0";
    return BuildUniversalEdit(magic, data, MicroTuningOctaveSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildMicroTuningFull(
    const uint8_t data[MicroTuningFullSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    static const char magic[11] = "LM  MCRTE1";
    return BuildUniversalEdit(magic, data, MicroTuningFullSize,
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildEffectGroup(
    unsigned group, const uint8_t data[EffectGroupSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (group > 3) return ResultHeader;
    char magic[11] = "LM  8976S2";
    magic[9] = static_cast<char>('2' + group);
    return BuildUniversalEdit(magic, data, EffectGroupSize,
        channel, message, capacity, written);
}


CTX81ZSysEx::TResult CTX81ZSysEx::BuildSystemSetup(
    const TSystemSetup *setup, uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!setup) return ResultNull;
    if (setup->BasicReceiveChannel > 16 || setup->TransmitChannel > 15
        || setup->ProgramChangeSwitch > 2 || setup->ControllerChangeSwitch > 17
        || setup->PitchBendSwitch > 17 || setup->NoteSwitch > 2
        || setup->SysExEnable > 1 || setup->MemoryProtect > 1
        || setup->Combine > 1 || setup->AftertouchEnable > 1)
        return ResultDataByte;
    uint8_t data[SystemSetupSize];
    data[0] = setup->MasterTune;
    data[1] = setup->BasicReceiveChannel;
    data[2] = setup->TransmitChannel;
    data[3] = setup->ProgramChangeSwitch;
    data[4] = setup->ControllerChangeSwitch;
    data[5] = setup->PitchBendSwitch;
    data[6] = setup->NoteSwitch;
    data[7] = setup->SysExEnable;
    data[8] = setup->MemoryProtect;
    data[9] = setup->Combine;
    data[10] = setup->AftertouchEnable;
    memcpy(data + 11, setup->DeviceID, sizeof(setup->DeviceID));
    for (unsigned i = 0; i < 16; ++i)
        if (data[11 + i] < 32 || data[11 + i] > 127) return ResultDataByte;
    static const char magic[11] = "LM..8976S0";
    return BuildUniversalEdit(magic, data, sizeof(data),
        channel, message, capacity, written);
}

CTX81ZSysEx::TProgramChangeTable::TProgramChangeTable()
{
    Reset();
}

void CTX81ZSysEx::TProgramChangeTable::Reset()
{
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
        m_Entries[i] = static_cast<uint8_t>(i);
}

bool CTX81ZSysEx::TProgramChangeTable::Load(const uint8_t *message, size_t length)
{
    uint8_t candidate[ProgramChangeTableSize];
    if (ParseProgramChangeTable(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Entries, candidate, sizeof(m_Entries));
    return true;
}

bool CTX81ZSysEx::TProgramChangeTable::Get(unsigned program, uint8_t *target) const
{
    if (program >= ProgramChangeTableSize || !target)
        return false;
    *target = m_Entries[program];
    return true;
}

CTX81ZSysEx::TUserMicroTuning::TUserMicroTuning()
{
    Reset();
}

void CTX81ZSysEx::TUserMicroTuning::Reset()
{
    memset(m_Octave, 0, sizeof(m_Octave));
    memset(m_Full, 0, sizeof(m_Full));
    m_OctaveLoaded = false;
    m_FullLoaded = false;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadOctave(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningOctaveSize];
    if (ParseMicroTuningOctave(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Octave, candidate, sizeof(m_Octave));
    m_OctaveLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::LoadFull(
    const uint8_t *message, size_t length)
{
    uint8_t candidate[MicroTuningFullSize];
    if (ParseMicroTuningFull(message, length, candidate) != ResultOK)
        return false;
    memcpy(m_Full, candidate, sizeof(m_Full));
    m_FullLoaded = true;
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetOctaveEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_OctaveLoaded || key >= 12 || !entry)
        return false;
    entry->EncodedSemitone = m_Octave[key * 2];
    entry->Fraction = m_Octave[key * 2 + 1];
    return true;
}

bool CTX81ZSysEx::TUserMicroTuning::GetFullEntry(
    unsigned key, TEntry *entry) const
{
    if (!m_FullLoaded || key >= 128 || !entry)
        return false;
    entry->EncodedSemitone = m_Full[key * 2];
    entry->Fraction = m_Full[key * 2 + 1];
    return true;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildProgramChangeTable(
    const uint8_t table[ProgramChangeTableSize], uint8_t channel,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!table) return ResultNull;
    uint8_t packed[ProgramChangeTableSize * 2];
    for (unsigned i = 0; i < ProgramChangeTableSize; ++i)
    {
        packed[i * 2] = static_cast<uint8_t>((table[i] >> 7) & 1);
        packed[i * 2 + 1] = static_cast<uint8_t>(table[i] & 0x7f);
    }
    static const char magic[11] = "LM  8976S1";
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

static CTX81ZSysEx::TResult BuildMessage(
    uint8_t channel, uint8_t format, uint8_t sizeHigh, uint8_t sizeLow,
    const uint8_t *payload, size_t payloadLength,
    uint8_t *message, size_t capacity, size_t *written)
{
    if (!payload || !message || !written || channel > 15) return CTX81ZSysEx::ResultNull;
    const size_t total = payloadLength + 8;
    if (capacity < total) return CTX81ZSysEx::ResultCapacity;
    for (size_t i = 0; i < payloadLength; ++i)
        if (payload[i] & 0x80) return CTX81ZSysEx::ResultDataByte;
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = format; message[4] = sizeHigh; message[5] = sizeLow;
    memcpy(message + 6, payload, payloadLength);
    message[6 + payloadLength] = CTX81ZSysEx::CalculateChecksum(payload, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return CTX81ZSysEx::ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceBank(
    const TVoiceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank) return ResultNull;
    for (unsigned voice = 0; voice < VoicesPerBank; ++voice)
        for (unsigned i = 67; i <= 72; ++i)
            if (bank->Voice[voice][i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x04, 0x20, 0x00,
        &bank->Voice[0][0], sizeof(bank->Voice), message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildVoiceEdit(
    const uint8_t *voice93, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!voice93) return ResultNull;
    for (unsigned i = 87; i < 93; ++i) if (voice93[i] > 99) return ResultDataByte;
    return BuildMessage(channel, 0x03, 0x00, 0x5d,
        voice93, VoiceEditSize, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceBank(
    const TPerformanceBank *bank, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!bank || !message || !written || channel > 15) return ResultNull;
    const size_t payloadLength = 10 + sizeof(bank->Performance);
    const size_t total = payloadLength + 8;
    if (capacity < total) return ResultCapacity;
    static const char magic[11] = "LM  8976PM";
    message[0] = 0xf0; message[1] = 0x43; message[2] = channel;
    message[3] = 0x7e; message[4] = 0x13; message[5] = 0x0a;
    memcpy(message + 6, magic, 10);
    const uint8_t *data = &bank->Performance[0][0];
    for (size_t i = 0; i < sizeof(bank->Performance); ++i)
    {
        if (data[i] & 0x80) return ResultDataByte;
        message[16 + i] = data[i];
    }
    message[6 + payloadLength] = CalculateChecksum(message + 6, payloadLength);
    message[7 + payloadLength] = 0xf7;
    *written = total;
    return ResultOK;
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildPerformanceEdit(
    const uint8_t *performance110, uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (performance110 == 0) return ResultNull;
    static const char magic[11] = "LM  8976PE";
    // In-memory PCED stores the complete 0..159 voice target in byte +2;
    // byte +1 is zero. Yamaha's 7-bit wire format moves target bit 7 into
    // byte +1 bit 0 (the inverse of firmware C_D830).
    uint8_t packed[PerformanceEditSize];
    memcpy(packed, performance110, sizeof(packed));
    for (unsigned part = 0; part < 8; ++part)
    {
        const unsigned offset = part * 12;
        if (packed[offset + 1] != 0 || packed[offset + 2] > 159)
            return ResultDataByte;
        const uint8_t voiceTarget = packed[offset + 2];
        packed[offset + 1] = voiceTarget >> 7;
        packed[offset + 2] = voiceTarget & 0x7f;
    }
    return BuildUniversalEdit(magic, packed, sizeof(packed),
        channel, message, capacity, written);
}

CTX81ZSysEx::TResult CTX81ZSysEx::BuildUniversalEdit(
    const char *magic10, const uint8_t *parameters, size_t parameterLength,
    uint8_t channel, uint8_t *message, size_t capacity, size_t *written)
{
    if (!magic10 || (!parameters && parameterLength != 0)) return ResultNull;
    if (parameterLength > 0x3fff - 10) return ResultLength;
    const size_t payloadLength = parameterLength + 10;
    uint8_t payload[10 + 256];
    if (parameterLength > 256) return ResultLength;
    memcpy(payload, magic10, 10);
    if (parameterLength) memcpy(payload + 10, parameters, parameterLength);
    return BuildMessage(channel, 0x7e,
        static_cast<uint8_t>((payloadLength >> 7) & 0x7f),
        static_cast<uint8_t>(payloadLength & 0x7f),
        payload, payloadLength, message, capacity, written);
}

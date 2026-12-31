//
// tx81zperformance.cpp
//
// Native TX81Z/DX11 PCED and PMEM performance data model.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zperformance.h"
#include <string.h>

CTX81ZPerformance::CTX81ZPerformance()
{
    memset(m_Data, 0, sizeof(m_Data));
    for (unsigned part = 0; part < PartCount; ++part)
    {
        m_Data[part * ParametersPerPart] = 1;
        m_Data[part * ParametersPerPart + 3] = static_cast<uint8_t>(part);
        m_Data[part * ParametersPerPart + 5] = 127;
        m_Data[part * ParametersPerPart + 6] = 7;
        m_Data[part * ParametersPerPart + 7] = 24;
        m_Data[part * ParametersPerPart + 8] = 99;
        m_Data[part * ParametersPerPart + 9] = 1;
        m_Data[part * ParametersPerPart + 10] = part == 0 ? 1 : 0;
    }
    memset(m_Data + GlobalOffset + 4, ' ', 10);
}

bool CTX81ZPerformance::ValidatePart(const TPart &p)
{
    const unsigned combinedVoice = p.VoiceNumberMSB * 128u + p.VoiceNumber;
    return p.MaxNotes <= 15 && p.VoiceNumberMSB <= 1 && combinedVoice <= 159
        && p.ReceiveChannel <= 16 && p.LowNote <= 127 && p.HighNote <= 127
        && p.LowNote <= p.HighNote && p.Detune <= 14 && p.NoteShift <= 48
        && p.Volume <= 99 && p.OutputAssign <= 3 && p.LFOSelect <= 3
        && p.MicroTuneEnable <= 1;
}

bool CTX81ZPerformance::ValidateGlobals(const TGlobals &g)
{
    // DX11 has four memories for each of its three effect types:
    // 0 = off; within each memory: 1 = Delay, 2 = Pan, 3 = Chord.
    if (g.MicroTuneTable > 12 || g.AssignMode > 1
        || g.EffectSelect > 12 || g.Key > 11)
        return false;
    for (unsigned i = 0; i < 10; ++i)
        if (static_cast<unsigned char>(g.Name[i]) < 32 || static_cast<unsigned char>(g.Name[i]) > 127)
            return false;
    return true;
}

void CTX81ZPerformance::DecodePart(const uint8_t *d, TPart *p)
{
    p->MaxNotes = d[0];
    // The PCED voice target is one raw 0..159 byte at offset +2. Its high
    // bit is exposed as the separate VoiceNumberMSB field in the model.
    p->VoiceNumberMSB = d[2] >> 7; p->VoiceNumber = d[2] & 0x7f;
    p->ReceiveChannel = d[3]; p->LowNote = d[4]; p->HighNote = d[5];
    p->Detune = d[6]; p->NoteShift = d[7]; p->Volume = d[8];
    p->OutputAssign = d[9]; p->LFOSelect = d[10]; p->MicroTuneEnable = d[11];
}

void CTX81ZPerformance::EncodePart(const TPart &p, uint8_t *d)
{
    d[0] = p.MaxNotes; d[1] = 0;
    d[2] = static_cast<uint8_t>((p.VoiceNumberMSB << 7) | p.VoiceNumber);
    d[3] = p.ReceiveChannel; d[4] = p.LowNote; d[5] = p.HighNote;
    d[6] = p.Detune; d[7] = p.NoteShift; d[8] = p.Volume;
    d[9] = p.OutputAssign; d[10] = p.LFOSelect; d[11] = p.MicroTuneEnable;
}

bool CTX81ZPerformance::LoadPCED(const uint8_t data[DataSize])
{
    if (data == 0) return false;
    // PCED's internal representation stores the complete 0..159 voice
    // target in each part's byte +2. Byte +1 is clamped to zero by firmware.
    for (unsigned part = 0; part < PartCount; ++part)
    {
        const unsigned offset = part * ParametersPerPart;
        for (unsigned field = 0; field < ParametersPerPart; ++field)
        {
            const uint8_t value = data[offset + field];
            if (field == 1)
            {
                if (value != 0) return false;
            }
            else if (field == 2)
            {
                if (value > 159) return false;
            }
            else if (value & 0x80) return false;
        }
    }
    for (unsigned i = GlobalOffset; i < DataSize; ++i)
        if (data[i] & 0x80) return false;

    unsigned totalMaxNotes = 0;
    for (unsigned i = 0; i < PartCount; ++i)
    {
        TPart part;
        DecodePart(data + i * ParametersPerPart, &part);
        if (!ValidatePart(part)) return false;
        totalMaxNotes += part.MaxNotes;
    }
    if (totalMaxNotes > 32) return false;

    TGlobals globals;
    globals.MicroTuneTable = data[96]; globals.AssignMode = data[97];
    globals.EffectSelect = data[98]; globals.Key = data[99];
    memcpy(globals.Name, data + 100, 10); globals.Name[10] = '\0';
    if (!ValidateGlobals(globals)) return false;
    memcpy(m_Data, data, DataSize);
    return true;
}

bool CTX81ZPerformance::GetPart(unsigned part, TPart *result) const
{
    if (part >= PartCount || result == 0) return false;
    DecodePart(m_Data + part * ParametersPerPart, result);
    return true;
}

bool CTX81ZPerformance::SetPart(unsigned part, const TPart *value)
{
    if (part >= PartCount || value == 0 || !ValidatePart(*value)) return false;
    EncodePart(*value, m_Data + part * ParametersPerPart);
    return true;
}

bool CTX81ZPerformance::GetGlobals(TGlobals *result) const
{
    if (result == 0) return false;
    result->MicroTuneTable = m_Data[96]; result->AssignMode = m_Data[97];
    result->EffectSelect = m_Data[98]; result->Key = m_Data[99];
    memcpy(result->Name, m_Data + 100, 10); result->Name[10] = '\0';
    return true;
}

bool CTX81ZPerformance::SetGlobals(const TGlobals *value)
{
    if (value == 0 || !ValidateGlobals(*value)) return false;
    m_Data[96] = value->MicroTuneTable; m_Data[97] = value->AssignMode;
    m_Data[98] = value->EffectSelect; m_Data[99] = value->Key;
    memcpy(m_Data + 100, value->Name, 10);
    return true;
}

bool CTX81ZPerformance::ExportPCED(uint8_t data[DataSize]) const
{
    if (data == 0) return false;
    memcpy(data, m_Data, DataSize);
    return true;
}

bool CTX81ZPerformance::LoadPMEM(const uint8_t data[PerformanceMemorySize])
{
    if (data == 0) return false;
    uint8_t pced[DataSize];
    memset(pced, 0, sizeof(pced));
    for (unsigned part = 0; part < PartCount; ++part)
    {
        const uint8_t *src = data + part * 8;
        uint8_t *dst = pced + part * ParametersPerPart;
        for (unsigned i = 0; i < 8; ++i) if (src[i] & 0x80) return false;
        if (src[5] & 0x70) return false; // Reserved upper bits in packed DETUNE byte.
        dst[0] = src[0] & 0x0f;
        dst[1] = 0;
        dst[2] = static_cast<uint8_t>(((src[0] >> 4) & 0x01) << 7)
            | (src[1] & 0x7f);
        dst[3] = src[2] & 0x1f;
        dst[4] = src[3] & 0x7f;
        dst[5] = src[4] & 0x7f;
        dst[6] = src[5] & 0x0f;
        dst[7] = src[6] & 0x3f;
        dst[8] = src[7] & 0x7f;
        dst[9] = (src[0] >> 5) & 0x03;
        dst[10] = (src[2] >> 5) & 0x03;
        dst[11] = (src[6] >> 6) & 0x01;
    }

    // DX11 PMEM packs the microtuning table and EFSEL2 into byte 64.
    // Byte 65 carries ASSIGN, EFSEL1 and KEY. EFSEL1 is 0 (off) or
    // 1..3 (Delay/Pan/Chord); EFSEL2 selects one of four memories.
    if ((data[64] & 0xc0) || (data[65] & 0x80)) return false;
    unsigned effect2 = (data[64] >> 4) & 0x03;
    const unsigned effect1 = (data[65] >> 1) & 0x03;
    // Yamaha DX11 service-manual note 1: EFSEL2=1..3 with EFSEL1=0
    // is normalized to Off (EFSEL2=0, EFSEL1=0), not rejected.
    if (effect1 == 0) effect2 = 0;
    pced[96] = data[64] & 0x0f;
    pced[97] = data[65] & 0x01;
    pced[98] = static_cast<uint8_t>(effect2 * 3u + effect1);
    pced[99] = (data[65] >> 3) & 0x0f;
    for (unsigned i = 0; i < 10; ++i)
    {
        if (data[66 + i] < 32 || data[66 + i] > 127) return false;
        pced[100 + i] = data[66 + i];
    }
    return LoadPCED(pced);
}

bool CTX81ZPerformance::ExportPMEM(uint8_t data[PerformanceMemorySize]) const
{
    if (data == 0 || !HasValidVoiceBudget()) return false;
    memset(data, 0, PerformanceMemorySize);
    for (unsigned part = 0; part < PartCount; ++part)
    {
        TPart p;
        if (!GetPart(part, &p) || !ValidatePart(p)) return false;
        uint8_t *dst = data + part * 8;
        dst[0] = static_cast<uint8_t>((p.OutputAssign << 5) | (p.VoiceNumberMSB << 4) | p.MaxNotes);
        dst[1] = p.VoiceNumber;
        dst[2] = static_cast<uint8_t>((p.LFOSelect << 5) | p.ReceiveChannel);
        dst[3] = p.LowNote;
        dst[4] = p.HighNote;
        dst[5] = p.Detune;
        dst[6] = static_cast<uint8_t>((p.MicroTuneEnable << 6) | p.NoteShift);
        dst[7] = p.Volume;
    }

    TGlobals globals;
    if (!GetGlobals(&globals) || !ValidateGlobals(globals)) return false;
    unsigned effect2 = 0;
    unsigned effect1 = 0;
    if (globals.EffectSelect != 0)
    {
        effect2 = (globals.EffectSelect - 1u) / 3u;
        effect1 = ((globals.EffectSelect - 1u) % 3u) + 1u;
    }
    data[64] = static_cast<uint8_t>((effect2 << 4) | globals.MicroTuneTable);
    data[65] = static_cast<uint8_t>((globals.Key << 3) | (effect1 << 1) | globals.AssignMode);
    memcpy(data + 66, globals.Name, 10);
    return true;
}

unsigned CTX81ZPerformance::GetTotalMaxNotes() const
{
    unsigned total = 0;
    for (unsigned i = 0; i < PartCount; ++i) total += m_Data[i * ParametersPerPart];
    return total;
}

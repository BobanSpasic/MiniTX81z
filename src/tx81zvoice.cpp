//
// tx81zvoice.cpp
//
// Native TX81Z VMEM voice record accessors.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zvoice.h"
#include "tx81zvoiceext.h"
#include <string.h>

CTX81ZVoice::CTX81ZVoice() { Clear(); }

CTX81ZVoice::CTX81ZVoice(const uint8_t *data)
{
    if (!Load(data)) Clear();
}

bool CTX81ZVoice::Load(const uint8_t *data)
{
    if (data == 0) return false;
    for (unsigned i = 0; i < DataSize; ++i)
        if (data[i] & 0x80) return false;
    memcpy(m_Data, data, DataSize);
    return true;
}


bool CTX81ZVoice::LoadVCED(const uint8_t *data)
{
    if (data == 0) return false;
    for (unsigned i = 0; i < VCEDSize; ++i) if (data[i] & 0x80) return false;
    uint8_t temp[DataSize];
    // A VCED dump does not contain the supplementary ACED/ACED2/ACED3
    // groups. Preserve those fields when replacing the main edit buffer.
    memcpy(temp, m_Data, DataSize);
    static const uint8_t operatorOffsets[4] = { 0, 10, 20, 30 }; // OP4, OP2, OP3, OP1
    uint8_t levelScalingSigns[4];
    for (unsigned op = 0; op < 4; ++op)
        levelScalingSigns[op] = static_cast<uint8_t>(temp[operatorOffsets[op] + 9] & 0x40);
    memset(temp, 0, 73);
    for (unsigned op = 0; op < 4; ++op)
    {
        const uint8_t *src = data + op * 13;
        uint8_t *dst = temp + operatorOffsets[op];
        if (src[0] > 31 || src[1] > 31 || src[2] > 31
            || src[3] > 15 || src[4] > 15 || src[5] > 99
            || src[6] > 3 || src[7] > 7 || src[8] > 1
            || src[9] > 14 || src[10] > 99 || src[11] > 63 || src[12] > 6)
            return false;
        dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2];
        dst[3] = src[3]; dst[4] = src[4]; dst[5] = src[5];
        dst[7] = src[10]; dst[8] = src[11];
        dst[9] = static_cast<uint8_t>(levelScalingSigns[op] | ((src[9] > 7 ? 1u : 0u) << 5) | (src[6] << 3) | src[12]);
        dst[6] = static_cast<uint8_t>((src[8] << 6) | (src[7] << 3) | (src[9] > 7 ? (15 - src[9]) : src[9]));
    }
    if (data[52] > 7 || data[53] > 7 || data[54] > 99 || data[55] > 99
        || data[56] > 99 || data[57] > 99 || data[58] > 1 || data[59] > 3
        || data[60] > 7 || data[61] > 3 || data[62] > 48 || data[63] > 1
        || data[64] > 12 || data[65] > 1 || data[66] > 99 || data[67] > 99
        || data[68] > 1 || data[69] > 1 || data[70] > 1
        || data[71] > 99 || data[72] > 99 || data[73] > 99
        || data[74] > 99 || data[75] > 99 || data[76] > 99)
        return false;
    for (unsigned i = 77; i <= 86; ++i)
        if (data[i] < 32 || data[i] > 127) return false;

    temp[40] = static_cast<uint8_t>((data[58] << 6) | (data[53] << 3) | data[52]);
    temp[41] = data[54]; temp[42] = data[55]; temp[43] = data[56]; temp[44] = data[57];
    temp[45] = static_cast<uint8_t>((data[60] << 4) | (data[61] << 2) | data[59]);
    temp[46] = data[62]; temp[47] = data[64];
    temp[48] = static_cast<uint8_t>((data[70] << 4) | (data[63] << 3)
             | (data[68] << 2) | (data[69] << 1) | data[65]);
    temp[49] = data[66]; temp[50] = data[67];
    temp[51] = data[71]; temp[52] = data[72];
    temp[53] = data[73]; temp[54] = data[74];
    temp[55] = data[75]; temp[56] = data[76];
    memcpy(temp + 57, data + 77, 10);
    // DX11 extends the common VCED payload with its six PEG parameters.
    for (unsigned i = 87; i < 93; ++i) if (data[i] > 99) return false;
    memcpy(temp + 67, data + 87, 6);
    memcpy(m_Data, temp, DataSize); // VCED reception resets the ACED edit buffer.
    return true;
}

bool CTX81ZVoice::ExportVCED(uint8_t *data) const
{
    if (data == 0) return false;
    memset(data, 0, VCEDSize);
    static const uint8_t operatorOffsets[4] = { 0, 10, 20, 30 }; // OP4, OP2, OP3, OP1
    for (unsigned op = 0; op < 4; ++op)
    {
        const uint8_t *src = m_Data + operatorOffsets[op];
        uint8_t *dst = data + op * 13;
        dst[0] = src[0] & 0x1f; dst[1] = src[1] & 0x1f; dst[2] = src[2] & 0x1f;
        dst[3] = src[3] & 0x0f; dst[4] = src[4] & 0x0f; dst[5] = src[5];
        dst[6] = (src[9] >> 3) & 0x03; dst[7] = (src[6] >> 3) & 0x07;
        dst[8] = (src[6] >> 6) & 0x01; dst[9] = ((src[9] >> 5) & 1) ? static_cast<uint8_t>(15 - (src[6] & 0x07)) : static_cast<uint8_t>(src[6] & 0x07);
        dst[10] = src[7]; dst[11] = src[8] & 0x3f; dst[12] = src[9] & 0x07;
    }
    data[52] = m_Data[40] & 0x07; data[53] = (m_Data[40] >> 3) & 0x07;
    data[54] = m_Data[41]; data[55] = m_Data[42]; data[56] = m_Data[43]; data[57] = m_Data[44];
    data[58] = (m_Data[40] >> 6) & 0x01; data[59] = m_Data[45] & 0x03;
    data[60] = (m_Data[45] >> 4) & 0x07; data[61] = (m_Data[45] >> 2) & 0x03;
    data[62] = m_Data[46]; data[63] = (m_Data[48] >> 3) & 0x01;
    data[64] = m_Data[47]; data[65] = m_Data[48] & 0x01;
    data[66] = m_Data[49]; data[67] = m_Data[50];
    data[68] = (m_Data[48] >> 2) & 0x01; data[69] = (m_Data[48] >> 1) & 0x01;
    data[70] = (m_Data[48] >> 4) & 0x01;
    data[71] = m_Data[51]; data[72] = m_Data[52]; data[73] = m_Data[53];
    data[74] = m_Data[54]; data[75] = m_Data[55]; data[76] = m_Data[56];
    memcpy(data + 77, m_Data + 57, 10);
    // DX11 VCED PEG extension: PR1..PR3, PL1..PL3.
    memcpy(data + 87, m_Data + 67, 6);
    return true;
}

bool CTX81ZVoice::LoadACED(const uint8_t *data)
{
    if (data == 0) return false;
    for (unsigned i = 0; i < ACEDSize; ++i) if (data[i] & 0x80) return false;
    uint8_t temp[DataSize]; memcpy(temp, m_Data, DataSize);
    static const uint8_t extensionOffsets[4] = { 73, 75, 77, 79 }; // OP4, OP2, OP3, OP1
    for (unsigned op = 0; op < 4; ++op)
    {
        const uint8_t *src = data + op * 5;
        if (src[0] > 1 || src[1] > 7 || src[2] > 15 || src[3] > 7 || src[4] > 3)
            return false;
        temp[extensionOffsets[op]] = static_cast<uint8_t>((temp[extensionOffsets[op]] & 0x40) | (src[4] << 4) | (src[0] << 3) | src[1]);
        temp[extensionOffsets[op] + 1] = static_cast<uint8_t>((src[3] << 4) | src[2]);
    }
    if (data[20] > 7 || data[21] > 99 || data[22] > 99) return false;
    temp[81] = data[20]; temp[82] = data[21]; temp[83] = data[22];
    memcpy(m_Data, temp, DataSize);
    return true;
}

bool CTX81ZVoice::ExportACED(uint8_t *data) const
{
    if (data == 0) return false;
    static const uint8_t extensionOffsets[4] = { 73, 75, 77, 79 }; // OP4, OP2, OP3, OP1
    for (unsigned op = 0; op < 4; ++op)
    {
        const uint8_t first = m_Data[extensionOffsets[op]];
        const uint8_t second = m_Data[extensionOffsets[op] + 1];
        uint8_t *dst = data + op * 5;
        dst[0] = (first >> 3) & 0x01; dst[1] = first & 0x07;
        dst[2] = second & 0x0f; dst[3] = (second >> 4) & 0x07;
        dst[4] = (first >> 4) & 0x03;
    }
    data[20] = m_Data[81] & 0x07; data[21] = m_Data[82]; data[22] = m_Data[83];
    return true;
}


bool CTX81ZVoice::LoadACED2(const uint8_t *data)
{
    return CTX81ZVoiceExt::LoadACED2(m_Data, data);
}

bool CTX81ZVoice::ExportACED2(uint8_t *data) const
{
    return CTX81ZVoiceExt::ExportACED2(m_Data, data);
}

bool CTX81ZVoice::LoadACED3(const uint8_t *data)
{
    return CTX81ZVoiceExt::LoadACED3(m_Data, data);
}

bool CTX81ZVoice::ExportACED3(uint8_t *data) const
{
    return CTX81ZVoiceExt::ExportACED3(m_Data, data);
}

void CTX81ZVoice::Clear()
{
    memset(m_Data, 0, sizeof(m_Data));
    memset(m_Data + 57, ' ', NameLength);
}

void CTX81ZVoice::GetName(char name[NameLength + 1]) const
{
    if (name == 0) return;
    for (unsigned i = 0; i < NameLength; ++i)
    {
        uint8_t ch = m_Data[57 + i];
        name[i] = (ch >= 32 && ch <= 126) ? static_cast<char>(ch) : ' ';
    }
    name[NameLength] = '\0';
}

void CTX81ZVoice::SetName(const char *name){if(!name)return;for(unsigned i=0;i<NameLength;++i){unsigned char c=(unsigned char)name[i];m_Data[57+i]=(c>=32&&c<=126)?c:' ';}}

int CTX81ZVoice::OperatorOffset(unsigned operatorNumber)
{
    // TX81Z VMEM order is OP4, OP2, OP3, OP1.
    static const uint8_t offsets[OperatorCount] = { 30, 10, 20, 0 };
    return operatorNumber < OperatorCount ? offsets[operatorNumber] : -1;
}

int CTX81ZVoice::ExtensionOffset(unsigned operatorNumber)
{
    // Additional operator fields are stored in OP4, OP2, OP3, OP1 order.
    static const uint8_t offsets[OperatorCount] = { 79, 75, 77, 73 };
    return operatorNumber < OperatorCount ? offsets[operatorNumber] : -1;
}

bool CTX81ZVoice::GetOperatorData(unsigned operatorNumber, uint8_t data[OperatorDataSize]) const
{
    const int offset = OperatorOffset(operatorNumber);
    if (offset < 0 || data == 0) return false;
    memcpy(data, m_Data + offset, OperatorDataSize);
    return true;
}

bool CTX81ZVoice::GetOperatorExtension(unsigned operatorNumber, TOperatorExtension *extension) const
{
    const int offset = ExtensionOffset(operatorNumber);
    if (offset < 0 || extension == 0) return false;
    const uint8_t first = m_Data[offset];
    const uint8_t second = m_Data[offset + 1];
    extension->FixedFrequencyRangeMode = (first >> 6) & 1;
    extension->EGShift = (first >> 4) & 0x03;
    extension->FixedFrequency = (first >> 3) & 0x01;
    extension->FixedFrequencyRange = first & 0x07;
    extension->Waveform = (second >> 4) & 0x07;
    extension->FineFrequency = second & 0x0f;
    return true;
}

bool CTX81ZVoice::GetOperator(unsigned operatorNumber, TOperator *result) const
{
    if (result == 0) return false;
    uint8_t raw[OperatorDataSize];
    if (!GetOperatorData(operatorNumber, raw)
        || !GetOperatorExtension(operatorNumber, &result->Extension))
        return false;
    if ((raw[0] & 0x60) || (raw[1] & 0x60) || (raw[2] & 0x60)
        || (raw[3] & 0x70) || (raw[4] & 0x70)
        || (raw[8] & 0x40))
        return false;

    result->AttackRate = raw[0] & 0x1f;
    result->Decay1Rate = raw[1] & 0x1f;
    result->Decay2Rate = raw[2] & 0x1f;
    result->ReleaseRate = raw[3] & 0x0f;
    result->Decay1Level = raw[4] & 0x0f;
    result->LevelScaling = raw[5] & 0x7f;
    result->LevelScalingNegative = (raw[9] >> 6) & 1;
    result->AmplitudeModulationEnable = (raw[6] >> 6) & 0x01;
    result->EGBiasSensitivity = (raw[6] >> 3) & 0x07;
    result->KeyVelocitySensitivity = ((raw[9] >> 5) & 1) ? static_cast<uint8_t>(15 - (raw[6] & 0x07)) : static_cast<uint8_t>(raw[6] & 0x07);
    result->KeyVelocitySensitivitySigned = ((raw[9] >> 5) & 1)
        ? -static_cast<int8_t>(raw[6] & 0x07) : static_cast<int8_t>(raw[6] & 0x07);
    result->OutputLevel = raw[7] & 0x7f;
    result->CoarseFrequency = raw[8] & 0x3f;
    result->RateScaling = (raw[9] >> 3) & 0x03;
    result->Detune = raw[9] & 0x07;
    // TX81Z coarse ratio values are ordered by resulting frequency, not
    // stored as a direct MULT/DT2 bit pair. This table is derived by sorting
    // MULT={0.5,1..15} x DT2={1,sqrt(2),pi/2,sqrt(3)}.
    static const uint8_t ratioMap[64] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0c, 0x0a, 0x0b, 0x10, 0x0d, 0x0e,
        0x14, 0x0f, 0x11, 0x18, 0x12, 0x13, 0x1c, 0x15,
        0x16, 0x20, 0x19, 0x17, 0x24, 0x1a, 0x1d, 0x28,
        0x1b, 0x1e, 0x2c, 0x21, 0x30, 0x1f, 0x22, 0x25,
        0x34, 0x23, 0x38, 0x26, 0x29, 0x3c, 0x2d, 0x27,
        0x2a, 0x31, 0x2e, 0x2b, 0x35, 0x32, 0x2f, 0x39,
        0x36, 0x33, 0x3d, 0x3a, 0x37, 0x3e, 0x3b, 0x3f
    };
    const uint8_t ratio = ratioMap[result->CoarseFrequency];
    result->Multiple = ratio >> 2;
    result->Detune2 = ratio & 0x03;

    return result->LevelScaling <= 99 && result->OutputLevel <= 99
        && result->Detune <= 6 && result->Extension.FixedFrequencyRange <= 7;
}
bool CTX81ZVoice::GetGlobalParameters(TGlobal *result) const
{
    if (result == 0 || (m_Data[48] & 0x60) || (m_Data[81] & 0x78))
        return false;
    const unsigned parameterOffsets[] = { 41, 42, 43, 44, 49, 50, 51, 52,
        53, 54, 55, 56, 67, 68, 69, 70, 71, 72, 82, 83 };
    for (unsigned i = 0; i < sizeof(parameterOffsets) / sizeof(parameterOffsets[0]); ++i)
        if (m_Data[parameterOffsets[i]] > 99)
            return false;
    result->Sync = (m_Data[40] >> 6) & 0x01;
    result->Feedback = (m_Data[40] >> 3) & 0x07;
    result->Algorithm = m_Data[40] & 0x07;
    result->LFOSpeed = m_Data[41]; result->LFODelay = m_Data[42];
    result->PitchModDepth = m_Data[43]; result->AmplitudeModDepth = m_Data[44];
    result->PitchModSensitivity = (m_Data[45] >> 4) & 0x07;
    result->AmplitudeModSensitivity = (m_Data[45] >> 2) & 0x03;
    result->LFOWaveform = m_Data[45] & 0x03;
    result->Transpose = m_Data[46]; result->PitchBendRange = m_Data[47];
    result->ChorusEnable = (m_Data[48] >> 4) & 0x01;
    result->MonoMode = (m_Data[48] >> 3) & 0x01;
    result->SustainEnable = (m_Data[48] >> 2) & 0x01;
    result->PortamentoEnable = (m_Data[48] >> 1) & 0x01;
    result->PortamentoMode = m_Data[48] & 0x01;
    result->PortamentoTime = m_Data[49]; result->FootControllerVolume = m_Data[50];
    result->ModWheelPitch = m_Data[51]; result->ModWheelAmplitude = m_Data[52];
    result->BreathControllerPitch = m_Data[53]; result->BreathControllerAmplitude = m_Data[54];
    result->BreathPitchBias = m_Data[55]; result->BreathEGBias = m_Data[56];
    memcpy(result->PitchEnvelope, m_Data + 67, sizeof(result->PitchEnvelope));
    result->ReverbRate = m_Data[81] & 0x07;
    result->FootControllerPitch = m_Data[82]; result->FootControllerAmplitude = m_Data[83];
    return result->Transpose <= 48 && result->PitchBendRange <= 12
        && result->LFOSpeed <= 99 && result->LFODelay <= 99
        && result->PitchModDepth <= 99 && result->AmplitudeModDepth <= 99
        && result->PortamentoTime <= 99;
}


bool CTX81ZVoice::GetOperatorParameter(unsigned op,unsigned p,uint8_t *v) const
{
    if(!v||op>=OperatorCount||p>=19)return false;
    const int o=OperatorOffset(op),x=ExtensionOffset(op);
    switch(p){
    case 0:*v=m_Data[o]&31;break; case 1:*v=m_Data[o+1]&31;break; case 2:*v=m_Data[o+2]&31;break;
    case 3:*v=m_Data[o+3]&15;break; case 4:*v=m_Data[o+4]&15;break; case 5:*v=m_Data[o+5]&127;break;
    case 6:*v=(m_Data[o+6]>>6)&1;break; case 7:*v=(m_Data[o+6]>>3)&7;break; case 8:*v=((m_Data[o+9]>>5)&1)?static_cast<uint8_t>(15-(m_Data[o+6]&7)):static_cast<uint8_t>(m_Data[o+6]&7);break;
    case 9:*v=m_Data[o+7]&127;break; case 10:*v=m_Data[o+8]&15;break; case 11:*v=(m_Data[o+8]>>4)&3;break;
    case 12:*v=(m_Data[o+9]>>3)&3;break; case 13:*v=m_Data[o+9]&7;break;
    case 14:*v=(m_Data[x]>>4)&3;break; case 15:*v=(m_Data[x]>>3)&1;break; case 16:*v=m_Data[x]&7;break;
    case 17:*v=(m_Data[x+1]>>4)&7;break; case 18:*v=m_Data[x+1]&15;break;
    }
    return true;
}
bool CTX81ZVoice::SetOperatorParameter(unsigned op,unsigned p,uint8_t v)
{
    static const uint8_t mx[19]={31,31,31,15,15,99,1,7,14,99,15,3,3,6,3,1,7,7,15};
    if(op>=OperatorCount||p>=19||v>mx[p])return false;
    const int o=OperatorOffset(op),x=ExtensionOffset(op);
    switch(p){
    case 0:m_Data[o]=v;break; case 1:m_Data[o+1]=v;break; case 2:m_Data[o+2]=v;break;
    case 3:m_Data[o+3]=v;break; case 4:m_Data[o+4]=v;break; case 5:m_Data[o+5]=v;break;
    case 6:m_Data[o+6]=(m_Data[o+6]&0x3f)|(v<<6);break;
    case 7:m_Data[o+6]=(m_Data[o+6]&0xc7)|(v<<3);break;
    case 8:m_Data[o+6]=(m_Data[o+6]&0xf8)|(v>7?static_cast<uint8_t>(15-v):v); m_Data[o+9]=(m_Data[o+9]&0xdf)|(v>7?0x20:0); break; case 9:m_Data[o+7]=v;break;
    case 10:m_Data[o+8]=(m_Data[o+8]&0x30)|v;break;
    case 11:m_Data[o+8]=(m_Data[o+8]&0x0f)|(v<<4);break;
    case 12:m_Data[o+9]=(m_Data[o+9]&0xe7)|(v<<3);break;
    case 13:m_Data[o+9]=(m_Data[o+9]&0xf8)|v;break;
    case 14:m_Data[x]=(m_Data[x]&0xcf)|(v<<4);break;
    case 15:m_Data[x]=(m_Data[x]&0xf7)|(v<<3);break;
    case 16:m_Data[x]=(m_Data[x]&0xf8)|v;break;
    case 17:m_Data[x+1]=(m_Data[x+1]&0x8f)|(v<<4);break;
    case 18:m_Data[x+1]=(m_Data[x+1]&0xf0)|v;break;
    }
    return true;
}

bool CTX81ZVoice::GetGlobalParameter(unsigned p,uint8_t *v) const
{
    if(!v||p>=34)return false;
    switch(p){
    case 0:*v=(m_Data[40]>>6)&1;break;case 1:*v=(m_Data[40]>>3)&7;break;case 2:*v=m_Data[40]&7;break;
    case 3:*v=m_Data[41];break;case 4:*v=m_Data[42];break;case 5:*v=m_Data[43];break;case 6:*v=m_Data[44];break;
    case 7:*v=(m_Data[45]>>4)&7;break;case 8:*v=(m_Data[45]>>2)&3;break;case 9:*v=m_Data[45]&3;break;
    case 10:*v=m_Data[46];break;case 11:*v=m_Data[47];break;
    case 12:*v=(m_Data[48]>>4)&1;break;case 13:*v=(m_Data[48]>>3)&1;break;case 14:*v=(m_Data[48]>>2)&1;break;
    case 15:*v=(m_Data[48]>>1)&1;break;case 16:*v=m_Data[48]&1;break;
    case 17:*v=m_Data[49];break;case 18:*v=m_Data[50];break;case 19:*v=m_Data[51];break;case 20:*v=m_Data[52];break;
    case 21:*v=m_Data[53];break;case 22:*v=m_Data[54];break;case 23:*v=m_Data[55];break;case 24:*v=m_Data[56];break;
    default:if(p<=30)*v=m_Data[67+p-25];else if(p==31)*v=m_Data[81]&7;else if(p==32)*v=m_Data[82];else *v=m_Data[83];break;
    }
    return true;
}
bool CTX81ZVoice::SetGlobalParameter(unsigned p,uint8_t v)
{
    static const uint8_t mx[34]={1,7,7,99,99,99,99,7,3,3,48,12,1,1,1,1,1,99,99,99,99,99,99,99,99,99,99,99,99,99,99,7,99,99};
    if(p>=34||v>mx[p])return false;
    switch(p){
    case 0:m_Data[40]=(m_Data[40]&0x3f)|(v<<6);break;case 1:m_Data[40]=(m_Data[40]&0xc7)|(v<<3);break;case 2:m_Data[40]=(m_Data[40]&0xf8)|v;break;
    case 3:m_Data[41]=v;break;case 4:m_Data[42]=v;break;case 5:m_Data[43]=v;break;case 6:m_Data[44]=v;break;
    case 7:m_Data[45]=(m_Data[45]&0x8f)|(v<<4);break;case 8:m_Data[45]=(m_Data[45]&0xf3)|(v<<2);break;case 9:m_Data[45]=(m_Data[45]&0xfc)|v;break;
    case 10:m_Data[46]=v;break;case 11:m_Data[47]=v;break;case 12:m_Data[48]=(m_Data[48]&0xef)|(v<<4);break;
    case 13:m_Data[48]=(m_Data[48]&0xf7)|(v<<3);break;case 14:m_Data[48]=(m_Data[48]&0xfb)|(v<<2);break;
    case 15:m_Data[48]=(m_Data[48]&0xfd)|(v<<1);break;case 16:m_Data[48]=(m_Data[48]&0xfe)|v;break;
    case 17:m_Data[49]=v;break;case 18:m_Data[50]=v;break;case 19:m_Data[51]=v;break;case 20:m_Data[52]=v;break;
    case 21:m_Data[53]=v;break;case 22:m_Data[54]=v;break;case 23:m_Data[55]=v;break;case 24:m_Data[56]=v;break;
    default:if(p<=30)m_Data[67+p-25]=v;else if(p==31)m_Data[81]=(m_Data[81]&0xf8)|v;else if(p==32)m_Data[82]=v;else m_Data[83]=v;break;
    }
    return true;
}

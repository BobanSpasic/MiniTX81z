//
// tx81zopzdriver.cpp
//
// TX81Z VMEM-to-YM2414 register programmer.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zopzdriver.h"

CTX81ZOPZDriver::CTX81ZOPZDriver(CTX81ZRegisterSink *sink) : m_pSink(sink) {}

bool CTX81ZOPZDriver::Write(uint8_t address, uint8_t data)
{
    return m_pSink != 0 && m_pSink->WriteRegister(address, data);
}

uint8_t CTX81ZOPZDriver::Scale(uint8_t value, uint8_t inMax, uint8_t outMax)
{
    return inMax == 0 ? 0 : static_cast<uint8_t>((value * outMax + inMax / 2) / inMax);
}

uint8_t CTX81ZOPZDriver::NoteToKeyCode(unsigned note)
{
    static const uint8_t noteMap[12] = { 0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14 };
    if (note > 95) note = 95;
    return static_cast<uint8_t>(((note / 12) << 4) | noteMap[note % 12]);
}

uint8_t CTX81ZOPZDriver::OutputLevelToAttenuation(uint8_t outputLevel)
{
    static const uint8_t lowLevelCurve[20] = {
        127, 122, 118, 114, 110, 107, 104, 102, 100, 98,
         96,  94,  92,  90,  88,  86,  85,  84,  82, 81
    };
    if (outputLevel > 99) outputLevel = 99;
    return outputLevel >= 20
        ? static_cast<uint8_t>(99 - outputLevel)
        : lowLevelCurve[outputLevel];
}

bool CTX81ZOPZDriver::IsCarrier(uint8_t algorithm, unsigned operatorIndex)
{
    if (operatorIndex >= 4) return false;
    if (algorithm <= 3) return operatorIndex == 0;
    if (algorithm == 4) return operatorIndex == 0 || operatorIndex == 2;
    if (algorithm <= 6) return operatorIndex <= 2;
    return true;
}

uint8_t CTX81ZOPZDriver::AlgorithmLevelOffset(uint8_t algorithm,
                                               unsigned operatorIndex)
{
    if (operatorIndex >= 4) return 0;
    if (algorithm == 4)
        return operatorIndex == 0 || operatorIndex == 2 ? 8 : 0;
    if (algorithm == 5 || algorithm == 6)
        return operatorIndex <= 2 ? 13 : 0;
    if (algorithm == 7) return 16;
    return 0;
}

uint8_t CTX81ZOPZDriver::CalculateTotalLevel(const CTX81ZVoice::TOperator &op,
                                             uint8_t note, uint8_t velocity,
                                             uint8_t partVolume, uint8_t algorithm,
                                             unsigned operatorIndex)
{
    int attenuation = OutputLevelToAttenuation(op.OutputLevel);
    if (IsCarrier(algorithm, operatorIndex))
        attenuation += Scale(static_cast<uint8_t>(99 - partVolume), 99, 127);
    attenuation += AlgorithmLevelOffset(algorithm, operatorIndex);
    const int kvs = op.KeyVelocitySensitivitySigned;
    const int velocityAttenuation = static_cast<int>(((127u - velocity)
        * static_cast<unsigned>(kvs < 0 ? -kvs : kvs) + 3) / 7);
    attenuation += kvs < 0 ? -velocityAttenuation : velocityAttenuation;
    const unsigned distance = note > 60 ? note - 60 : 60 - note;
    const int levelAttenuation = static_cast<int>((distance * op.LevelScaling + 49) / 99);
    attenuation += op.LevelScalingNegative ? -levelAttenuation : levelAttenuation;
    if (attenuation < 0) return 0;
    return static_cast<uint8_t>(attenuation > 127 ? 127 : attenuation);
}

bool CTX81ZOPZDriver::ProgramGlobalLFO(const CTX81ZVoice &voice)
{
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global)) return false;
    if (!Write(0x18, Scale(global.LFOSpeed, 99, 255))) return false;
    if (!Write(0x19, Scale(global.AmplitudeModDepth, 99, 127))) return false;
    if (!Write(0x19, static_cast<uint8_t>(0x80 | Scale(global.PitchModDepth, 99, 127)))) return false;
    return Write(0x1b, static_cast<uint8_t>((global.Sync << 4) | global.LFOWaveform));
}

bool CTX81ZOPZDriver::ProgramVoice(unsigned channel, const CTX81ZVoice &voice,
                                    const CTX81ZPerformance::TPart &part,
                                    uint8_t note, uint8_t velocity, int16_t pitchBend)
{
    if (channel >= 8 || part.Volume > 99 || part.NoteShift > 48
        || part.Detune > 14 || part.OutputAssign > 3 || velocity > 127)
        return false;
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global) || !KeyOff(channel)) return false;

    const uint8_t right = part.OutputAssign & 1;
    const uint8_t channelReg = static_cast<uint8_t>((right << 7)
        | (global.Feedback << 3) | global.Algorithm);
    if (!Write(static_cast<uint8_t>(0x20 + channel), channelReg)) return false;
    if (!Write(static_cast<uint8_t>(0x38 + channel),
               static_cast<uint8_t>((global.PitchModSensitivity << 4)
                                    | global.AmplitudeModSensitivity))) return false;

    static const uint8_t operatorOffsets[4] = { 24, 16, 8, 0 };
    for (unsigned opIndex = 0; opIndex < 4; ++opIndex)
    {
        CTX81ZVoice::TOperator op;
        if (!voice.GetOperator(opIndex, &op)) return false;
        const uint8_t offset = static_cast<uint8_t>(channel + operatorOffsets[opIndex]);
        static const uint8_t detuneToDT1[7] = { 7, 6, 5, 0, 1, 2, 3 };
        const uint8_t coarse = op.Extension.FixedFrequency
            ? static_cast<uint8_t>((op.Extension.FixedFrequencyRange << 4)
                                   | ((op.CoarseFrequency >> 2) & 0x0f))
            : static_cast<uint8_t>((detuneToDT1[op.Detune] << 4) | op.Multiple);
        const uint8_t ar = static_cast<uint8_t>((op.RateScaling << 6)
            | (op.Extension.FixedFrequency << 5) | op.AttackRate);
        const uint8_t dr = static_cast<uint8_t>((op.AmplitudeModulationEnable << 7)
            | op.Decay1Rate);
        const uint8_t d2r = static_cast<uint8_t>((op.Detune2 << 6) | op.Decay2Rate);
        const uint8_t rr = static_cast<uint8_t>((op.Decay1Level << 4) | op.ReleaseRate);
        const uint8_t waveFine = static_cast<uint8_t>(0x80
            | (op.Extension.Waveform << 4) | op.Extension.FineFrequency);
        const uint8_t egReverb = static_cast<uint8_t>(0x20
            | (op.Extension.EGShift << 6) | voice.GetReverbRate());
        const uint8_t totalLevel = CalculateTotalLevel(op, note, velocity, part.Volume, global.Algorithm, opIndex);

        if (!Write(static_cast<uint8_t>(0x40 + offset), coarse)) return false;
        if (!Write(static_cast<uint8_t>(0x60 + offset), totalLevel)) return false;
        if (!Write(static_cast<uint8_t>(0x80 + offset), ar)) return false;
        if (!Write(static_cast<uint8_t>(0xa0 + offset), dr)) return false;
        if (!Write(static_cast<uint8_t>(0xc0 + offset), d2r)) return false;
        if (!Write(static_cast<uint8_t>(0xe0 + offset), rr)) return false;
        if (!Write(static_cast<uint8_t>(0x40 + offset), waveFine)) return false;
        if (!Write(static_cast<uint8_t>(0xc0 + offset), egReverb)) return false;
    }
    return SetPitch(channel, voice, part, note, pitchBend);
}

bool CTX81ZOPZDriver::SetPitch(unsigned channel, const CTX81ZVoice &voice,
                               const CTX81ZPerformance::TPart &part,
                               uint8_t note, int16_t pitchBend, int16_t pitchEGOffset)
{
    if (channel >= 8 || part.NoteShift > 48 || part.Detune > 14 || part.OutputAssign > 3)
        return false;
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global)) return false;
    int transposed = static_cast<int>(note) + static_cast<int>(global.Transpose) - 24
                   + static_cast<int>(part.NoteShift) - 24;
    int frequency = transposed * 128;
    if (pitchBend < -8192) pitchBend = -8192;
    if (pitchBend > 8191) pitchBend = 8191;
    frequency += (static_cast<int>(pitchBend) * global.PitchBendRange * 128) / 8192;
    frequency += pitchEGOffset;
    frequency += (static_cast<int>(part.Detune) - 7) * 8;
    if (frequency < 0) frequency = 0;
    if (frequency > (95 * 128 + 127)) frequency = 95 * 128 + 127;
    const uint8_t keyCode = NoteToKeyCode(static_cast<unsigned>(frequency) >> 7);
    const uint8_t left = (part.OutputAssign >> 1) & 1;
    const uint8_t right = part.OutputAssign & 1;
    const uint8_t keyFraction = static_cast<uint8_t>(((frequency << 1) & 0xfc)
                                                    | (left == right));
    if (!Write(static_cast<uint8_t>(0x28 + channel), keyCode)) return false;
    return Write(static_cast<uint8_t>(0x30 + channel), keyFraction);
}

bool CTX81ZOPZDriver::KeyOn(unsigned channel)
{
    return channel < 8 && Write(0x08, static_cast<uint8_t>(0x78 | channel));
}

bool CTX81ZOPZDriver::KeyOff(unsigned channel)
{
    return channel < 8 && Write(0x08, static_cast<uint8_t>(channel));
}

bool CTX81ZOPZDriver::SetLevel(unsigned channel, const CTX81ZVoice &voice,
                               const CTX81ZPerformance::TPart &part,
                               uint8_t note, uint8_t velocity)
{
    if (channel >= 8 || part.Volume > 99 || velocity > 127) return false;
    static const uint8_t operatorOffsets[4] = { 24, 16, 8, 0 };
    for (unsigned opIndex = 0; opIndex < 4; ++opIndex)
    {
        CTX81ZVoice::TOperator op;
        if (!voice.GetOperator(opIndex, &op)) return false;
        const uint8_t offset = static_cast<uint8_t>(channel + operatorOffsets[opIndex]);
        if (!Write(static_cast<uint8_t>(0x60 + offset),
                   CalculateTotalLevel(op, note, velocity, part.Volume, voice.GetAlgorithm(), opIndex))) return false;
    }
    return true;
}

bool CTX81ZOPZDriver::SetController(unsigned channel, const CTX81ZVoice &voice,
                                    uint8_t modWheel, uint8_t breath,
                                    uint8_t foot, uint8_t aftertouch)
{
    if (channel >= 8 || modWheel > 127 || breath > 127 || foot > 127 || aftertouch > 127)
        return false;
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global)) return false;
    const unsigned pitchWheel = Scale(global.ModWheelPitch, 99, 7) * modWheel / 127;
    const unsigned pitchBreath = Scale(global.BreathControllerPitch, 99, 7) * breath / 127;
    const unsigned pitchFoot = Scale(global.FootControllerPitch, 99, 7) * foot / 127;
    const unsigned pitchTouch = 7u * aftertouch / 127;
    const unsigned ampWheel = Scale(global.ModWheelAmplitude, 99, 3) * modWheel / 127;
    const unsigned ampBreath = Scale(global.BreathControllerAmplitude, 99, 3) * breath / 127;
    const unsigned ampFoot = Scale(global.FootControllerAmplitude, 99, 3) * foot / 127;
    const unsigned ampTouch = 3u * aftertouch / 127;
    const unsigned pitchAmount = pitchWheel > pitchBreath
        ? (pitchWheel > pitchFoot ? (pitchWheel > pitchTouch ? pitchWheel : pitchTouch)
                                  : (pitchFoot > pitchTouch ? pitchFoot : pitchTouch))
        : (pitchBreath > pitchFoot ? (pitchBreath > pitchTouch ? pitchBreath : pitchTouch)
                                   : (pitchFoot > pitchTouch ? pitchFoot : pitchTouch));
    const unsigned ampAmount = ampWheel > ampBreath
        ? (ampWheel > ampFoot ? (ampWheel > ampTouch ? ampWheel : ampTouch)
                              : (ampFoot > ampTouch ? ampFoot : ampTouch))
        : (ampBreath > ampFoot ? (ampBreath > ampTouch ? ampBreath : ampTouch)
                               : (ampFoot > ampTouch ? ampFoot : ampTouch));
    const uint8_t amplitudeDepth = static_cast<uint8_t>(
        (Scale(global.AmplitudeModDepth, 99, 127) * ampAmount + 1) / 3);
    const uint8_t pitchDepth = static_cast<uint8_t>(
        (Scale(global.PitchModDepth, 99, 127) * pitchAmount + 3) / 7);
    if (!Write(0x19, amplitudeDepth)) return false;
    return Write(0x19, static_cast<uint8_t>(0x80 | pitchDepth));
}

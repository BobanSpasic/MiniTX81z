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

static const uint8_t s_LFOCurve[256] = {
    255, 255, 224, 205, 192, 181, 173, 166, 160, 154, 149, 145, 141, 137, 134, 130,
    128, 125, 122, 120, 117, 115, 113, 111, 109, 107, 105, 103, 102, 100, 98, 97,
    96, 94, 93, 91, 90, 89, 88, 86, 85, 84, 83, 82, 81, 80, 79, 78,
    77, 76, 75, 74, 73, 72, 71, 70, 70, 69, 68, 67, 66, 66, 65, 64,
    64, 63, 62, 61, 61, 60, 59, 59, 58, 57, 57, 56, 56, 55, 54, 54,
    53, 53, 52, 51, 51, 50, 50, 49, 49, 48, 48, 47, 47, 46, 46, 45,
    45, 44, 44, 43, 43, 42, 42, 42, 41, 41, 40, 40, 39, 39, 38, 38,
    38, 37, 37, 36, 36, 36, 35, 35, 34, 34, 34, 33, 33, 33, 32, 32,
    32, 31, 31, 30, 30, 30, 29, 29, 29, 28, 28, 28, 27, 27, 27, 26,
    26, 26, 25, 25, 25, 24, 24, 24, 24, 23, 23, 23, 22, 22, 22, 21,
    21, 21, 21, 20, 20, 20, 19, 19, 19, 19, 18, 18, 18, 18, 17, 17,
    17, 17, 16, 16, 16, 16, 15, 15, 15, 15, 14, 14, 14, 14, 13, 13,
    13, 13, 12, 12, 12, 12, 11, 11, 11, 11, 10, 10, 10, 10, 9, 9,
    9, 9, 8, 8, 8, 8, 8, 7, 7, 7, 7, 6, 6, 6, 6, 6,
    5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 2,
    2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0
};

static uint8_t TX81ZExpo(uint8_t value)
{
    return static_cast<uint8_t>((static_cast<unsigned>(value) * 0xa5u) >> 6);
}

static unsigned TX81ZControllerContribution(uint8_t sensitivity, uint8_t value)
{
    return (static_cast<unsigned>(TX81ZExpo(sensitivity)) * value * 2u) >> 8;
}

static uint8_t TX81ZBaseModulation(uint8_t depth)
{
    return static_cast<uint8_t>((static_cast<unsigned>(TX81ZExpo(depth)) * 255u) >> 8);
}



bool CTX81ZOPZDriver::ConsumeTimerInterrupts(uint32_t *count)
{
    return m_pSink != 0 && m_pSink->ConsumeTimerInterrupts(count);
}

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

static uint8_t LevelScalingAttenuation(unsigned sensitivity, uint8_t note)
{
    // Five measured LS rows (0, 25, 50, 75, 99) from the TX81Z
    // register-analysis table. Each row spans MIDI-note groups 30..108
    // in three-semitone steps; intervening LS values are interpolated.
    static const uint8_t levels[] = { 0, 25, 50, 75, 99 };
    static const uint8_t curve[][27] = {
        {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,1,1,1,1,2,2,2,3,4,4,5,7,8,10,11,14,16,20,23,28,31},
        {0,0,1,1,1,1,2,2,2,3,4,4,5,7,8,9,11,14,16,20,23,28,33,40,47,56,63},
        {0,1,1,1,2,2,3,3,4,5,6,7,8,10,12,14,17,21,25,30,35,42,50,60,71,84,96},
        {0,1,1,2,2,3,3,4,5,6,7,9,11,13,16,19,23,28,33,39,47,56,66,79,94,111,127}
    };
    if (sensitivity == 0) return 0;
    if (sensitivity > 99) sensitivity = 99;

    unsigned column;
    if (note <= 30) column = 0;
    else if (note <= 108) column = (note - 30 + 2) / 3;
    else if (note <= 120) column = (note - 42 + 2) / 3; // 109..120 repeats 97..108
    else column = (note - 54 + 2) / 3;                  // 121..127 repeats 97..103
    if (column > 26) column = 26;

    unsigned lower = 0;
    while (lower + 1 < sizeof(levels) && sensitivity > levels[lower + 1])
        ++lower;
    if (sensitivity <= levels[lower])
        return curve[lower][column];
    const unsigned upper = lower + 1;
    const unsigned span = levels[upper] - levels[lower];
    const unsigned lowValue = curve[lower][column];
    const unsigned highValue = curve[upper][column];
    const unsigned numerator = lowValue * (levels[upper] - sensitivity)
        + highValue * (sensitivity - levels[lower]);
    return static_cast<uint8_t>((numerator + span / 2) / span);
}


static uint8_t BreathAttenuationCurve(uint8_t index)
{
    // The TX81Z ROM curve is reproduced from its compact logarithmic rule:
    // floor(256 - 32*log2(index)), with eleven one-step boundary corrections.
    // This avoids embedding Yamaha's 256-byte ROM table in the project.
    if (index <= 1) return 255;

    unsigned exponent = 0;
    for (unsigned value = index; value > 1; value >>= 1) ++exponent;

    // Compute log2(index) in Q24 using repeated squaring (Q31 normalized).
    // This is deterministic integer arithmetic and is inexpensive at MIDI
    // controller update rates.
    uint64_t normalized = static_cast<uint64_t>(index) << (31 - exponent);
    uint32_t fraction = 0;
    for (unsigned bit = 0; bit < 24; ++bit)
    {
        normalized = (normalized * normalized) >> 31;
        if (normalized >= (1ULL << 32))
        {
            normalized >>= 1;
            fraction |= 1u << (23 - bit);
        }
    }

    const uint32_t logQ24 = (exponent << 24) | fraction;
    const unsigned logTimes32Ceil = (logQ24 + (1u << 19) - 1) >> 19;
    int result = 256 - static_cast<int>(logTimes32Ceil);

    // These are the only deviations from the mathematical rule in the
    // firmware curve, verified across all 256 input values.
    switch (index)
    {
    case 185: ++result; break;
    case 206: case 210: case 215: case 219: case 224: case 229:
    case 234: case 239: case 245: case 250: --result; break;
    default: break;
    }
    if (result < 0) result = 0;
    if (result > 255) result = 255;
    return static_cast<uint8_t>(result);
}

static uint8_t EGBiasAttenuation(const CTX81ZVoice::TOperator &op,
                                 const CTX81ZVoice::TGlobal &global,
                                 uint8_t breath, uint8_t foot,
                                 bool carrier)
{
    static const uint8_t sensitivityMap[8] = {0, 37, 73, 110, 146, 183, 219, 255};
    // MUL_660 in the TX81Z firmware maps a 0..99 setting to
    // floor(setting * 660 / 256), yielding a 0..255 range.
    const unsigned breathRange =
        (static_cast<unsigned>(global.BreathEGBias) * 660u) >> 8;
    const unsigned footRange =
        (static_cast<unsigned>(global.FootControllerVolume) * 660u) >> 8;

    // Firmware stores controller values doubled (0..254) before its 8x8 MUL.
    const unsigned breathReduction =
        (breathRange * (static_cast<unsigned>(breath) * 2u)) >> 8;
    const unsigned effectiveBreathRange = breathRange - breathReduction;
    const unsigned sensitivity = sensitivityMap[op.EGBiasSensitivity];
    const unsigned scaledBias = (sensitivity * effectiveBreathRange) >> 8;
    const uint8_t curveIndex = static_cast<uint8_t>(255u - scaledBias);
    unsigned attenuation = BreathAttenuationCurve(curveIndex);

    // Foot Controller Volume is an additional attenuation on carriers only.
    if (carrier)
        attenuation += (footRange * (static_cast<unsigned>(foot) * 2u)) >> 8;
    return static_cast<uint8_t>(attenuation > 255 ? 255 : attenuation);
}

static uint8_t VelocityAttenuation(unsigned sensitivity, uint8_t velocity)
{
    // TX81Z hardware measurements published by nornand (2020-11-21).
    // The full reference table has one row per velocity. These 17 measured
    // anchor rows are interpolated to keep the embedded table compact.
    // Columns are KVS=1..7; KVS=0 has no velocity attenuation.
    static const uint8_t velocities[] = {
        1, 9, 17, 25, 33, 41, 49, 57, 65,
        73, 81, 89, 97, 105, 113, 121, 127
    };
    static const uint8_t attenuation[][7] = {
        {18,29,40,51,62,73,84},
        {15,23,31,39,47,55,63},
        {13,20,26,33,39,46,52},
        {12,18,23,28,34,39,44},
        {11,16,20,25,29,33,38},
        {11,14,18,22,25,29,33},
        {10,13,16,19,22,25,28},
        {10,12,15,17,20,22,25},
        {9,11,13,15,17,19,21},
        {8,10,11,13,14,16,17},
        {8,9,10,11,11,12,13},
        {8,8,9,9,10,10,11},
        {7,7,7,8,8,8,8},
        {7,7,6,6,6,6,5},
        {6,6,5,5,4,4,3},
        {6,5,5,4,3,2,1},
        {6,5,4,3,2,1,0}
    };
    if (sensitivity == 0 || sensitivity > 7) return 0;
    if (velocity == 0) velocity = 1;
    if (velocity <= velocities[0]) return attenuation[0][sensitivity - 1];
    for (unsigned row = 1; row < sizeof(velocities); ++row)
    {
        if (velocity <= velocities[row])
        {
            const unsigned lowVelocity = velocities[row - 1];
            const unsigned highVelocity = velocities[row];
            const unsigned low = attenuation[row - 1][sensitivity - 1];
            const unsigned high = attenuation[row][sensitivity - 1];
            const unsigned numerator = (low * (highVelocity - velocity))
                + (high * (velocity - lowVelocity));
            return static_cast<uint8_t>((numerator
                + (highVelocity - lowVelocity) / 2)
                / (highVelocity - lowVelocity));
        }
    }
    return attenuation[sizeof(velocities) - 1][sensitivity - 1];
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
    const int velocityAttenuation = VelocityAttenuation(
        static_cast<unsigned>(kvs < 0 ? -kvs : kvs), velocity);
    attenuation += kvs < 0 ? -velocityAttenuation : velocityAttenuation;
    const int levelAttenuation = LevelScalingAttenuation(op.LevelScaling, note);
    attenuation += op.LevelScalingNegative ? -levelAttenuation : levelAttenuation;
    if (attenuation < 0) return 0;
    return static_cast<uint8_t>(attenuation > 127 ? 127 : attenuation);
}

bool CTX81ZOPZDriver::ProgramFirmwareLFOOverrides(
    uint8_t validMask, uint8_t lfo1Register18, uint8_t lfo1LastSlot,
    uint8_t lfo2Register16, uint8_t lfo2LastSlot)
{
    if ((validMask & 0xFCu) != 0) return false;
    if ((validMask & 0x01u) != 0 && lfo1LastSlot >= 8u) return false;
    if ((validMask & 0x02u) != 0 && lfo2LastSlot >= 8u) return false;

    // Preserve the relative order of the final per-slot writes. The two
    // registers are independent, but the firmware emits writes in slot order.
    if ((validMask & 0x01u) != 0 && (validMask & 0x02u) != 0)
    {
        if (lfo1LastSlot < lfo2LastSlot)
            return Write(0x18, lfo1Register18)
                && Write(0x16, lfo2Register16);
        return Write(0x16, lfo2Register16)
            && Write(0x18, lfo1Register18);
    }
    if ((validMask & 0x01u) != 0) return Write(0x18, lfo1Register18);
    if ((validMask & 0x02u) != 0) return Write(0x16, lfo2Register16);
    return true;
}

bool CTX81ZOPZDriver::GetLFOValue(uint8_t *value)
{
    return m_pSink != 0 && m_pSink->GetLFOValue(value);
}

bool CTX81ZOPZDriver::ProgramGlobalLFO(const CTX81ZVoice &firstVoice,
                                         const CTX81ZVoice *secondVoice)
{
    CTX81ZVoice::TGlobal first;
    if (!firstVoice.GetGlobalParameters(&first)) return false;

    CTX81ZVoice::TGlobal second;
    const bool haveSecond = secondVoice != 0;
    if (haveSecond && !secondVoice->GetGlobalParameters(&second)) return false;

    // OPZ has two global LFO generators. LFO1 is sourced from the first
    // active performance instrument; LFO2 is sourced from the second.
    const uint8_t firstIndex = TX81ZExpo(first.LFOSpeed);
    const uint8_t firstSpeed = first.LFOWaveform == 3
        ? firstIndex : static_cast<uint8_t>(255u - s_LFOCurve[firstIndex]);
    if (!Write(0x18, firstSpeed)) return false;
    const uint8_t firstAMD = static_cast<uint8_t>(s_LFOCurve[255u - TX81ZBaseModulation(first.AmplitudeModDepth)] >> 1);
    const uint8_t firstPMD = static_cast<uint8_t>(TX81ZBaseModulation(first.PitchModDepth) >> 1);
    if (!Write(0x19, firstAMD)) return false;
    if (!Write(0x19, static_cast<uint8_t>(0x80 | firstPMD))) return false;

    uint8_t control = static_cast<uint8_t>((first.Sync << 4) | first.LFOWaveform);
    if (haveSecond)
    {
        const uint8_t secondIndex = TX81ZExpo(second.LFOSpeed);
        const uint8_t secondSpeed = second.LFOWaveform == 3
            ? secondIndex : static_cast<uint8_t>(255u - s_LFOCurve[secondIndex]);
        if (!Write(0x16, secondSpeed)) return false;
        const uint8_t secondAMD = static_cast<uint8_t>(s_LFOCurve[255u - TX81ZBaseModulation(second.AmplitudeModDepth)] >> 1);
        const uint8_t secondPMD = static_cast<uint8_t>(TX81ZBaseModulation(second.PitchModDepth) >> 1);
        if (!Write(0x17, secondAMD)) return false;
        if (!Write(0x17, static_cast<uint8_t>(0x80 | secondPMD))) return false;
        control = static_cast<uint8_t>(control | (second.Sync << 5)
                                      | (second.LFOWaveform << 2));
    }
    return Write(0x1b, control);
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
    // PCED LFO Select: 0=off, 1=first active instrument, 2=second
    // active instrument, 3=software vibrato (pitch only). The firmware's
    // VIB path is calculated per instrument and added to channel pitch; it
    // is not a third YM2414 LFO and must not be routed through shared LFO1.
    // Until that software path is implemented, leave the hardware LFO
    // sensitivity disabled rather than applying the wrong shared oscillator.
    uint8_t lfoControl = 0;
    if (part.LFOSelect == 1)
        lfoControl = static_cast<uint8_t>((global.PitchModSensitivity << 4)
                                         | global.AmplitudeModSensitivity);
    else if (part.LFOSelect == 2)
        lfoControl = static_cast<uint8_t>(0x88
            | (global.PitchModSensitivity << 4) | global.AmplitudeModSensitivity);
    if (!Write(static_cast<uint8_t>(0x38 + channel), lfoControl)) return false;

    // F_A155 writes $60 + (loopOperator * 8 + firmwareSlot); unlike
    // the ordinary VMEM operator writer, this is ascending loop order.
    static const uint8_t operatorOffsets[4] = { 0, 8, 16, 24 };
    // Firmware loop order is OP4, OP2, OP3, OP1. VMEM accessors use
    // logical operator order OP1..OP4, so translate before reading a voice
    // operator or applying the algorithm's carrier classification.
    static const uint8_t operatorMap[4] = { 3, 1, 2, 0 };
    for (unsigned opIndex = 0; opIndex < 4; ++opIndex)
    {
        CTX81ZVoice::TOperator op;
        const unsigned voiceOperator = operatorMap[opIndex];
        if (!voice.GetOperator(voiceOperator, &op)) return false;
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
        const uint8_t totalLevel = CalculateTotalLevel(op, note, velocity, part.Volume, global.Algorithm, voiceOperator);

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
bool CTX81ZOPZDriver::SilenceChannel(unsigned channel)
{
    if (channel >= 8) return false;
    static const uint8_t operatorOffsets[4] = { 24, 16, 8, 0 };
    bool result = true;
    // Maximum total-level attenuation silences every operator immediately;
    // the following key-off also resets the channel's key state.
    for (unsigned op = 0; op < 4; ++op)
        result = Write(static_cast<uint8_t>(0x60 + channel + operatorOffsets[op]), 127) && result;
    return KeyOff(channel) && result;
}

bool CTX81ZOPZDriver::SetLevel(unsigned channel, const CTX81ZVoice &voice,
                               const CTX81ZPerformance::TPart &part,
                               uint8_t note, uint8_t velocity,
                               uint8_t breath, uint8_t foot, bool ramp,
                               const uint8_t *additionalOperatorAttenuation)
{
    if (channel >= 8 || part.Volume > 99 || velocity > 127
        || breath > 127 || foot > 127) return false;
    if (additionalOperatorAttenuation)
        for (unsigned op = 0; op < 4; ++op)
            if (additionalOperatorAttenuation[op] > 127) return false;
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global)) return false;
    const uint8_t algorithm = global.Algorithm;
    static const uint8_t operatorOffsets[4] = { 24, 16, 8, 0 };
    CTX81ZVoice::TOperator operators[4];
    uint8_t registerValues[4];

    // Validate and decode the complete voice before touching the OPZ bus.
    // A malformed later operator must not leave the first operators with a
    // new level while the remaining operators retain their previous levels.
    for (unsigned opIndex = 0; opIndex < 4; ++opIndex)
        if (!voice.GetOperator(opIndex, &operators[opIndex])) return false;

    for (unsigned opIndex = 0; opIndex < 4; ++opIndex)
    {
        const CTX81ZVoice::TOperator &op = operators[opIndex];
        unsigned level = CalculateTotalLevel(op, note, velocity, part.Volume, algorithm, opIndex);
        // Firmware keeps dynamic EBS in half-TL units, adds it to the base
        // level, then rounds when writing the 7-bit YM2414 total-level value.
        // The firmware's RORA divides the half-TL sum by two (floor).
        // Its carry-in is emitted as YM2414 TL register bit 7, which selects
        // the chip's direct versus ramp-accumulator update path.
        level += EGBiasAttenuation(op, global, breath, foot,
                                   IsCarrier(algorithm, opIndex)) >> 1;
        // Native Delay computes an independent per-operator attenuation.
        // Keep it separate from MIDI velocity and from the EBS controller
        // term; callers pass values only after resolving the firmware tables.
        if (additionalOperatorAttenuation)
            level += additionalOperatorAttenuation[opIndex];
        if (level > 127) level = 127;
        registerValues[opIndex] = static_cast<uint8_t>(
            level | (ramp ? 0x80u : 0u));
    }

    // All voice-derived values are now known valid. Bus errors can still
    // interrupt hardware I/O, but malformed voice data cannot cause a
    // partial four-operator level update.
    for (unsigned opIndex = 0; opIndex < 4; ++opIndex)
    {
        const uint8_t offset = static_cast<uint8_t>(
            channel + operatorOffsets[opIndex]);
        if (!Write(static_cast<uint8_t>(0x60 + offset),
                   registerValues[opIndex]))
            return false;
    }
    return true;
}


bool CTX81ZOPZDriver::SetOperatorLevelOverrides(
    unsigned channel, const uint8_t levels[4])
{
    if (channel >= 8 || levels == 0) return false;
    for (unsigned op = 0; op < 4; ++op)
        if (levels[op] > 127) return false;

    static const uint8_t operatorOffsets[4] = { 24, 16, 8, 0 };
    for (unsigned op = 0; op < 4; ++op)
        if (!Write(static_cast<uint8_t>(0x60 + channel + operatorOffsets[op]),
                   levels[op]))
            return false;
    return true;
}

bool CTX81ZOPZDriver::SetController(unsigned channel, const CTX81ZVoice &voice,
                                     const CTX81ZPerformance::TPart &part,
                                     uint8_t modWheel, uint8_t breath,
                                     uint8_t foot, uint8_t aftertouch)
{
    if (channel >= 8 || modWheel > 127 || breath > 127 || foot > 127
        || aftertouch > 127 || part.LFOSelect > 3)
        return false;
    if (part.LFOSelect != 1 && part.LFOSelect != 2)
        return true;
    CTX81ZVoice::TGlobal global;
    if (!voice.GetGlobalParameters(&global)) return false;

    unsigned pmd = TX81ZBaseModulation(global.PitchModDepth)
        + TX81ZControllerContribution(global.ModWheelPitch, modWheel)
        + TX81ZControllerContribution(global.BreathControllerPitch, breath)
        + TX81ZControllerContribution(global.FootControllerPitch, foot);
    unsigned amd = TX81ZBaseModulation(global.AmplitudeModDepth)
        + TX81ZControllerContribution(global.ModWheelAmplitude, modWheel)
        + TX81ZControllerContribution(global.BreathControllerAmplitude, breath)
        + TX81ZControllerContribution(global.FootControllerAmplitude, foot);
    const uint8_t pitchDepth = static_cast<uint8_t>((pmd > 255u ? 255u : pmd) >> 1);
    const uint8_t amplitudeIndex = static_cast<uint8_t>(255u - (amd > 255u ? 255u : amd));
    const uint8_t amplitudeDepth = static_cast<uint8_t>(s_LFOCurve[amplitudeIndex] >> 1);
    const uint8_t base = part.LFOSelect == 1 ? 0x19 : 0x17;
    if (!Write(base, amplitudeDepth)) return false;
    return Write(base, static_cast<uint8_t>(0x80 | pitchDepth));
}

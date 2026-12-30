#ifndef TX81ZLFO_H
#define TX81ZLFO_H

#include <stdint.h>

// Register-level TX81Z LFO timing data. Completion ticks are measured in
// 1/48-second units by the analysis documented in the sound-engine audit.
// Keep this table literal: it is measured firmware behaviour, not a fitted
// exponential approximation.
namespace CTX81ZLFO
{
// Firmware lookup D_9B6D: the software VIB path converts the voice's
// LFO speed (0..99) into a 16-bit phase increment for each firmware update.
// This is distinct from the nonlinear register-frequency conversion used by
// the two shared hardware LFOs.
static const uint16_t SoftwareVibratoPhaseIncrement[100] =
{
    0x0001, 0x0002, 0x000e, 0x001b, 0x003d, 0x0052, 0x0081, 0x00bf, 0x00ef, 0x0125,
    0x0169, 0x01c9, 0x020d, 0x026c, 0x02fb, 0x0346, 0x03d5, 0x0420, 0x048d, 0x051d,
    0x05f7, 0x06d1, 0x071c, 0x07f6, 0x083a, 0x08d0, 0x0a39, 0x0ac8, 0x0bed, 0x0c7d,
    0x0da2, 0x0e31, 0x0f56, 0x107b, 0x110a, 0x1199, 0x122f, 0x1472, 0x1598, 0x16b6,
    0x17db, 0x1900, 0x1b43, 0x1c68, 0x1d87, 0x1eac, 0x1fd1, 0x20ef, 0x2214, 0x2339,
    0x2339, 0x26a2, 0x28e5, 0x28e5, 0x2b2f, 0x2d72, 0x2fb6, 0x3200, 0x3443, 0x3443,
    0x3687, 0x38d1, 0x3b14, 0x3b14, 0x3d57, 0x3fa2, 0x41e5, 0x41e5, 0x4428, 0x4428,
    0x4672, 0x48b6, 0x48b6, 0x4d43, 0x51ca, 0x51ca, 0x5657, 0x5ae5, 0x5ae5, 0x5f6c,
    0x63f9, 0x63f9, 0x6887, 0x6887, 0x6d0d, 0x719b, 0x719b, 0x7628, 0x7628, 0x7ab6,
    0x7ab6, 0x7f3c, 0x7f3c, 0x83ca, 0x83ca, 0x83ca, 0x8857, 0x8cde, 0x8cde, 0x8cde
};

inline bool GetSoftwareVibratoPhaseIncrement(uint8_t speed, uint16_t *increment)
{
    if (speed > 99 || increment == 0)
        return false;
    *increment = SoftwareVibratoPhaseIncrement[speed];
    return true;
}

// Reproduce F_9CF5's conversion of the VCED LFO Delay value into
// the initial 16-bit M780E state. This is firmware state, not an elapsed
// audio-frame duration. The input range is the Yamaha voice-data range 0..99.
inline bool GetFirmwareVibratoDelayInitialCounter(uint8_t delay,
                                                  uint16_t *counter)
{
    if (delay > 99 || counter == 0)
        return false;
    const uint8_t remaining = static_cast<uint8_t>(99u - delay);
    const uint8_t shift = static_cast<uint8_t>(
        7u - ((remaining & 0x70u) >> 4));
    uint16_t value = static_cast<uint16_t>(
        (0x10u | (remaining & 0x0fu)) << 9);
    *counter = static_cast<uint16_t>(value >> shift);
    return true;
}

// Reproduce the signed triangular sample formed by F_AAF7 from the
// updated 16-bit phase. The firmware doubles the phase, complements the
// high byte in the second half-cycle, then adds 0x80.
inline int16_t GetSoftwareVibratoTriangleSample(uint16_t phase)
{
    uint8_t sample = static_cast<uint8_t>(phase >> 7);
    if ((phase & 0x8000u) != 0)
        sample = static_cast<uint8_t>(~sample);
    sample = static_cast<uint8_t>(sample + 0x80u);
    return (sample & 0x80u) != 0
        ? static_cast<int16_t>(sample) - 256
        : static_cast<int16_t>(sample);
}

// Reproduce F_AAF7's fixed-point pitch-offset arithmetic for already
// decoded per-part depth bytes and the high byte of M77A6. The firmware
// saturates the depth sum, multiplies by the envelope, keeps the high byte
// of that product, multiplies the signed triangle sample, keeps the signed
// high byte, then doubles it.
inline int16_t GetSoftwareVibratoPitchOffset(uint16_t phase,
                                             uint8_t depthA,
                                             uint8_t depthB,
                                             uint8_t envelope)
{
    unsigned depth = static_cast<unsigned>(depthA) + depthB;
    if (depth > 0xffu)
        depth = 0xffu;
    if (depth == 0)
        return 0;

    const uint8_t scale = static_cast<uint8_t>(
        (static_cast<uint16_t>(depth * envelope)) >> 8);
    const int16_t sample = GetSoftwareVibratoTriangleSample(phase);
    const int16_t product = static_cast<int16_t>(sample * scale);
    const uint8_t highByte = static_cast<uint8_t>(
        static_cast<uint16_t>(product) >> 8);
    const int16_t signedHighByte = (highByte & 0x80u) != 0
        ? static_cast<int16_t>(highByte) - 256
        : static_cast<int16_t>(highByte);
    return signedHighByte * 2;
}

// The firmware advances each part's 16-bit software-VIB phase accumulator
// with ordinary modulo-65536 addition.
inline uint16_t AdvanceSoftwareVibratoPhase(uint16_t phase, uint16_t increment)
{
    return static_cast<uint16_t>(phase + increment);
}

static const uint16_t DelayCompletionTicks[100] =
{
    0, 15, 16, 16, 17, 18, 18, 19, 19, 20,
    21, 22, 23, 24, 25, 26, 27, 29, 31, 32,
    34, 35, 36, 37, 38, 40, 41, 43, 45, 47,
    49, 52, 54, 57, 61, 64, 67, 69, 71, 74,
    76, 79, 82, 86, 90, 94, 98, 103, 108, 114,
    121, 128, 133, 137, 142, 147, 152, 158, 164, 171,
    179, 187, 196, 205, 216, 228, 241, 256, 265, 273,
    283, 293, 304, 315, 328, 341, 356, 372, 390, 409,
    431, 455, 481, 511, 528, 546, 564, 585, 606, 630,
    655, 682, 711, 744, 780, 818, 861, 909, 963, 1022
};

// Convert the measured completion time to audio frames. Rounding to nearest
// frame avoids systematically shortening every delay at common sample rates.
inline bool GetDelayCompletionFrames(uint8_t delay, uint32_t sampleRate,
                                     uint32_t *frames)
{
    if (delay > 99 || sampleRate == 0 || frames == 0)
        return false;
    const uint64_t numerator =
        static_cast<uint64_t>(DelayCompletionTicks[delay]) * sampleRate;
    const uint64_t result = (numerator + 24u) / 48u;
    if (result > 0xffffffffu)
        return false;
    *frames = static_cast<uint32_t>(result);
    return true;
}

// Firmware measurements show no modulation for the first half of the
// completion interval, followed by a linear PMD ramp. Return a 0..127 scale.
// AMD uses a separately measured A-shaped curve and is intentionally not
// approximated by this helper.
inline bool GetPitchDelayScale(uint8_t delay, uint32_t elapsedFrames,
                               uint32_t sampleRate, uint8_t *scale)
{
    if (scale == 0)
        return false;
    uint32_t completion = 0;
    if (!GetDelayCompletionFrames(delay, sampleRate, &completion))
        return false;
    if (completion == 0)
    {
        *scale = 127;
        return true;
    }
    const uint32_t halfway = (completion + 1u) / 2u;
    if (elapsedFrames <= halfway)
    {
        *scale = 0;
        return true;
    }
    if (elapsedFrames >= completion)
    {
        *scale = 127;
        return true;
    }
    *scale = static_cast<uint8_t>(
        (static_cast<uint64_t>(elapsedFrames - halfway) * 127u
            + (completion - halfway) / 2u)
        / (completion - halfway));
    return true;
}
}

#endif

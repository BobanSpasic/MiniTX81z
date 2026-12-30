#ifndef TX81ZLFO_H
#define TX81ZLFO_H

#include <stdint.h>

// Register-level TX81Z LFO timing data. Completion ticks are measured in
// 1/48-second units by the analysis documented in the sound-engine audit.
// Keep this table literal: it is measured firmware behaviour, not a fitted
// exponential approximation.
namespace CTX81ZLFO
{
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

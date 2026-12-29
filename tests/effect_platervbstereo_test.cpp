#include <stdint.h>
#include <math.h>
#include <assert.h>
#include "arm_math.h"
#include "common.h"

// White-box access keeps the DSP phase-increment calculation covered without
// adding test-only accessors to the production audio-effect interface.
#define private public
#include "effect_platervbstereo.h"
#undef private

int main()
{
    const unsigned frames = 64;
    float inputL[frames];
    float inputR[frames];
    float wetL[frames];
    float wetR[frames];

    for (unsigned i = 0; i < frames; ++i)
    {
        inputL[i] = 0.25f;
        inputR[i] = -0.25f;
        wetL[i] = 123.0f;
        wetR[i] = -123.0f;
    }

    AudioEffectPlateReverb reverb(48000.0f);
    const uint32_t expectedLFO1 = static_cast<uint32_t>(
        (4294967296.0 * 1.37) / 48000.0);
    const uint32_t expectedLFO2 = static_cast<uint32_t>(
        (4294967296.0 * 1.52) / 48000.0);
    assert(reverb.lfo1_adder == expectedLFO1);
    assert(reverb.lfo2_adder == expectedLFO2);
    assert(reverb.lfo1_adder != 0);
    assert(reverb.lfo2_adder != 0);

    reverb.set_bypass(true);
    reverb.doReverb(inputL, inputR, wetL, wetR, frames);

    for (unsigned i = 0; i < frames; ++i)
    {
        assert(wetL[i] == 0.0f);
        assert(wetR[i] == 0.0f);
        assert(inputL[i] == 0.25f);
        assert(inputR[i] == -0.25f);
    }

    return 0;
}

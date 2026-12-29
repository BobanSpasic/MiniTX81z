#include "effect_platervbstereo.h"
#include <assert.h>
#include <stddef.h>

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

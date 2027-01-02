#include <assert.h>
#include <math.h>

static inline float mapfloat(float value, float inMin, float inMax,
                             float outMin, float outMax)
{
    return (value - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

#include "effect_mixer.hpp"

int main()
{
    AudioStereoMixer<1> mixer(4);
    float left[4] = { 1.0f, 0.5f, -1.0f, 0.25f };
    float right[4] = { -0.5f, 0.25f, 0.5f, -0.25f };
    float *buffers[2];

    mixer.pan(0, 0.5f);
    mixer.doAddMixStereo(0, left, right);
    mixer.getBuffers(buffers);
    for (unsigned i = 0; i < 4; ++i)
    {
        assert(fabsf(buffers[0][i] - left[i]) < 0.00001f);
        assert(fabsf(buffers[1][i] - right[i]) < 0.00001f);
    }

    mixer.zeroFill();
    mixer.pan(0, 0.0f);
    mixer.doAddMixStereo(0, left, right);
    for (unsigned i = 0; i < 4; ++i)
    {
        assert(fabsf(buffers[0][i] - left[i]) < 0.00001f);
        assert(fabsf(buffers[1][i]) < 0.00001f);
    }

    mixer.zeroFill();
    mixer.pan(0, 1.0f);
    mixer.doAddMixStereo(0, left, right);
    for (unsigned i = 0; i < 4; ++i)
    {
        assert(fabsf(buffers[0][i]) < 0.00001f);
        assert(fabsf(buffers[1][i] - right[i]) < 0.00001f);
    }

    return 0;
}

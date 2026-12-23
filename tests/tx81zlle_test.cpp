#include "../src/tx81zlle.h"
#include <assert.h>
#include <math.h>

int main()
{
    CTX81ZLLEChip chip(44100);
    assert(chip.GetOutputRate() == 44100);
    assert(chip.GetChipClock() == CTX81ZLLEChip::DefaultClockHz);
    assert(chip.GetNativeSampleRate() == CTX81ZLLEChip::DefaultClockHz / 64);
    assert(chip.WriteRegister(0x15, 0x01));
    assert(chip.WriteRegister(0x0a, 0x04));

    float left[256], right[256];
    chip.Generate(left, right, 256);
    for (unsigned i = 0; i < 256; ++i)
    {
        assert(isfinite(left[i]) && isfinite(right[i]));
        assert(left[i] >= -1.0f && left[i] <= 1.0f);
        assert(right[i] >= -1.0f && right[i] <= 1.0f);
    }

    assert(chip.SetOutputRate(48000));
    chip.Generate(left, right, 256);
    chip.Reset();
    chip.Generate(left, right, 256);
    return 0;
}

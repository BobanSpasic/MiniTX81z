#include "../src/tx81zvoiceext.h"
#include <assert.h>
#include <string.h>

int main()
{
    uint8_t voice[CTX81ZVoiceExt::VoiceSize] = {0};
    uint8_t aced2[CTX81ZVoiceExt::ACED2Size] = {45, 46, 50, 47, 1, 0, 1, 0, 0x0b, 0};
    assert(CTX81ZVoiceExt::LoadACED2(voice, aced2));
    uint8_t out2[CTX81ZVoiceExt::ACED2Size];
    assert(CTX81ZVoiceExt::ExportACED2(voice, out2));
    assert(memcmp(aced2, out2, 9) == 0);
    assert(out2[9] == 0);
    // Fixed range mode bits share AMEM bytes with ACED fields; LS sign bits
    // are embedded in each operator's packed VMEM byte.
    assert((voice[73] & 0x40) != 0 && (voice[75] & 0x40) == 0);
    assert((voice[77] & 0x40) != 0 && (voice[79] & 0x40) == 0);
    assert((voice[9] & 0x40) != 0 && (voice[19] & 0x40) != 0);
    assert((voice[29] & 0x40) == 0 && (voice[39] & 0x40) != 0);
    CTX81ZVoiceExt::TACED2 decoded2;
    assert(CTX81ZVoiceExt::GetACED2(voice, &decoded2));
    assert(decoded2.LevelScalingSign == 0x0b && decoded2.FixedRangeMode[2] == 1);

    uint8_t aced3[CTX81ZVoiceExt::ACED3Size] = {12, 50, 90, 1, 75, 88, 77};
    aced3[7] = 2; // WT11 LFO control is validated but not stored in AMEM3.
    aced3[8] = 123; // ACED3 reserved bytes are not stored.
    assert(CTX81ZVoiceExt::LoadACED3(voice, aced3));
    uint8_t out3[CTX81ZVoiceExt::ACED3Size];
    assert(CTX81ZVoiceExt::ExportACED3(voice, out3));
    assert(memcmp(aced3, out3, 7) == 0);
    for (unsigned i = 7; i < 20; ++i) assert(out3[i] == 0);
    CTX81ZVoiceExt::TACED3 decoded3;
    assert(CTX81ZVoiceExt::GetACED3(voice, &decoded3));
    assert(decoded3.EffectSelect == 12 && decoded3.StereoMix == 1);

    const uint8_t delay[2] = {1, 1};
    assert(CTX81ZVoiceExt::LoadDelay(voice, delay));
    uint8_t delayOut[2];
    assert(CTX81ZVoiceExt::ExportDelay(voice, delayOut));
    assert(memcmp(delay, delayOut, 2) == 0);

    const uint8_t efeds[3] = {5, 40, 100};
    assert(CTX81ZVoiceExt::LoadEFEDS(voice, efeds));
    uint8_t efedsOut[3];
    assert(CTX81ZVoiceExt::ExportEFEDS(voice, efedsOut));
    assert(memcmp(efeds, efedsOut, 3) == 0);

    uint8_t invalid[10];
    memcpy(invalid, aced2, 10); invalid[2] = 101;
    assert(!CTX81ZVoiceExt::LoadACED2(voice, invalid));
    memcpy(invalid, aced2, 10); invalid[4] = 2;
    assert(!CTX81ZVoiceExt::LoadACED2(voice, invalid));
    memcpy(invalid, aced2, 10); invalid[9] = 100;
    assert(!CTX81ZVoiceExt::LoadACED2(voice, invalid));
    uint8_t invalidWT11[20] = {0}; invalidWT11[7] = 3;
    assert(!CTX81ZVoiceExt::LoadACED3(voice, invalidWT11));
    uint8_t invalid3[20] = {33};
    assert(!CTX81ZVoiceExt::LoadACED3(voice, invalid3));
    return 0;
}

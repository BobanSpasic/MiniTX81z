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
    assert(memcmp(aced2, out2, 10) == 0);
    // DX11 ACED2 bytes 4..9 are reserved: preserve them without mapping
    // them into operator fixed-range or level-scaling flags.
    assert((voice[73] & 0x40) == 0 && (voice[75] & 0x40) == 0);
    assert((voice[77] & 0x40) == 0 && (voice[79] & 0x40) == 0);
    assert((voice[9] & 0x60) == 0 && (voice[19] & 0x60) == 0);
    assert((voice[29] & 0x60) == 0 && (voice[39] & 0x60) == 0);
    CTX81ZVoiceExt::TACED2 decoded2;
    assert(CTX81ZVoiceExt::GetACED2(voice, &decoded2));
    assert(decoded2.Reserved[0] == 1 && decoded2.Reserved[4] == 0x0b && decoded2.Reserved[5] == 0);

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

    uint8_t invalid[10];
    memcpy(invalid, aced2, 10); invalid[2] = 101;
    assert(!CTX81ZVoiceExt::LoadACED2(voice, invalid));
    memcpy(invalid, aced2, 10); invalid[4] = 2;
    assert(CTX81ZVoiceExt::LoadACED2(voice, invalid));
    assert(CTX81ZVoiceExt::ExportACED2(voice, out2) && out2[4] == 2);
    memcpy(invalid, aced2, 10); invalid[9] = 100;
    assert(CTX81ZVoiceExt::LoadACED2(voice, invalid));
    memcpy(invalid, aced2, 10); invalid[9] = 128;
    assert(!CTX81ZVoiceExt::LoadACED2(voice, invalid));
    uint8_t invalidWT11[20] = {0}; invalidWT11[7] = 3;
    assert(!CTX81ZVoiceExt::LoadACED3(voice, invalidWT11));
    uint8_t invalid3[20] = {33};
    assert(!CTX81ZVoiceExt::LoadACED3(voice, invalid3));
    return 0;
}

//
// tx81zvoiceext.cpp
//
// Bidirectional mapping between expanded DX11/V50 edit groups and the
// corresponding fields in the 128-byte compact VMEM/AMEM/AMEM3 record.
//
// Important layout:
//   0..72   VMEM
//   73..83  AMEM (ACED operator extensions and ACED global fields)
//   84..127 AMEM3 (DX11 ACED2, family-specific ACED3 and reserved fields)
//
// ACED2 and ACED3 are model-family extensions. Their presence in the
// Pascal reference does not make every field valid on every 4-op model.
//
#include "tx81zvoiceext.h"
#include <string.h>

static bool Is7Bit(const uint8_t *p, unsigned n)
{
    if (!p) return false;
    for (unsigned i = 0; i < n; ++i) if (p[i] & 0x80) return false;
    return true;
}

bool CTX81ZVoiceExt::LoadACED2(uint8_t voice[VoiceSize], const uint8_t data[ACED2Size])
{
    if (!voice || !Is7Bit(data, ACED2Size)) return false;
    if (data[0] > 99 || data[1] > 99 || data[2] > 100 || data[3] > 99) return false;

    // DX11 defines ACED2 bytes 0..3 only. Preserve bytes 4..9 as reserved;
    // they must not alter the ACED or VMEM operator fields.
    memcpy(voice + 84, data, ACED2Size);
    return true;
}

bool CTX81ZVoiceExt::ExportACED2(const uint8_t voice[VoiceSize], uint8_t data[ACED2Size])
{
    if (!voice || !data || !Is7Bit(voice, VoiceSize)) return false;
    memcpy(data, voice + 84, ACED2Size);
    return Is7Bit(data, ACED2Size)
        && data[0] <= 99 && data[1] <= 99 && data[2] <= 100 && data[3] <= 99;
}

bool CTX81ZVoiceExt::LoadACED3(uint8_t voice[VoiceSize], const uint8_t data[ACED3Size])
{
    if (!voice || !Is7Bit(data, ACED3Size)) return false;
    if (data[0] > 32 || data[1] > 100 || data[2] > 100 || data[3] > 1
        || data[4] > 75 || data[5] > 99 || data[6] > 99 || data[7] > 2) return false;
    // Only the seven defined effect values have compact AMEM3 locations.
    // ACED3's 13 trailing reserved bytes are not stored in the bank record.
    memcpy(voice + 94, data, 7);
    return true;
}

bool CTX81ZVoiceExt::ExportACED3(const uint8_t voice[VoiceSize], uint8_t data[ACED3Size])
{
    if (!voice || !data || !Is7Bit(voice, VoiceSize)) return false;
    memcpy(data, voice + 94, 7);
    memset(data + 7, 0, 13);
    return data[0] <= 32 && data[1] <= 100 && data[2] <= 100 && data[3] <= 1
        && data[4] <= 75 && data[5] <= 99 && data[6] <= 99;
}

bool CTX81ZVoiceExt::GetACED2(const uint8_t voice[VoiceSize], TACED2 *r)
{
    if (!voice || !r) return false;
    uint8_t data[ACED2Size];
    if (!ExportACED2(voice, data)) return false;
    r->AftertouchPitch=data[0]; r->AftertouchAmplitude=data[1];
    r->AftertouchPitchBias=data[2]; r->AftertouchEGBias=data[3];
    memcpy(r->Reserved, data + 4, sizeof(r->Reserved));
    return true;
}

bool CTX81ZVoiceExt::GetACED3(const uint8_t voice[VoiceSize], TACED3 *r)
{
    if (!voice || !r) return false;
    uint8_t data[ACED3Size];
    if (!ExportACED3(voice, data)) return false;
    r->EffectSelect=data[0]; r->Balance=data[1]; r->OutputLevel=data[2]; r->StereoMix=data[3];
    for(unsigned i=0;i<3;++i) r->EffectParameter[i]=data[4+i];
    memcpy(r->Reserved,data+7,13);
    return true;
}

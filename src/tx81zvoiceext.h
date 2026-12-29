//
// tx81zvoiceext.h
//
// Accessors for the extended 4-op VMEM record fields documented by
// MDX_Tool_4OP. VMEM (73 bytes), AMEM (11 bytes), and AMEM3 (44 bytes)
// form one 128-byte voice record. ACED2/ACED3 are expanded edit views
// of fields embedded in AMEM/AMEM3, not independent parameter banks.
//
// Copyright (C) 2026 MiniTX81z contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zvoiceext_h
#define _tx81zvoiceext_h

#include <stdint.h>

class CTX81ZVoiceExt
{
public:
    static const unsigned VoiceSize = 128;
    static const unsigned ACED2Size = 10;
    static const unsigned ACED3Size = 20;

    struct TACED2
    {
        uint8_t AftertouchPitch;
        uint8_t AftertouchAmplitude;
        uint8_t AftertouchPitchBias;
        uint8_t AftertouchEGBias;
        // DX11 defines only the first four ACED2 parameters. Bytes 4..9
        // are reserved and are preserved verbatim for lossless round-trips.
        uint8_t Reserved[6];
    };

    struct TACED3
    {
        uint8_t EffectSelect;
        uint8_t Balance;
        uint8_t OutputLevel;
        uint8_t StereoMix;
        uint8_t EffectParameter[3];
        uint8_t Reserved[13];
    };


    static bool LoadACED2(uint8_t voice[VoiceSize], const uint8_t data[ACED2Size]);
    static bool ExportACED2(const uint8_t voice[VoiceSize], uint8_t data[ACED2Size]);
    static bool LoadACED3(uint8_t voice[VoiceSize], const uint8_t data[ACED3Size]);
    static bool ExportACED3(const uint8_t voice[VoiceSize], uint8_t data[ACED3Size]);
    static bool GetACED2(const uint8_t voice[VoiceSize], TACED2 *result);
    static bool GetACED3(const uint8_t voice[VoiceSize], TACED3 *result);
};

#endif

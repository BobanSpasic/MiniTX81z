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
    static const unsigned DELAYSize = 2;
    static const unsigned EFEDSSize = 3;

    struct TACED2
    {
        uint8_t AftertouchPitch;
        uint8_t AftertouchAmplitude;
        uint8_t AftertouchPitchBias;
        uint8_t AftertouchEGBias;
        uint8_t FixedRangeMode[4]; // OP4, OP2, OP3, OP1
        uint8_t LevelScalingSign;  // bit 0..3: OP4, OP2, OP3, OP1
        uint8_t Reserved;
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

    struct TDelay { uint8_t Switch; uint8_t LongShort; };
    struct TEFEDS { uint8_t Preset; uint8_t Time; uint8_t Balance; };

    static bool LoadACED2(uint8_t voice[VoiceSize], const uint8_t data[ACED2Size]);
    static bool ExportACED2(const uint8_t voice[VoiceSize], uint8_t data[ACED2Size]);
    static bool LoadACED3(uint8_t voice[VoiceSize], const uint8_t data[ACED3Size]);
    static bool ExportACED3(const uint8_t voice[VoiceSize], uint8_t data[ACED3Size]);
    static bool LoadDelay(uint8_t voice[VoiceSize], const uint8_t data[DELAYSize]);
    static bool ExportDelay(const uint8_t voice[VoiceSize], uint8_t data[DELAYSize]);
    static bool LoadEFEDS(uint8_t voice[VoiceSize], const uint8_t data[EFEDSSize]);
    static bool ExportEFEDS(const uint8_t voice[VoiceSize], uint8_t data[EFEDSSize]);
    static bool GetACED2(const uint8_t voice[VoiceSize], TACED2 *result);
    static bool GetACED3(const uint8_t voice[VoiceSize], TACED3 *result);
};

#endif

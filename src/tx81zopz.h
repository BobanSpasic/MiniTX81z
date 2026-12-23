//
// tx81zopz.h
//
// Low-level Yamaha YM2414 (OPZ) chip wrapper used by the TX81Z engine.
// Register programming and voice/performance interpretation are implemented
// by the higher-level TX81Z engine, not by this class.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zopz_h
#define _tx81zopz_h

#include <stdint.h>
#include "ymfm_opz.h"
#include "tx81zregister.h"

class CTX81ZOPZChip : public CTX81ZRegisterSink, private ymfm::ymfm_interface
{
public:
    static const uint32_t DefaultClockHz = 7159090;

    CTX81ZOPZChip(uint32_t outputRate, uint32_t chipClock = DefaultClockHz);
    ~CTX81ZOPZChip();

    void Reset();
    bool SetOutputRate(uint32_t outputRate);
    void SetClock(uint32_t chipClock);

    // Writes one byte to the YM2414 register interface (address then data).
    bool WriteRegister(uint8_t address, uint8_t data) override;

    // Render resampled stereo float output. The caller must serialize this
    // with WriteRegister/Reset; no locks are taken in the audio callback.
    void Generate(float *left, float *right, uint32_t frames);

    uint32_t GetOutputRate() const { return m_OutputRate; }
    uint32_t GetChipClock() const { return m_ChipClock; }
    uint32_t GetNativeSampleRate() const { return m_NativeRate; }

private:
    struct TSample
    {
        int32_t left;
        int32_t right;
    };

    TSample RenderNativeSample();
    void PrimeResampler();

private:
    ymfm::ym2414 m_Chip;
    uint32_t m_OutputRate;
    uint32_t m_ChipClock;
    uint32_t m_NativeRate;
    uint64_t m_Phase;
    TSample m_Previous;
    TSample m_Next;
    bool m_bPrimed;
};

#endif // _tx81zopz_h

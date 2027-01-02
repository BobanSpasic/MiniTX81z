//
// tx81zlle.h
//
// Gate-level YM2414B/OPZ wrapper for TX81Z synthesis.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zlle_h
#define _tx81zlle_h

#include <stdint.h>
#include <circle/spinlock.h>
extern "C"
{
#include "opz_lle.h"
#include "tx81zregister.h"
}

class CTX81ZLLEChip : public CTX81ZRegisterSink
{
public:
    static const uint32_t DefaultClockHz = 7159090;
    CTX81ZLLEChip(uint32_t outputRate, uint32_t chipClock = DefaultClockHz);
    ~CTX81ZLLEChip();
    void Reset();
    bool SetOutputRate(uint32_t outputRate);
    void SetClock(uint32_t chipClock);
    bool WriteRegister(uint8_t address, uint8_t data) override;
    void Generate(float *left, float *right, uint32_t frames);
    void GenerateMono(float *mono, uint32_t frames);
    bool GetLFOValue(uint8_t *value) override;
    bool ConsumeTimerInterrupts(uint32_t *count) override;
    uint32_t GetOutputRate() const { return m_OutputRate; }
    uint32_t GetChipClock() const { return m_ChipClock; }
    uint32_t GetNativeSampleRate() const { return m_NativeRate; }
private:
    struct TQueuedWrite { uint8_t Address; uint8_t Data; bool AddressSent; };
    struct TSample { int32_t Left; int32_t Right; };
    void ResetUnlocked();
    bool QueueRegisterUnlocked(uint8_t address, uint8_t data);
    TSample RenderNativeSample();
    void PrimeResampler();
private:
    CSpinLock m_SpinLock;
    ym2414_t m_Chip;
    TQueuedWrite m_Writes[512];
    uint16_t m_WriteHead, m_WriteTail, m_WriteCount;
    int m_Delay, m_IsWaiting;
    uint32_t m_DacValue;
    int32_t m_DacOut1, m_DacOut2;
    uint32_t m_OutputRate, m_ChipClock, m_NativeRate;
    uint64_t m_Phase;
    TSample m_Previous, m_Next;
    bool m_bPrimed;
    int m_LastIRQ;
    uint32_t m_TimerInterruptCount;
};

#endif // _tx81zlle_h

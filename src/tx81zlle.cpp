//
// tx81zlle.cpp
//
// Gate-level YM2414B/OPZ bus, DAC and resampling wrapper.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zlle.h"
#include <string.h>

CTX81ZLLEChip::CTX81ZLLEChip(uint32_t outputRate, uint32_t chipClock)
: m_WriteHead(0), m_WriteTail(0), m_WriteCount(0), m_Delay(0), m_IsWaiting(0),
  m_DacValue(0), m_DacOut1(0), m_DacOut2(0), m_OutputRate(outputRate),
  m_ChipClock(chipClock), m_NativeRate(0), m_Phase(0),
  m_Previous{0, 0}, m_Next{0, 0}, m_bPrimed(false),
  m_LastIRQ(0), m_TimerInterruptCount(0)
{
    Reset();
}

CTX81ZLLEChip::~CTX81ZLLEChip() {}

void CTX81ZLLEChip::ResetUnlocked()
{
    memset(&m_Chip, 0, sizeof(m_Chip));
    m_Chip.input.n_ic = 0;
    m_Chip.input.n_rd = 1;
    m_Chip.input.n_wr = 1;
    m_Chip.input.n_cs = 1;
    for (unsigned i = 0; i < 1200; ++i)
    {
        OPZLLE_Clock(&m_Chip, 1);
        OPZLLE_Clock(&m_Chip, 0);
        // The firmware CMI service is driven by the YM2414 timer IRQ.
        // Preserve each asserted edge; audio-block polling must not lose
        // multiple timer events that occurred between host callbacks.
        const int irq = m_Chip.o_irq_pull != 0;
        if (irq && !m_LastIRQ && m_TimerInterruptCount != 0xffffffffu)
            ++m_TimerInterruptCount;
        m_LastIRQ = irq;
    }
    m_Chip.input.n_ic = 1;
    m_Chip.input.sh2 = 0;
    m_WriteHead = m_WriteTail = m_WriteCount = 0;
    m_Delay = m_IsWaiting = 0;
    m_DacValue = 0;
    m_DacOut1 = m_DacOut2 = 0;
    m_NativeRate = m_ChipClock / 64;
    m_Phase = 0;
    m_Previous.Left = m_Previous.Right = 0;
    m_Next.Left = m_Next.Right = 0;
    m_bPrimed = false;
    m_LastIRQ = m_Chip.o_irq_pull;
    m_TimerInterruptCount = 0;
    QueueRegisterUnlocked(0x15, 0x01); // OPZ mode
    QueueRegisterUnlocked(0x0a, 0x04); // mono output enable
    QueueRegisterUnlocked(0x18, 0x00);
    QueueRegisterUnlocked(0x16, 0x00);
    QueueRegisterUnlocked(0x19, 0x7f);
    QueueRegisterUnlocked(0x19, 0xff);
    QueueRegisterUnlocked(0x17, 0x7f);
    QueueRegisterUnlocked(0x17, 0xff);
}

void CTX81ZLLEChip::Reset()
{
    m_SpinLock.Acquire(); ResetUnlocked(); m_SpinLock.Release();
}

bool CTX81ZLLEChip::SetOutputRate(uint32_t outputRate)
{
    if (outputRate == 0) return false;
    m_SpinLock.Acquire();
    m_OutputRate = outputRate; m_Phase = 0; m_bPrimed = false;
    m_SpinLock.Release();
    return true;
}

void CTX81ZLLEChip::SetClock(uint32_t chipClock)
{
    if (chipClock == 0) return;
    m_SpinLock.Acquire(); m_ChipClock = chipClock; ResetUnlocked(); m_SpinLock.Release();
}

bool CTX81ZLLEChip::QueueRegisterUnlocked(uint8_t address, uint8_t data)
{
    if (m_WriteCount >= sizeof(m_Writes) / sizeof(m_Writes[0])) return false;
    TQueuedWrite &write = m_Writes[m_WriteTail];
    write.Address = address; write.Data = data; write.AddressSent = false;
    m_WriteTail = (m_WriteTail + 1) % (sizeof(m_Writes) / sizeof(m_Writes[0]));
    ++m_WriteCount;
    return true;
}

bool CTX81ZLLEChip::WriteRegister(uint8_t address, uint8_t data)
{
    m_SpinLock.Acquire();
    const bool result = QueueRegisterUnlocked(address, data);
    m_SpinLock.Release();
    return result;
}

CTX81ZLLEChip::TSample CTX81ZLLEChip::RenderNativeSample()
{
    unsigned cycles = 0;
    while (cycles++ < 256)
    {
        const int lastSH1 = m_Chip.o_sh1;
        const int lastSH2 = m_Chip.o_sh2_pull;
        const int lastSY = m_Chip.o_sy;
        if (m_Delay > 0)
        {
            --m_Delay; m_Chip.input.n_cs = 0; m_Chip.input.n_wr = 1;
            m_Chip.input.n_rd = m_Delay & 1; m_Chip.input.a0 = 1;
        }
        else if (m_IsWaiting)
        {
            m_Chip.input.n_cs = 0; m_Chip.input.n_wr = 1;
            m_Chip.input.n_rd = !(m_IsWaiting & 1); m_Chip.input.a0 = 1;
            m_IsWaiting = (m_IsWaiting == 2) ? 3 : 2;
        }
        else if (m_WriteCount != 0)
        {
            TQueuedWrite &write = m_Writes[m_WriteHead];
            m_Chip.input.n_cs = 0; m_Chip.input.n_rd = 1; m_Chip.input.n_wr = 0;
            if (write.AddressSent)
            {
                m_Chip.input.a0 = 1; m_Chip.input.data = write.Data;
                m_WriteHead = (m_WriteHead + 1) % (sizeof(m_Writes) / sizeof(m_Writes[0]));
                --m_WriteCount;
            }
            else
            {
                m_Chip.input.a0 = 0; m_Chip.input.data = write.Address;
                write.AddressSent = true;
            }
            m_Delay = 8; m_IsWaiting = 1;
        }
        else
        {
            m_Chip.input.n_cs = 1; m_Chip.input.n_rd = 1; m_Chip.input.n_wr = 1;
        }

        OPZLLE_Clock(&m_Chip, 1);
        OPZLLE_Clock(&m_Chip, 0);
        if (m_Delay <= 0 && (m_IsWaiting & 2) && !(m_Chip.o_data & 0x80)) m_IsWaiting = 0;
        if (m_Chip.o_sy && !lastSY)
        {
            m_DacValue >>= 1; m_DacValue |= (m_Chip.o_so & 1) << 17;
        }
        if (m_Chip.o_sh2_pull && !lastSH2)
        {
            const int exponent = (m_DacValue >> 14) & 7;
            int mantissa = ((m_DacValue >> 4) & 1023) - 512;
            m_DacOut2 = (mantissa * (1 << exponent)) / 2;
        }
        if (!m_Chip.o_sh1 && lastSH1)
        {
            const int exponent = (m_DacValue >> 14) & 7;
            int mantissa = ((m_DacValue >> 4) & 1023) - 512;
            m_DacOut1 = (mantissa << exponent) >> 1;
            break;
        }
    }
    if (m_DacOut1 < -32768) m_DacOut1 = -32768;
    if (m_DacOut1 > 32767) m_DacOut1 = 32767;
    if (m_DacOut2 < -32768) m_DacOut2 = -32768;
    if (m_DacOut2 > 32767) m_DacOut2 = 32767;
    TSample result = { m_DacOut2, m_DacOut1 };
    return result;
}

void CTX81ZLLEChip::PrimeResampler()
{
    m_Previous = RenderNativeSample(); m_Next = RenderNativeSample();
    m_Phase = 0; m_bPrimed = true;
}

void CTX81ZLLEChip::Generate(float *left, float *right, uint32_t frames)
{
    if (left == 0 || right == 0) return;
    m_SpinLock.Acquire();
    if (m_OutputRate == 0 || m_NativeRate == 0)
    {
        for (uint32_t i = 0; i < frames; ++i) left[i] = right[i] = 0.0f;
        m_SpinLock.Release(); return;
    }
    if (!m_bPrimed) PrimeResampler();
    for (uint32_t i = 0; i < frames; ++i)
    {
        const float fraction = static_cast<float>(m_Phase) / static_cast<float>(m_OutputRate);
        const float l = static_cast<float>(m_Previous.Left)
                      + static_cast<float>(m_Next.Left - m_Previous.Left) * fraction;
        const float r = static_cast<float>(m_Previous.Right)
                      + static_cast<float>(m_Next.Right - m_Previous.Right) * fraction;
        left[i] = l / 32768.0f; right[i] = r / 32768.0f;
        m_Phase += m_NativeRate;
        while (m_Phase >= m_OutputRate)
        {
            m_Phase -= m_OutputRate; m_Previous = m_Next; m_Next = RenderNativeSample();
        }
    }
    m_SpinLock.Release();
}

bool CTX81ZLLEChip::GetLFOValue(uint8_t *value)
{
    if (value == 0) return false;
    m_SpinLock.Acquire();
    // YM2414-LLE stores the unscaled primary LFO waveform in pm: bit 7 is
    // polarity and bits 0..6 are magnitude. Map that bipolar sample to the
    // centred 0..127 control domain used by the DX11 Pan source.
    const unsigned raw = static_cast<unsigned>(m_Chip.lfo1.pm) & 0xffu;
    const int magnitude = static_cast<int>(raw & 0x7fu);
    const int signedValue = (raw & 0x80u) != 0 ? -magnitude : magnitude;
    int position = 64 + (signedValue * 63) / 127;
    if (position < 0) position = 0;
    if (position > 127) position = 127;
    *value = static_cast<uint8_t>(position);
    m_SpinLock.Release();
    return true;
}

bool CTX81ZLLEChip::ConsumeTimerInterrupts(uint32_t *count)
{
    if (count == 0) return false;
    m_SpinLock.Acquire();
    *count = m_TimerInterruptCount;
    m_TimerInterruptCount = 0;
    m_SpinLock.Release();
    return true;
}

void CTX81ZLLEChip::GenerateMono(float *mono, uint32_t frames)
{
    if (mono == 0) return;
    float left[128], right[128];
    while (frames != 0)
    {
        const uint32_t count = frames > 128 ? 128 : frames;
        Generate(left, right, count);
        for (uint32_t i = 0; i < count; ++i)
            mono[i] = (left[i] + right[i]) * 0.5f;
        mono += count;
        frames -= count;
    }
}

//
// tx81zopz.cpp
//
// YM2414/OPZ chip wrapper and native-rate to MiniDexed-rate resampler.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#include "tx81zopz.h"

CTX81ZOPZChip::CTX81ZOPZChip(uint32_t outputRate, uint32_t chipClock)
: m_Chip(*this),
  m_OutputRate(outputRate),
  m_ChipClock(chipClock),
  m_NativeRate(0),
  m_Phase(0),
  m_Previous{0, 0},
  m_Next{0, 0},
  m_bPrimed(false)
{
    Reset();
}

CTX81ZOPZChip::~CTX81ZOPZChip()
{
}

void CTX81ZOPZChip::Reset()
{
    m_Chip.reset();
    m_NativeRate = m_Chip.sample_rate(m_ChipClock);
    m_Phase = 0;
    m_Previous.left = m_Previous.right = 0;
    m_Next.left = m_Next.right = 0;
    m_bPrimed = false;
}

bool CTX81ZOPZChip::SetOutputRate(uint32_t outputRate)
{
    if (outputRate == 0)
        return false;
    m_OutputRate = outputRate;
    m_Phase = 0;
    m_bPrimed = false;
    return true;
}

void CTX81ZOPZChip::SetClock(uint32_t chipClock)
{
    if (chipClock == 0)
        return;
    m_ChipClock = chipClock;
    Reset();
}

bool CTX81ZOPZChip::WriteRegister(uint8_t address, uint8_t data)
{
    m_Chip.write_address(address);
    m_Chip.write_data(data);
    return true;
}

CTX81ZOPZChip::TSample CTX81ZOPZChip::RenderNativeSample()
{
    ymfm::ym2414::output_data output;
    m_Chip.generate(&output);
    TSample result = { output.data[0], output.data[1] };
    return result;
}

void CTX81ZOPZChip::PrimeResampler()
{
    m_Previous = RenderNativeSample();
    m_Next = RenderNativeSample();
    m_Phase = 0;
    m_bPrimed = true;
}

void CTX81ZOPZChip::Generate(float *left, float *right, uint32_t frames)
{
    if (left == 0 || right == 0)
        return;

    if (m_OutputRate == 0 || m_NativeRate == 0)
    {
        for (uint32_t i = 0; i < frames; ++i)
            left[i] = right[i] = 0.0f;
        return;
    }

    if (!m_bPrimed)
        PrimeResampler();

    for (uint32_t i = 0; i < frames; ++i)
    {
        const float fraction = static_cast<float>(m_Phase)
                             / static_cast<float>(m_OutputRate);
        const float l = static_cast<float>(m_Previous.left)
                      + (static_cast<float>(m_Next.left - m_Previous.left) * fraction);
        const float r = static_cast<float>(m_Previous.right)
                      + (static_cast<float>(m_Next.right - m_Previous.right) * fraction);

        left[i] = l / 32768.0f;
        right[i] = r / 32768.0f;

        m_Phase += m_NativeRate;
        while (m_Phase >= m_OutputRate)
        {
            m_Phase -= m_OutputRate;
            m_Previous = m_Next;
            m_Next = RenderNativeSample();
        }
    }
}

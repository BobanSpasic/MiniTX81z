//
// tx81zfirmwaretimerclock.h
//
// Sample-rate-independent host clock for the TX81Z CPU Timer 2 CMI and
// Timer 1 OCI domains. It reports ordered firmware timer events; it does not
// execute their handlers or infer undocumented first-event phases.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef TX81ZFIRMWARETIMERCLOCK_H
#define TX81ZFIRMWARETIMERCLOCK_H

#include <stdint.h>

class CTX81ZFirmwareTimerClock
{
public:
    enum
    {
        CPUCrystalHz = 7159090,
        EClockDivider = 4,
        CMIPeriodEClocks = 72 * 128,
        OCIPeriodEClocks = 14139,
        EventCMI = 0x01,
        EventOCI = 0x02
    };

    struct TEvent
    {
        uint64_t EClock;
        uint8_t Sources; // EventCMI, EventOCI, or both if deadlines coincide.
    };

    CTX81ZFirmwareTimerClock()
    : m_SampleRate(0), m_FrameRemainder(0), m_EClock(0),
      m_NextCMI(0), m_NextOCI(0), m_OCIArmed(false),
      m_Initialized(false)
    {
    }

    // The first CMI deadline is explicit because the firmware timer's
    // startup phase must not be guessed from an audio callback boundary.
    bool Initialize(uint32_t sampleRate, uint32_t firstCMICycles)
    {
        if (sampleRate == 0 || firstCMICycles == 0)
            return false;
        m_SampleRate = sampleRate;
        m_FrameRemainder = 0;
        m_EClock = 0;
        m_NextCMI = firstCMICycles;
        m_NextOCI = 0;
        m_OCIArmed = false;
        m_Initialized = true;
        return true;
    }

    // Timer 1 is a one-shot compare source. Its first compare distance is
    // supplied by the firmware-state owner; later compares use 14139 E clocks.
    bool ArmOCI(uint32_t firstCompareCycles)
    {
        if (!m_Initialized || firstCompareCycles == 0)
            return false;
        m_NextOCI = m_EClock + firstCompareCycles;
        m_OCIArmed = true;
        return true;
    }

    void DisarmOCI()
    {
        m_OCIArmed = false;
        m_NextOCI = 0;
    }

    // Convert rendered frames to elapsed HD63B03 E clocks using an exact
    // rational accumulator: 7,159,090 / (4 * sampleRate). Fractional E
    // clocks are carried between blocks, so block partitioning is invariant.
    bool AdvanceFrames(uint32_t frames)
    {
        if (!m_Initialized)
            return false;
        const uint64_t denominator =
            static_cast<uint64_t>(EClockDivider) * m_SampleRate;
        const uint64_t numerator =
            static_cast<uint64_t>(frames) * CPUCrystalHz + m_FrameRemainder;
        m_EClock += numerator / denominator;
        m_FrameRemainder = numerator % denominator;
        return true;
    }

    // Returns the chronologically next due source(s). Coincident CMI/OCI
    // deadlines are reported together; the caller must apply the MCU's
    // interrupt-priority/serialization rule rather than relying on an
    // arbitrary host-side tie-break.
    bool PopDueEvent(TEvent *event)
    {
        if (!m_Initialized || event == 0)
            return false;
        const bool cmiDue = m_NextCMI <= m_EClock;
        const bool ociDue = m_OCIArmed && m_NextOCI <= m_EClock;
        if (!cmiDue && !ociDue)
            return false;

        if (cmiDue && ociDue && m_NextCMI == m_NextOCI)
        {
            event->EClock = m_NextCMI;
            event->Sources = EventCMI | EventOCI;
            m_NextCMI += CMIPeriodEClocks;
            m_NextOCI += OCIPeriodEClocks;
        }
        else if (cmiDue && (!ociDue || m_NextCMI < m_NextOCI))
        {
            event->EClock = m_NextCMI;
            event->Sources = EventCMI;
            m_NextCMI += CMIPeriodEClocks;
        }
        else
        {
            event->EClock = m_NextOCI;
            event->Sources = EventOCI;
            m_NextOCI += OCIPeriodEClocks;
        }
        return true;
    }

    uint64_t GetEClock() const { return m_EClock; }
    bool IsOCIArmed() const { return m_OCIArmed; }
    bool IsInitialized() const { return m_Initialized; }

private:
    uint32_t m_SampleRate;
    uint64_t m_FrameRemainder;
    uint64_t m_EClock;
    uint64_t m_NextCMI;
    uint64_t m_NextOCI;
    bool m_OCIArmed;
    bool m_Initialized;
};

#endif // TX81ZFIRMWARETIMERCLOCK_H

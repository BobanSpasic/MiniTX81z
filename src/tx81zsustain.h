//
// tx81zsustain.h
//
// Isolated per-instrument CC64 requested/applied state transition.
// This does not release audio slots or modify mono-note history.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zsustain_h
#define _tx81zsustain_h

#include <stdint.h>

class CTX81ZSustainState
{
public:
    static const uint8_t PedalDownThreshold = 64;

    enum ETransition
    {
        NoTransition = 0,
        PedalDown,
        PedalUp,
        InvalidValue
    };

    CTX81ZSustainState()
    : m_Requested(false)
    , m_Applied(false)
    {
    }

    void Reset(bool enabled = false)
    {
        m_Requested = enabled;
        m_Applied = enabled;
    }

    bool IsRequested() const { return m_Requested; }
    bool IsApplied() const { return m_Applied; }

    // Mirrors RX_CC_SUSTAIN's 0x40 threshold and F_885F's
    // requested (M0041) versus applied (M0049) state comparison.
    // The caller owns one instance per selected live instrument and
    // performs slot release only when PedalUp is returned.
    ETransition ApplyMidiCC64(uint8_t value)
    {
        if (value > 127) return InvalidValue;

        m_Requested = value >= PedalDownThreshold;
        if (m_Requested == m_Applied)
            return NoTransition;

        m_Applied = m_Requested;
        return m_Applied ? PedalDown : PedalUp;
    }

private:
    bool m_Requested;
    bool m_Applied;
};

#endif // _tx81zsustain_h

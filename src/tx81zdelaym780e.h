//
// tx81zdelaym780e.h
//
// Exact HI-bank firmware F_9CF5 conversion from VCED Breath Pitch Bias
// (byte $37) to the 16-bit M780E increment.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelaym780e_h
#define _tx81zdelaym780e_h

#include <stdint.h>

class CTX81ZDelayM780E
{
public:
    // F_9CF5 assembly sequence:
    //   A = $63 - voice[$37]
    //   B = ((A & $70) >> 4); B = 7 - B
    //   A = ((A & $0F) | $10) << 1; D = A:$00
    //   repeat B times: logical 16-bit LSRD
    // Voice byte $37 is a legal VCED value in the inclusive range 0..99.
    static bool CalculateFromBreathPitchBias(uint8_t breathPitchBias,
                                              uint16_t *m780e)
    {
        if (m780e == 0 || breathPitchBias > 99u)
            return false;

        const uint8_t difference = static_cast<uint8_t>(0x63u - breathPitchBias);
        const unsigned shiftField = (difference & 0x70u) >> 4;
        const unsigned shiftCount = 7u - shiftField;
        const uint8_t mantissa = static_cast<uint8_t>(
            ((difference & 0x0Fu) | 0x10u) << 1);
        uint16_t staged = static_cast<uint16_t>(mantissa) << 8;
        for (unsigned i = 0; i < shiftCount; ++i)
            staged = static_cast<uint16_t>(staged >> 1);
        *m780e = staged;
        return true;
    }
};

#endif

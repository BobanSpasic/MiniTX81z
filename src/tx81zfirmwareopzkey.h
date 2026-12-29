// TX81Z firmware-derived OPZ key-state register mapping.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TX81ZFIRMWAREOPZKEY_H
#define TX81ZFIRMWAREOPZKEY_H

#include <stdint.h>
#include "tx81zvoice.h"

class CTX81ZFirmwareOPZKey
{
public:
    enum { SlotCount = 8, FirstKeyRegister = 0x20, KeyOnBit = 0x40 };

    struct TRegisterWrite
    {
        uint8_t Address;
        uint8_t Value;
    };

    // F_95C4: PCED part byte +9 is Output Assign (0..3). For each
    // allocated performance slot firmware stores (OutputAssign << 1),
    // with the special value 3 -> 7. This helper is performance-mode only;
    // single-mode slot flags are initialized by separate firmware paths.
    static bool BuildSlotFlagsFromOutputAssign(uint8_t outputAssign,
                                                uint8_t *flags)
    {
        if (outputAssign > 3 || flags == 0) return false;
        uint8_t value = static_cast<uint8_t>(outputAssign << 1);
        if (value == 0x06) value = static_cast<uint8_t>(value | 0x01);
        *flags = value;
        return true;
    }

    // F_9A41: VCED_PARAMS +0 is Algorithm (0..7), +1 is Feedback
    // (0..7). Feedback is shifted three bits and ORed with Algorithm;
    // M7933 bit 2 contributes bit 7 to the cached M7913 register byte.
    static bool BuildM7913Value(uint8_t algorithm, uint8_t feedback,
                                uint8_t slotFlags, uint8_t *value)
    {
        if (algorithm > 7 || feedback > 7 || value == 0)
            return false;
        uint8_t result = static_cast<uint8_t>((feedback << 3) | algorithm);
        if ((slotFlags & 0x04) != 0)
            result = static_cast<uint8_t>(result | 0x80);
        *value = result;
        return true;
    }

    // Typed voice overload: uses the native VMEM algorithm and feedback
    // accessors, which are the packed equivalents of VCED bytes 52 and 53.
    static bool BuildM7913Value(const CTX81ZVoice &voice, uint8_t slotFlags,
                                uint8_t *value)
    {
        return BuildM7913Value(voice.GetAlgorithm(), voice.GetFeedback(),
                               slotFlags, value);
    }

    // F_83C0: write M7913[slot] | 0x40 to OPZ register 0x20 + slot.
    static bool BuildKeyOn(unsigned slot, uint8_t m7913Value,
                           TRegisterWrite *write)
    {
        if (slot >= SlotCount || write == 0) return false;
        write->Address = static_cast<uint8_t>(FirstKeyRegister + slot);
        write->Value = static_cast<uint8_t>(m7913Value | KeyOnBit);
        return true;
    }

    // F_8631: write M7913[slot] & 0xBF to OPZ register 0x20 + slot.
    static bool BuildKeyOff(unsigned slot, uint8_t m7913Value,
                            TRegisterWrite *write)
    {
        if (slot >= SlotCount || write == 0) return false;
        write->Address = static_cast<uint8_t>(FirstKeyRegister + slot);
        write->Value = static_cast<uint8_t>(m7913Value & ~KeyOnBit);
        return true;
    }
};

#endif

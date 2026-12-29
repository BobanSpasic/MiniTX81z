// TX81Z firmware-derived OPZ key-state register mapping.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TX81ZFIRMWAREOPZKEY_H
#define TX81ZFIRMWAREOPZKEY_H

#include <stdint.h>

class CTX81ZFirmwareOPZKey
{
public:
    enum { SlotCount = 8, FirstKeyRegister = 0x20, KeyOnBit = 0x40 };

    struct TRegisterWrite
    {
        uint8_t Address;
        uint8_t Value;
    };

    // F_95C4: derive each performance slot's M7933 byte from PCED
    // part-record byte +9. Firmware shifts left once and special-cases 3 -> 7.
    static bool BuildSlotFlagsFromPCED(uint8_t pcedByte9, uint8_t *flags)
    {
        if (pcedByte9 > 127 || flags == 0) return false;
        uint8_t value = static_cast<uint8_t>(pcedByte9 << 1);
        if (value == 0x06) value = static_cast<uint8_t>(value | 0x01);
        *flags = value;
        return true;
    }

    // F_9A41: combine adjacent VCED_PARAMS bytes and M7933 bit 2 into
    // the cached M7913 register byte. Inputs are the two raw 7-bit voice
    // parameter bytes at VCED_PARAMS + M0074 and the slot's M7933 flags.
    static bool BuildM7913Value(uint8_t parameterLow, uint8_t parameterHigh,
                                uint8_t slotFlags, uint8_t *value)
    {
        if (parameterLow > 127 || parameterHigh > 127 || value == 0)
            return false;
        uint8_t result = static_cast<uint8_t>(
            (parameterHigh << 3) | parameterLow);
        if ((slotFlags & 0x04) != 0)
            result = static_cast<uint8_t>(result | 0x80);
        *value = result;
        return true;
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

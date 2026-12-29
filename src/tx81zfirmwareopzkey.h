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

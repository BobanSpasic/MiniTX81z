#include "../src/tx81zfirmwareopzkey.h"
#include <assert.h>
#include <stdint.h>

int main()
{
    CTX81ZFirmwareOPZKey::TRegisterWrite write;
    for (unsigned slot = 0; slot < CTX81ZFirmwareOPZKey::SlotCount; ++slot)
    {
        const uint8_t base = static_cast<uint8_t>((slot * 29) & 0xbf);
        assert(CTX81ZFirmwareOPZKey::BuildKeyOn(slot, base, &write));
        assert(write.Address == 0x20 + slot);
        assert(write.Value == static_cast<uint8_t>(base | 0x40));

        assert(CTX81ZFirmwareOPZKey::BuildKeyOff(slot, base, &write));
        assert(write.Address == 0x20 + slot);
        assert(write.Value == static_cast<uint8_t>(base & 0xbf));
    }
    assert(!CTX81ZFirmwareOPZKey::BuildKeyOn(8, 0, &write));
    assert(!CTX81ZFirmwareOPZKey::BuildKeyOff(8, 0, &write));
    assert(!CTX81ZFirmwareOPZKey::BuildKeyOn(0, 0, 0));
    assert(!CTX81ZFirmwareOPZKey::BuildKeyOff(0, 0, 0));

    // F_95C4 PCED byte +9 -> M7933 flags, including the special 3 -> 7.
    for (unsigned pced = 0; pced <= 127; ++pced)
    {
        uint8_t flags = 0xff;
        assert(CTX81ZFirmwareOPZKey::BuildSlotFlagsFromPCED(
            static_cast<uint8_t>(pced), &flags));
        uint8_t expected = static_cast<uint8_t>(pced << 1);
        if (expected == 0x06) expected = 0x07;
        assert(flags == expected);
    }
    uint8_t flags = 0;
    assert(!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromPCED(128, &flags));
    assert(!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromPCED(0, 0));

    // F_9A41 packs two 7-bit VCED parameter bytes and M7933 bit 2.
    for (unsigned low = 0; low <= 127; ++low)
    {
        for (unsigned high = 0; high <= 127; ++high)
        {
            uint8_t value = 0xff;
            assert(CTX81ZFirmwareOPZKey::BuildM7913Value(
                static_cast<uint8_t>(low), static_cast<uint8_t>(high),
                0x00, &value));
            assert(value == static_cast<uint8_t>((high << 3) | low));
            assert(CTX81ZFirmwareOPZKey::BuildM7913Value(
                static_cast<uint8_t>(low), static_cast<uint8_t>(high),
                0x04, &value));
            assert(value == static_cast<uint8_t>(((high << 3) | low) | 0x80));
        }
    }
    uint8_t value = 0;
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(128, 0, 0, &value));
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(0, 128, 0, &value));
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(0, 0, 0, 0));

    // The only bit changed by either operation is the OPZ key-state bit.
    const uint8_t values[] = {0x00, 0x01, 0x2a, 0x3f, 0x80, 0xbf, 0xff};
    for (unsigned i = 0; i < sizeof(values); ++i)
    {
        assert(CTX81ZFirmwareOPZKey::BuildKeyOn(3, values[i], &write));
        assert((write.Value & 0xbf) == (values[i] & 0xbf));
        assert((write.Value & 0x40) != 0);
        assert(CTX81ZFirmwareOPZKey::BuildKeyOff(3, values[i], &write));
        assert((write.Value & 0xbf) == (values[i] & 0xbf));
        assert((write.Value & 0x40) == 0);
    }
    return 0;
}

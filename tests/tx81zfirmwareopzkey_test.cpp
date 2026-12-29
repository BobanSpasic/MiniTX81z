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

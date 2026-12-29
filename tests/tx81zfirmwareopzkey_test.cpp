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

    // F_95C4 PCED Output Assign (byte +9) -> M7933 flags.
    for (unsigned outputAssign = 0; outputAssign <= 3; ++outputAssign)
    {
        uint8_t flags = 0xff;
        assert(CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(
            static_cast<uint8_t>(outputAssign), &flags));
        uint8_t expected = static_cast<uint8_t>(outputAssign << 1);
        if (outputAssign == 3) expected = 7;
        assert(flags == expected);
    }
    uint8_t flags = 0;
    assert(!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(4, &flags));
    assert(!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(0, 0));

    // F_9A41 uses VCED Algorithm (byte 52) and Feedback (byte 53).
    // Exercise the entire legal 8 x 8 parameter space, both with and
    // without the M7933 output-routing bit.
    uint8_t vced[CTX81ZVoice::VCEDSize] = {0};
    for (unsigned i = 77; i <= 86; ++i) vced[i] = ' ';
    CTX81ZVoice voice;
    for (unsigned algorithm = 0; algorithm <= 7; ++algorithm)
    {
        for (unsigned feedback = 0; feedback <= 7; ++feedback)
        {
            vced[52] = static_cast<uint8_t>(algorithm);
            vced[53] = static_cast<uint8_t>(feedback);
            assert(voice.LoadVCED(vced));
            assert(voice.GetAlgorithm() == algorithm);
            assert(voice.GetFeedback() == feedback);
            uint8_t value = 0xff;
            assert(CTX81ZFirmwareOPZKey::BuildM7913Value(
                static_cast<uint8_t>(algorithm), static_cast<uint8_t>(feedback),
                0x00, &value));
            assert(value == static_cast<uint8_t>((feedback << 3) | algorithm));
            assert(CTX81ZFirmwareOPZKey::BuildM7913Value(
                voice, 0x04, &value));
            assert(value == static_cast<uint8_t>(((feedback << 3) | algorithm) | 0x80));
        }
    }
    uint8_t value = 0;
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(8, 0, 0, &value));
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(0, 8, 0, &value));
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

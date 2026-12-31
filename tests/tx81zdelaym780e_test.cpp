#include "../src/tx81zdelaym780e.h"
#include <assert.h>
#include <stdint.h>

static uint16_t FirmwareReference(uint8_t value)
{
    uint8_t a = static_cast<uint8_t>(0x63u - value);
    uint8_t b = static_cast<uint8_t>((a & 0x70u) >> 4);
    b = static_cast<uint8_t>(7u - b);
    a = static_cast<uint8_t>((a & 0x0Fu) | 0x10u);
    a = static_cast<uint8_t>(a << 1);
    uint16_t d = static_cast<uint16_t>(a) << 8;
    while (b-- != 0) d = static_cast<uint16_t>(d >> 1);
    return d;
}

int main()
{
    for (unsigned value = 0; value <= 99; ++value)
    {
        uint16_t actual = 0xFFFF;
        assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(
            static_cast<uint8_t>(value), &actual));
        assert(actual == FirmwareReference(static_cast<uint8_t>(value)));
    }
    uint16_t value = 0;
    assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(0, &value) && value == 0x0980);
    assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(15, &value) && value == 0x0500);
    assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(35, &value) && value == 0x0200);
    assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(99, &value) && value == 0x0020);
    value = 0xA55A;
    assert(!CTX81ZDelayM780E::CalculateFromBreathPitchBias(100, &value));
    assert(value == 0xA55A);
    assert(!CTX81ZDelayM780E::CalculateFromBreathPitchBias(0, 0));
    return 0;
}

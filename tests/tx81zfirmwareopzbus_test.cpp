#include "../src/tx81zfirmwareopzbus.h"
#include <assert.h>

int main()
{
    CTX81ZFirmwareOPZBus::TProtocol protocol;

    assert(CTX81ZFirmwareOPZBus::GetProtocol(
        CTX81ZFirmwareOPZBus::RefreshRegister, &protocol));
    assert(protocol.CpuInterruptsMasked);
    assert(protocol.PollBusyBeforeAddress);
    assert(protocol.PrePollDelayCycles == 0);
    assert(protocol.AddressToDataDelayCycles == 4);
    assert(!protocol.DisableOPZIRQBefore);
    assert(!protocol.EnableOPZIRQAfter);

    assert(CTX81ZFirmwareOPZBus::GetProtocol(
        CTX81ZFirmwareOPZBus::KeyOn, &protocol));
    assert(protocol.CpuInterruptsMasked);
    assert(protocol.PollBusyBeforeAddress);
    assert(protocol.PrePollDelayCycles == 3);
    assert(protocol.AddressToDataDelayCycles == 4);
    assert(protocol.DisableOPZIRQBefore);
    assert(!protocol.EnableOPZIRQAfter); // caller owns IRQ1 restoration

    assert(CTX81ZFirmwareOPZBus::GetProtocol(
        CTX81ZFirmwareOPZBus::KeyOff, &protocol));
    assert(protocol.CpuInterruptsMasked);
    assert(protocol.PollBusyBeforeAddress);
    assert(protocol.PrePollDelayCycles == 3);
    assert(protocol.AddressToDataDelayCycles == 4);
    assert(protocol.DisableOPZIRQBefore);
    assert(protocol.EnableOPZIRQAfter);

    protocol.CpuInterruptsMasked = false;
    assert(!CTX81ZFirmwareOPZBus::GetProtocol(
        static_cast<CTX81ZFirmwareOPZBus::EWriteKind>(99), &protocol));
    assert(!CTX81ZFirmwareOPZBus::GetProtocol(
        CTX81ZFirmwareOPZBus::RefreshRegister, 0));
    assert(!protocol.CpuInterruptsMasked); // invalid request leaves output unchanged
    return 0;
}

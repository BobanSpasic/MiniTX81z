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

    CTX81ZFirmwareOPZBus::TOperation operations[
        CTX81ZFirmwareOPZBus::MaxOperations];
    unsigned count = 0;
    assert(CTX81ZFirmwareOPZBus::BuildWriteSequence(
        CTX81ZFirmwareOPZBus::RefreshRegister, 0x2a, 0x55,
        operations, CTX81ZFirmwareOPZBus::MaxOperations, &count));
    assert(count == 6);
    assert(operations[0].Kind == CTX81ZFirmwareOPZBus::DisableCPUInterrupts);
    assert(operations[1].Kind == CTX81ZFirmwareOPZBus::PollBusy);
    assert(operations[1].Value == CTX81ZFirmwareOPZBus::BusyMask);
    assert(operations[2].Kind == CTX81ZFirmwareOPZBus::WriteAddress);
    assert(operations[2].Value == 0x2a);
    assert(operations[3].Kind == CTX81ZFirmwareOPZBus::DelayCycles);
    assert(operations[3].Value == 4);
    assert(operations[4].Kind == CTX81ZFirmwareOPZBus::WriteData);
    assert(operations[4].Value == 0x55);
    assert(operations[5].Kind == CTX81ZFirmwareOPZBus::EnableCPUInterrupts);

    assert(CTX81ZFirmwareOPZBus::BuildWriteSequence(
        CTX81ZFirmwareOPZBus::KeyOn, 0x23, 0xc1,
        operations, CTX81ZFirmwareOPZBus::MaxOperations, &count));
    assert(count == 8);
    assert(operations[0].Kind == CTX81ZFirmwareOPZBus::DisableOPZIRQ1);
    assert(operations[1].Kind == CTX81ZFirmwareOPZBus::DisableCPUInterrupts);
    assert(operations[2].Kind == CTX81ZFirmwareOPZBus::DelayCycles);
    assert(operations[2].Value == 3);
    assert(operations[3].Kind == CTX81ZFirmwareOPZBus::PollBusy);
    assert(operations[4].Kind == CTX81ZFirmwareOPZBus::WriteAddress);
    assert(operations[4].Value == 0x23);
    assert(operations[5].Kind == CTX81ZFirmwareOPZBus::DelayCycles);
    assert(operations[5].Value == 4);
    assert(operations[6].Kind == CTX81ZFirmwareOPZBus::WriteData);
    assert(operations[6].Value == 0xc1);
    assert(operations[7].Kind == CTX81ZFirmwareOPZBus::EnableCPUInterrupts);

    assert(CTX81ZFirmwareOPZBus::BuildWriteSequence(
        CTX81ZFirmwareOPZBus::KeyOff, 0x27, 0x01,
        operations, CTX81ZFirmwareOPZBus::MaxOperations, &count));
    assert(count == 9);
    assert(operations[8].Kind == CTX81ZFirmwareOPZBus::EnableOPZIRQ1);
    for (unsigned kind = 0; kind < 3; ++kind)
    {
        unsigned expectedCount = kind == 0 ? 6 : kind == 1 ? 8 : 9;
        assert(!CTX81ZFirmwareOPZBus::BuildWriteSequence(
            static_cast<CTX81ZFirmwareOPZBus::EWriteKind>(kind),
            0x20, 0x40, operations, expectedCount - 1, &count));
    }
    assert(!CTX81ZFirmwareOPZBus::BuildWriteSequence(
        static_cast<CTX81ZFirmwareOPZBus::EWriteKind>(99),
        0, 0, operations, CTX81ZFirmwareOPZBus::MaxOperations, &count));
    assert(!CTX81ZFirmwareOPZBus::BuildWriteSequence(
        CTX81ZFirmwareOPZBus::RefreshRegister, 0, 0,
        operations, CTX81ZFirmwareOPZBus::MaxOperations, 0));
    // Failed builds must be transactional: neither the caller's operation
    // buffer nor its count is partially modified on insufficient capacity.
    for (unsigned i = 0; i < CTX81ZFirmwareOPZBus::MaxOperations; ++i)
    {
        operations[i].Kind = CTX81ZFirmwareOPZBus::DelayCycles;
        operations[i].Value = static_cast<uint16_t>(0x5000 + i);
    }
    count = 0x1234;
    assert(!CTX81ZFirmwareOPZBus::BuildWriteSequence(
        CTX81ZFirmwareOPZBus::KeyOff, 0x27, 0x01,
        operations, 8, &count));
    assert(count == 0x1234);
    for (unsigned i = 0; i < CTX81ZFirmwareOPZBus::MaxOperations; ++i)
    {
        assert(operations[i].Kind == CTX81ZFirmwareOPZBus::DelayCycles);
        assert(operations[i].Value == 0x5000 + i);
    }

    // Invalid operation kinds also leave both output objects untouched.
    assert(!CTX81ZFirmwareOPZBus::BuildWriteSequence(
        static_cast<CTX81ZFirmwareOPZBus::EWriteKind>(99),
        0, 0, operations, CTX81ZFirmwareOPZBus::MaxOperations, &count));
    assert(count == 0x1234);
    assert(operations[0].Value == 0x5000);
    // Successful short transactions write only their declared prefix.
    // A caller may reuse a larger fixed buffer; the unused tail is preserved.
    for (unsigned i = 0; i < CTX81ZFirmwareOPZBus::MaxOperations; ++i)
    {
        operations[i].Kind = CTX81ZFirmwareOPZBus::DelayCycles;
        operations[i].Value = static_cast<uint16_t>(0x6000 + i);
    }
    count = 0;
    assert(CTX81ZFirmwareOPZBus::BuildWriteSequence(
        CTX81ZFirmwareOPZBus::RefreshRegister, 0x2a, 0x55,
        operations, CTX81ZFirmwareOPZBus::MaxOperations, &count));
    assert(count == 6);
    for (unsigned i = 6; i < CTX81ZFirmwareOPZBus::MaxOperations; ++i)
    {
        assert(operations[i].Kind == CTX81ZFirmwareOPZBus::DelayCycles);
        assert(operations[i].Value == 0x6000 + i);
    }

    // Invalid protocol kinds preserve every caller-owned field, not merely
    // the first field used as a sentinel by the earlier basic check.
    protocol.CpuInterruptsMasked = false;
    protocol.PollBusyBeforeAddress = false;
    protocol.PrePollDelayCycles = 0xa1;
    protocol.AddressToDataDelayCycles = 0xa2;
    protocol.DisableOPZIRQBefore = true;
    protocol.EnableOPZIRQAfter = true;
    assert(!CTX81ZFirmwareOPZBus::GetProtocol(
        static_cast<CTX81ZFirmwareOPZBus::EWriteKind>(99), &protocol));
    assert(!protocol.CpuInterruptsMasked && !protocol.PollBusyBeforeAddress);
    assert(protocol.PrePollDelayCycles == 0xa1
        && protocol.AddressToDataDelayCycles == 0xa2);
    assert(protocol.DisableOPZIRQBefore && protocol.EnableOPZIRQAfter);

    return 0;
}

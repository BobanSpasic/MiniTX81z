//
// tx81zfirmwareopzbus.h
//
// TX81Z firmware OPZ bus transaction timing and interrupt protocol.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zfirmwareopzbus_h
#define _tx81zfirmwareopzbus_h

#include <stdint.h>

// Describes the original TX81Z firmware's bus-side requirements. This is a
// protocol reference for a future hardware adapter; it does not perform I/O.
class CTX81ZFirmwareOPZBus
{
public:
    enum EWriteKind
    {
        RefreshRegister, // F_9A41
        KeyOn,           // F_83C0
        KeyOff           // F_8631
    };

    struct TProtocol
    {
        bool CpuInterruptsMasked;
        bool PollBusyBeforeAddress;
        uint8_t PrePollDelayCycles;
        uint8_t AddressToDataDelayCycles;
        bool DisableOPZIRQBefore;
        bool EnableOPZIRQAfter;
    };

    // Values are derived from inc/macros.asm: SPIN3 is documented as 3
    // cycles and SPIN4 as 4 cycles. OPZ_POLL waits while OPZ_DATA bit 7 is set.
    static bool GetProtocol(EWriteKind kind, TProtocol *protocol)
    {
        if (protocol == 0) return false;
        TProtocol staged;
        staged.CpuInterruptsMasked = true;
        staged.PollBusyBeforeAddress = true;
        staged.AddressToDataDelayCycles = 4;
        staged.PrePollDelayCycles = 0;
        staged.DisableOPZIRQBefore = false;
        staged.EnableOPZIRQAfter = false;

        switch (kind)
        {
        case RefreshRegister:
            // F_9A41: SEI; OPZ_WAIT (OPZ_POLL); OPZ_OUT_A; CLI.
            break;
        case KeyOn:
            // F_83C0: mask IRQ1 at entry; SEI; SPIN3; OPZ_POLL;
            // OPZ_OUT_A; CLI. IRQ1 restoration belongs to the caller path.
            staged.PrePollDelayCycles = 3;
            staged.DisableOPZIRQBefore = true;
            break;
        case KeyOff:
            // F_8631: mask IRQ1 at entry; SEI; SPIN3; OPZ_POLL;
            // OPZ_OUT_A; CLI; restore IRQ1 before return.
            staged.PrePollDelayCycles = 3;
            staged.DisableOPZIRQBefore = true;
            staged.EnableOPZIRQAfter = true;
            break;
        default:
            return false;
        }

        *protocol = staged;
        return true;
    }
};

#endif

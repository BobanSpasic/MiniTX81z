//
// tx81zdelaycontrolleradapter.h
//
// Explicit adapter from a coherent per-chip voice snapshot and caller-owned
// firmware runtime arrays to the eight F_A68F phase-1 entry inputs.
//
// The adapter deliberately does not invent INST_* values, M7753, M776D,
// M776B, or previous M7893/M7D23/M7D2B state. Those remain explicit inputs.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelaycontrolleradapter_h
#define _tx81zdelaycontrolleradapter_h

#include <stdint.h>
#include "tx81zdelayvoicesnapshot.h"
#include "tx81zperformanceeffects.h"

class CTX81ZDelayControllerAdapter
{
public:
    enum { EntryCount = 8, PartCount = 8 };

    struct TRuntimeState
    {
        uint8_t Breath[PartCount];
        uint8_t Foot[PartCount];
        uint8_t Volume[PartCount];
        uint8_t Effect[PartCount];
        uint8_t Feedback;
        uint8_t EffectFlags;
        uint16_t PreviousController[EntryCount];
        uint8_t PreviousOperatorBreath[EntryCount];
        uint8_t PreviousOperatorLevel[EntryCount];
    };

    // operatorValues/operatorDepths are the exact per-slot arrays produced by
    // CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArrays from each
    // selected slot voice's VCED offsets $43/$4C. Runtime arrays are already
    // in firmware INST_* representation, not raw MIDI values.
    static bool Build(
        const CTX81ZDelayVoiceSnapshot::TState &snapshot,
        const uint8_t operatorValues[EntryCount],
        const uint8_t operatorDepths[EntryCount],
        const TRuntimeState &runtime,
        CTX81ZDelayControllerRefresh::EntryInput result[EntryCount])
    {
        if (operatorValues == 0 || operatorDepths == 0 || result == 0)
            return false;

        CTX81ZDelayControllerRefresh::EntryInput staged[EntryCount];
        for (unsigned slot = 0; slot < EntryCount; ++slot)
        {
            const uint8_t selector = snapshot.M793B[slot];
            if ((selector & 0x80u) == 0 && selector >= PartCount)
                return false;

            CTX81ZDelayControllerRefresh::EntryInput &entry = staged[slot];
            entry.operatorValue = operatorValues[slot];
            entry.operatorDepth = operatorDepths[slot];
            entry.partSelector = selector;
            entry.partBreath0 = 0;
            entry.partFoot = 0;
            entry.partVolume = 0;
            entry.partEffect = 0;
            if ((selector & 0x80u) == 0)
            {
                entry.partBreath0 = runtime.Breath[selector];
                entry.partFoot = runtime.Foot[selector];
                entry.partVolume = runtime.Volume[selector];
                entry.partEffect = runtime.Effect[selector];
            }
            entry.feedback = runtime.Feedback;
            entry.effectFlags = runtime.EffectFlags;
            entry.previousController = runtime.PreviousController[slot];
            entry.previousOperatorBreath =
                runtime.PreviousOperatorBreath[slot];
            entry.previousOperatorLevel = runtime.PreviousOperatorLevel[slot];
            entry.outputIndex = static_cast<uint8_t>(slot);
        }
        for (unsigned slot = 0; slot < EntryCount; ++slot)
            result[slot] = staged[slot];
        return true;
    }
};

#endif

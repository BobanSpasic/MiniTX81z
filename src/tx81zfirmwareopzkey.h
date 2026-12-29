// TX81Z firmware-derived OPZ key-state register mapping.
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TX81ZFIRMWAREOPZKEY_H
#define TX81ZFIRMWAREOPZKEY_H

#include <stdint.h>
#include "tx81zvoice.h"
#include "tx81zperformance.h"

class CTX81ZFirmwareOPZKey
{
public:
    enum { SlotCount = 8, FirstKeyRegister = 0x20, KeyOnBit = 0x40 };

    struct TRegisterWrite
    {
        uint8_t Address;
        uint8_t Value;
    };

    // F_95C4: PCED part byte +9 is Output Assign (0..3). For each
    // allocated performance slot firmware stores (OutputAssign << 1),
    // with the special value 3 -> 7. This helper is performance-mode only;
    // single-mode slot flags are initialized by separate firmware paths.
    static bool BuildSlotFlagsFromOutputAssign(uint8_t outputAssign,
                                                uint8_t *flags)
    {
        if (outputAssign > 3 || flags == 0) return false;
        uint8_t value = static_cast<uint8_t>(outputAssign << 1);
        if (value == 0x06) value = static_cast<uint8_t>(value | 0x01);
        *flags = value;
        return true;
    }

    enum { PerformancePartCount = 8 };

    // HI_CALL_0F overrides F_95C4's performance-derived flags in
    // non-performance mode. When M7774 == 0x1A and M7788 != 0, slots
    // 0..3 receive 2 and slots 4..7 receive 4; otherwise all receive 7.
    static bool BuildSingleModeSlotFlags(bool twoInstrumentEditor,
                                          uint8_t slotFlags[SlotCount])
    {
        if (slotFlags == 0) return false;
        uint8_t staged[SlotCount];
        for (unsigned slot = 0; slot < SlotCount; ++slot)
            staged[slot] = twoInstrumentEditor
                ? static_cast<uint8_t>(slot < 4 ? 2 : 4)
                : static_cast<uint8_t>(7);
        for (unsigned slot = 0; slot < SlotCount; ++slot)
            slotFlags[slot] = staged[slot];
        return true;
    }

    // HI_CALL_0F builds M793B by repeating each part index MaxNotes times.
    // The hardware table has eight physical OPZ slots. -1 denotes an
    // unallocated slot; reject over-budget maps rather than overflowing it.
    static bool BuildPerformanceSlotPartMap(const uint8_t maxNotes[PerformancePartCount],
                                            int8_t slotParts[SlotCount])
    {
        if (maxNotes == 0 || slotParts == 0) return false;
        int8_t staged[SlotCount];
        unsigned slot = 0;
        for (unsigned part = 0; part < PerformancePartCount; ++part)
        {
            if (maxNotes[part] > SlotCount) return false;
            if (slot + maxNotes[part] > SlotCount) return false;
            for (unsigned n = 0; n < maxNotes[part]; ++n)
                staged[slot++] = static_cast<int8_t>(part);
        }
        while (slot < SlotCount) staged[slot++] = -1;
        for (unsigned i = 0; i < SlotCount; ++i) slotParts[i] = staged[i];
        return true;
    }

    // F_95C4 walks all eight slots. F_9A1C resolves an unallocated (-1)
    // M793B entry to part zero, so M7933 flags for unused slots inherit
    // part zero's Output Assign as well.
    static bool BuildPerformanceSlotFlags(
        const uint8_t maxNotes[PerformancePartCount],
        const uint8_t outputAssign[PerformancePartCount],
        uint8_t slotFlags[SlotCount])
    {
        if (outputAssign == 0 || slotFlags == 0) return false;
        int8_t slotParts[SlotCount];
        if (!BuildPerformanceSlotPartMap(maxNotes, slotParts)) return false;
        uint8_t staged[SlotCount];
        for (unsigned part = 0; part < PerformancePartCount; ++part)
            if (outputAssign[part] > 3) return false;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            const unsigned part = slotParts[slot] < 0
                ? 0u : static_cast<unsigned>(slotParts[slot]);
            if (!BuildSlotFlagsFromOutputAssign(outputAssign[part],
                                                &staged[slot]))
                return false;
        }
        for (unsigned slot = 0; slot < SlotCount; ++slot)
            slotFlags[slot] = staged[slot];
        return true;
    }

    // F_9A41: VCED_PARAMS +0 is Algorithm (0..7), +1 is Feedback
    // (0..7). Feedback is shifted three bits and ORed with Algorithm;
    // M7933 bit 2 contributes bit 7 to the cached M7913 register byte.
    static bool BuildM7913Value(uint8_t algorithm, uint8_t feedback,
                                uint8_t slotFlags, uint8_t *value)
    {
        if (algorithm > 7 || feedback > 7 || value == 0)
            return false;
        uint8_t result = static_cast<uint8_t>((feedback << 3) | algorithm);
        if ((slotFlags & 0x04) != 0)
            result = static_cast<uint8_t>(result | 0x80);
        *value = result;
        return true;
    }

    // Typed voice overload: uses the native VMEM algorithm and feedback
    // accessors, which are the packed equivalents of VCED bytes 52 and 53.
    static bool BuildM7913Value(const CTX81ZVoice &voice, uint8_t slotFlags,
                                uint8_t *value)
    {
        return BuildM7913Value(voice.GetAlgorithm(), voice.GetFeedback(),
                               slotFlags, value);
    }

    // Generic slot-data builder shared by performance and single mode.
    // slotFlags are mode-specific M7933 values; the voice map follows M00F6.
    static bool BuildSlotRegisterData(
        const uint8_t maxNotes[PerformancePartCount],
        const CTX81ZVoice *const voices[PerformancePartCount],
        const uint8_t slotFlags[SlotCount],
        uint8_t registerValues[SlotCount], uint8_t *validMask)
    {
        if (voices == 0 || slotFlags == 0 || registerValues == 0
            || validMask == 0)
            return false;
        int8_t slotParts[SlotCount];
        if (!BuildPerformanceSlotPartMap(maxNotes, slotParts)) return false;
        uint8_t staged[SlotCount] = {0};
        uint8_t mask = 0;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if (slotParts[slot] < 0) continue;
            const unsigned part = static_cast<unsigned>(slotParts[slot]);
            if (voices[part] == 0
                || !BuildM7913Value(*voices[part], slotFlags[slot],
                                    &staged[slot]))
                return false;
            mask = static_cast<uint8_t>(mask | (1u << slot));
        }
        for (unsigned slot = 0; slot < SlotCount; ++slot)
            registerValues[slot] = staged[slot];
        *validMask = mask;
        return true;
    }

    // Single-mode counterpart: caller supplies the eight M00F6 allocations
    // and the live voice for each firmware instrument; this helper derives
    // the single-mode M7933 pattern before constructing the refresh data.
    static bool BuildSingleModeSlotRegisterData(
        const uint8_t maxNotes[PerformancePartCount],
        const CTX81ZVoice *const voices[PerformancePartCount],
        bool twoInstrumentEditor,
        uint8_t registerValues[SlotCount], uint8_t *validMask)
    {
        uint8_t flags[SlotCount];
        return BuildSingleModeSlotFlags(twoInstrumentEditor, flags)
            && BuildSlotRegisterData(maxNotes, voices, flags,
                                     registerValues, validMask);
    }

    // F_9306/F_9A41 refresh the cached M7913 byte for each allocated
    // slot from that slot's owning part voice. Unallocated slots are not
    // included in the M7913 refresh mask.
    static bool BuildPerformanceSlotRegisterData(
        const uint8_t maxNotes[PerformancePartCount],
        const uint8_t outputAssign[PerformancePartCount],
        const CTX81ZVoice *const voices[PerformancePartCount],
        uint8_t registerValues[SlotCount], uint8_t *validMask)
    {
        if (outputAssign == 0 || voices == 0
            || registerValues == 0 || validMask == 0)
            return false;
        int8_t slotParts[SlotCount];
        if (!BuildPerformanceSlotPartMap(maxNotes, slotParts)) return false;
        uint8_t staged[SlotCount] = {0};
        uint8_t mask = 0;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if (slotParts[slot] < 0) continue;
            const unsigned part = static_cast<unsigned>(slotParts[slot]);
            if (voices[part] == 0 || outputAssign[part] > 3)
                return false;
            uint8_t flags = 0;
            if (!BuildSlotFlagsFromOutputAssign(outputAssign[part], &flags)
                || !BuildM7913Value(*voices[part], flags, &staged[slot]))
                return false;
            mask = static_cast<uint8_t>(mask | (1u << slot));
        }
        for (unsigned slot = 0; slot < SlotCount; ++slot)
            registerValues[slot] = staged[slot];
        *validMask = mask;
        return true;
    }

    // Typed overload: derive the hardware refresh plan directly from the
    // application's validated PCED performance model.
    static bool BuildPerformanceSlotRegisterData(
        const CTX81ZPerformance &performance,
        const CTX81ZVoice *const voices[PerformancePartCount],
        uint8_t registerValues[SlotCount], uint8_t *validMask)
    {
        uint8_t maxNotes[PerformancePartCount];
        uint8_t outputAssign[PerformancePartCount];
        for (unsigned part = 0; part < PerformancePartCount; ++part)
        {
            CTX81ZPerformance::TPart entry;
            if (!performance.GetPart(part, &entry)) return false;
            maxNotes[part] = entry.MaxNotes;
            outputAssign[part] = entry.OutputAssign;
        }
        return BuildPerformanceSlotRegisterData(maxNotes, outputAssign,
                                                voices, registerValues,
                                                validMask);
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

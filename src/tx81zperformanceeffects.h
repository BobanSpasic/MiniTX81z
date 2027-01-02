//
// tx81zperformanceeffects.h
//
// Native DX11 performance-effect runtime primitives.
// This module deliberately models voice events and part routing; it is not
// an audio-buffer delay or a host DSP effect.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zperformanceeffects_h
#define _tx81zperformanceeffects_h

#include <stdint.h>
#include <string.h>

// The manuals document the Pan source and range but not its exact numeric
// transfer curve. This implementation uses a linear, centred approximation.
class CTX81ZPanEffect
{
public:
    enum ESource { SourceLFO = 0, SourceVelocity = 1, SourceNote = 2 };

    static bool Calculate(unsigned source, unsigned direction, unsigned range,
                          uint8_t note, uint8_t velocity, uint8_t lfoValue,
                          uint8_t *position, unsigned rangeScalePercent = 100)
    {
        if (position == 0 || source > SourceNote || direction > 1 || range > 99
            || rangeScalePercent > 200 || note > 127 || velocity > 127)
            return false;

        unsigned value = source == SourceLFO ? lfoValue
            : source == SourceVelocity ? velocity : note;
        if (direction != 0) value = 127u - value;

        // Range 0 is fixed centre; 99 spans the full 0..127 control range.
        const int centred = static_cast<int>(value) - 64;
        unsigned effectiveRange = (range * rangeScalePercent) / 100u;
        if (effectiveRange > 99u) effectiveRange = 99u;
        int result = 64 + (centred * static_cast<int>(effectiveRange)) / 99;
        if (result < 0) result = 0;
        if (result > 127) result = 127;
        *position = static_cast<uint8_t>(result);
        return true;
    }

    // Convert the shared Pan position into the gain of one performance part.
    // Output assignment: 1=I, 2=II; 0=off and 3=I+II are not controlled by Pan.
    // This is a balance law: the centre keeps both sides at unity.
    static bool GetPartGain(unsigned outputAssign, uint8_t position,
                            uint8_t *gain)
    {
        if (gain == 0 || outputAssign > 3 || position > 127) return false;
        if (outputAssign == 1)
            *gain = static_cast<uint8_t>(position <= 64 ? 127
                : (127u * (127u - position) + 31u) / 63u);
        else if (outputAssign == 2)
            *gain = static_cast<uint8_t>(position >= 64 ? 127
                : (127u * position + 32u) / 64u);
        else
            *gain = 127;
        return true;
    }
};

// Yamaha firmware feedback-level recurrence for native Delay (F_EB28).
// Values are additive attenuation/velocity-map steps, not MIDI velocities.
// The firmware stops when the 8-bit addition carries or reaches 0x78.
class CTX81ZDelayFeedback
{
public:
    static const unsigned FeedbackLevels = 8;
    static const uint8_t StopThreshold = 0x78;

    // Reproduce F_EA0E's initial level calculation. keyMapValue is the
    // source-note entry from D_VELOCITY_MAP, already loaded into M00F1.
    // False means firmware rejects creation of the first echo.
    // Exact 128-entry D_VELOCITY_MAP transcription indexed by MIDI note.
    static bool GetKeyMapValue(unsigned note, uint8_t *keyMapValue)
    {
        static const uint8_t Map[128] = {
            0xFE,0xC0,0xB4,0xAE,0xA8,0xA2,0x9E,0x98,
            0x94,0x90,0x8D,0x8A,0x86,0x82,0x80,0x7D,
            0x7A,0x77,0x74,0x72,0x70,0x6D,0x6B,0x69,
            0x67,0x65,0x63,0x61,0x5F,0x5D,0x5C,0x5A,
            0x58,0x56,0x55,0x53,0x52,0x51,0x4F,0x4E,
            0x4C,0x4B,0x4A,0x48,0x47,0x46,0x44,0x43,
            0x42,0x41,0x40,0x3F,0x3E,0x3C,0x3B,0x3A,
            0x39,0x38,0x37,0x36,0x35,0x34,0x32,0x31,
            0x30,0x2F,0x2E,0x2D,0x2C,0x2B,0x2A,0x29,
            0x28,0x27,0x26,0x25,0x24,0x23,0x22,0x21,
            0x20,0x1F,0x1E,0x1D,0x1C,0x1B,0x1A,0x1A,
            0x19,0x18,0x17,0x16,0x16,0x15,0x14,0x13,
            0x12,0x12,0x11,0x10,0x10,0x0F,0x0E,0x0E,
            0x0D,0x0C,0x0C,0x0B,0x0B,0x0A,0x09,0x09,
            0x08,0x07,0x07,0x06,0x06,0x05,0x05,0x04,
            0x04,0x03,0x03,0x02,0x02,0x01,0x01,0x00
        };
        if (keyMapValue == 0 || note > 127) return false;
        *keyMapValue = Map[note];
        return true;
    }

    // Combine the exact key-indexed firmware map with F_EA0E's initial level
    // calculation. The result is still an internal level accumulator, not
    // MIDI velocity or a directly calibrated operator output level.
    static bool InitializeForNote(unsigned effectLevel, unsigned note,
                                  uint8_t *initialLevel)
    {
        uint8_t keyMapValue = 0;
        return GetKeyMapValue(note, &keyMapValue)
            && InitializeLevel(effectLevel, keyMapValue, initialLevel);
    }

    static bool InitializeLevel(unsigned effectLevel, uint8_t keyMapValue,
                                uint8_t *initialLevel)
    {
        if (initialLevel == 0 || effectLevel > 99) return false;
        const uint16_t product = static_cast<uint16_t>(effectLevel * 0xA5u);
        const uint16_t shifted = static_cast<uint16_t>(product << 2);
        uint8_t level = static_cast<uint8_t>(~static_cast<uint8_t>(shifted >> 8));
        level = static_cast<uint8_t>(level >> 1);
        const unsigned sum = static_cast<unsigned>(level) + keyMapValue;
        if (sum > 0xFFu || sum >= StopThreshold) return false;
        *initialLevel = static_cast<uint8_t>(sum == 0 ? 1 : sum);
        return true;
    }

    static bool Advance(uint8_t currentLevel, unsigned feedback,
                        uint8_t *nextLevel)
    {
        static const uint8_t Step[FeedbackLevels] =
            { 0xFF, 0x76, 0x3B, 0x27, 0x1D, 0x17, 0x13, 0x0E };
        if (nextLevel == 0 || feedback >= FeedbackLevels) return false;
        const unsigned sum = static_cast<unsigned>(currentLevel) + Step[feedback];
        if (sum > 0xFFu || sum >= StopThreshold) return false;
        *nextLevel = static_cast<uint8_t>(sum);
        return true;
    }
};

// Fixed-capacity pending-event scheduler for DX11's retriggered-note Delay.
// The native four-record firmware lifecycle is modeled separately below; the
// engine's live voice path is not yet fully connected to that record bank.
// Yamaha DX11 Delay pitch progression. F_EB28 adds EF1P-24 for each
// echo and folds out-of-range results by octaves into the MIDI note range.
class CTX81ZDelayPitch
{
public:
    static bool Calculate(uint8_t sourceNote, unsigned pitch,
                          unsigned echoCount, uint8_t *result)
    {
        if (result == 0 || sourceNote > 127 || pitch > 48
            || echoCount == 0 || echoCount > 255)
            return false;

        int note = sourceNote;
        const int interval = static_cast<int>(pitch) - 24;
        for (unsigned i = 0; i < echoCount; ++i)
        {
            note += interval;
            // Firmware uses the signed result of its 8-bit subtraction.
            // Negative notes are raised by octaves; values above 127 are
            // lowered by octaves until the signed range is valid.
            while (note < 0) note += 12;
            while (note > 127) note -= 12;
        }
        *result = static_cast<uint8_t>(note);
        return true;
    }
};

// Exact arithmetic tail of HI-bank F_A155 for one operator. Inputs are
// the firmware-prepared M78D3 base/coefficient, M7943 note term and M7873
// dynamic term. Resolving those memory tables from a live VMEM voice remains
// a separate task; this helper intentionally does not invent that mapping.
class CTX81ZDelayOperatorLevel
{
public:
    enum { NoteAdjustmentCount = 29 };

    enum { FirmwareSlotCount = 8, OperatorCount = 4,
           VoiceScaleTableSize = FirmwareSlotCount * OperatorCount,
           M78D3TableSize = VoiceScaleTableSize * 2,
           M7943TableSize = FirmwareSlotCount * 0x74 };

    // F_9D68 builds M7853 from VCED byte-$07 independently for each
    // operator and physical firmware slot. Input and output are both
    // operator-major: [operator * 8 + firmwareSlot].
    static bool BuildVoiceScaleTable(const uint8_t *operatorSlotScaleIndices,
                                     uint8_t *table, unsigned tableSize)
    {
        static const uint8_t Scale[8] =
            { 0x00,0x25,0x49,0x6E,0x92,0xB7,0xDB,0xFF };
        if (operatorSlotScaleIndices == 0 || table == 0
            || tableSize < VoiceScaleTableSize)
            return false;
        uint8_t staged[VoiceScaleTableSize];
        for (unsigned i = 0; i < VoiceScaleTableSize; ++i)
        {
            if (operatorSlotScaleIndices[i] >= 8) return false;
            staged[i] = Scale[operatorSlotScaleIndices[i]];
        }
        memcpy(table, staged, sizeof(staged));
        return true;
    }

    // F_9FEC builds the base and coefficient halves of M78D3 from the
    // selected voice's byte-$09 values, supplied in operator-major slot order.
    // table[0..31] is the base; table[32..63] is the multiply coefficient.
    static bool BuildM78D3Terms(const uint8_t *voiceValues,
                                uint8_t *table, unsigned tableSize)
    {
        if (voiceValues == 0 || table == 0 || tableSize < M78D3TableSize)
            return false;
        uint8_t staged[M78D3TableSize];
        for (unsigned i = 0; i < VoiceScaleTableSize; ++i)
        {
            const uint8_t value = voiceValues[i];
            if (value == 0)
            {
                staged[i] = 0;
                staged[i + VoiceScaleTableSize] = 0;
            }
            else
            {
                staged[i] = static_cast<uint8_t>(
                    ~((static_cast<uint8_t>(value << 1)) | 0xF0u));
                staged[i + VoiceScaleTableSize] =
                    static_cast<uint8_t>(value * 0x20u);
            }
        }
        memcpy(table, staged, sizeof(staged));
        return true;
    }

    // Firmware MUL_660: VCED values 0..99 are multiplied by 0xA5,
    // then the 16-bit product is shifted left twice; the high byte is stored.
    // F_A100 loads this scaled value into M7D1B..M7D22 (VCED offset 0x43),
    // and F_A110 loads M7D33..M7D3A (VCED offset 0x4C).
    static bool ScaleVcedParameter(unsigned value, uint8_t *scaled)
    {
        if (scaled == 0 || value > 99) return false;
        const uint16_t product = static_cast<uint16_t>(value * 0xA5u);
        *scaled = static_cast<uint8_t>((static_cast<uint16_t>(product << 2)) >> 8);
        return true;
    }

    // F_A01B prepares each M791B byte from VCED offset $3E - 0x18.
    // In performance-edit mode, a nonnegative M793B slot selector enables
    // addition of PFM_EDIT_BUF[slot * 12 + 7] - 0x18. All arithmetic wraps
    // as an 8-bit accumulator, matching SUBA/SUBB/ABA in the firmware.
    static uint8_t CalculateNoteShift(uint8_t voiceNoteByte,
                                      uint8_t performanceNoteByte,
                                      bool performanceEditMode,
                                      bool selectorNegative)
    {
        uint8_t result = static_cast<uint8_t>(voiceNoteByte - 0x18u);
        if (performanceEditMode && !selectorNegative)
        {
            const uint8_t performanceShift =
                static_cast<uint8_t>(performanceNoteByte - 0x18u);
            result = static_cast<uint8_t>(result + performanceShift);
        }
        return result;
    }

    // F_A155 adds M791B[firmwareSlot] to the incoming note byte,
    // then uses BLT/CMPB loops to fold the 8-bit result into 0..0x5F.
    // BLT follows the processor's signed-overflow condition, so preserve
    // the signed interpretation of both ADDB operands and each +12 step.
    static bool NormalizeNoteForAdjustment(uint8_t noteShift,
                                           uint8_t noteArgument,
                                           uint8_t *normalizedNote)
    {
        if (normalizedNote == 0) return false;
        const int signedInitial =
            (noteShift < 0x80 ? static_cast<int>(noteShift)
                             : static_cast<int>(noteShift) - 0x100)
            + (noteArgument < 0x80 ? static_cast<int>(noteArgument)
                                   : static_cast<int>(noteArgument) - 0x100);
        uint8_t value = static_cast<uint8_t>(noteShift + noteArgument);
        if (signedInitial < 0)
        {
            for (;;)
            {
                const int signedStep = (value < 0x80
                    ? static_cast<int>(value)
                    : static_cast<int>(value) - 0x100) + 12;
                value = static_cast<uint8_t>(value + 12u);
                if (signedStep >= 0) break;
            }
        }
        while (value >= 0x60)
            value = static_cast<uint8_t>(value - 0x0C);
        *normalizedNote = value;
        return true;
    }

    static bool CalculateNoteAdjustmentIndexFromBytes(uint8_t noteShift,
                                                       uint8_t noteArgument,
                                                       uint8_t *index)
    {
        uint8_t normalized = 0;
        return index != 0
            && NormalizeNoteForAdjustment(noteShift, noteArgument, &normalized)
            && CalculateNoteAdjustmentIndex(normalized, index);
    }

    // F_A155's D_A2F0 lookup and final M7943 curve-index conversion.
    // normalizedNote is the already octave-folded 0..95 value.
    static bool CalculateNoteAdjustmentIndex(unsigned normalizedNote,
                                             uint8_t *index)
    {
        static const uint8_t NoteMap[96] = {
            0x00,0x01,0x02,0x04,0x05,0x06,0x08,0x09,
            0x0A,0x0C,0x0D,0x0E,0x10,0x11,0x12,0x14,
            0x15,0x16,0x18,0x19,0x1A,0x1C,0x1D,0x1E,
            0x20,0x21,0x22,0x24,0x25,0x26,0x28,0x29,
            0x2A,0x2C,0x2D,0x2E,0x30,0x31,0x32,0x34,
            0x35,0x36,0x38,0x39,0x3A,0x3C,0x3D,0x3E,
            0x40,0x41,0x42,0x44,0x45,0x46,0x48,0x49,
            0x4A,0x4C,0x4D,0x4E,0x50,0x51,0x52,0x54,
            0x55,0x56,0x58,0x59,0x5A,0x5C,0x5D,0x5E,
            0x60,0x61,0x62,0x64,0x65,0x66,0x68,0x69,
            0x6A,0x6C,0x6D,0x6E,0x70,0x71,0x72,0x74,
            0x75,0x76,0x78,0x79,0x7A,0x7C,0x7D,0x7E
        };
        if (index == 0 || normalizedNote >= 96) return false;
        unsigned value = NoteMap[normalizedNote];
        value = value < 0x0E ? 0 : value - 0x0E;
        if (value > 0x70) value = 0x70;
        *index = static_cast<uint8_t>(value >> 2);
        return true;
    }

    // F_A155 addresses M7943 as slot * 0x74 + operator * 0x1D:
    // four consecutive 29-byte operator curves inside each firmware-slot block.
    static bool GetNoteAdjustmentTableOffset(unsigned slot,
                                             unsigned operatorIndex,
                                             unsigned *offset)
    {
        if (offset == 0 || slot >= 8 || operatorIndex >= 4) return false;
        *offset = slot * 0x74u + operatorIndex * NoteAdjustmentCount;
        return true;
    }

    // F_9FD9 maps the selected VCED operator output-level byte.
    static bool MapVoiceOutputLevel(unsigned value, uint8_t *mapped)
    {
        static const uint8_t LowCurve[20] = {
            0x7F,0x7A,0x76,0x72,0x6E,0x6B,0x68,0x66,0x64,0x62,
            0x60,0x5E,0x5C,0x5A,0x58,0x56,0x55,0x54,0x52,0x51
        };
        if (mapped == 0 || value > 99) return false;
        *mapped = value < 20 ? LowCurve[value]
            : static_cast<uint8_t>(99u - value);
        return true;
    }

    // F_9F00's algorithm-dependent M007D preparation. operatorIndex is
    // M006F (0..3), selector is M7913[slot] & 7, and mappedLevel is the
    // output of F_9FD9. The special FF override is conditional on the
    // performance-edit mode, an assigned part and a negative M793B selector.
    static bool CalculateNoteAdjustmentBase(unsigned operatorIndex,
                                            unsigned selector,
                                            uint8_t mappedLevel,
                                            bool performanceEditMode,
                                            bool partAssigned,
                                            bool selectorNegative,
                                            uint8_t *base)
    {
        if (base == 0 || operatorIndex > 3 || selector > 7
            || mappedLevel > 0x7F)
            return false;

        unsigned value = mappedLevel;
        bool specialCheck = false;
        bool signedCheck = false;
        if (selector < 4)
        {
            // The operator-3 branch jumps straight to ASLA; it does not
            // execute the signed-overflow clamp at label 6.
            specialCheck = operatorIndex == 3;
        }
        else if (selector == 4)
        {
            if ((operatorIndex & 2u) != 0)
            {
                value += 8;
                specialCheck = true;
                signedCheck = true;
            }
        }
        else if (selector == 5 || selector == 6)
        {
            if (operatorIndex != 0)
            {
                value += 13;
                specialCheck = true;
                signedCheck = true;
            }
        }
        else
        {
            value += 16;
            specialCheck = true;
            signedCheck = true;
        }

        if (specialCheck)
        {
            // The assembly tests the sign bit after the offset addition,
            // clamps negative values to 0x7F, then doubles the byte.
            if (signedCheck && (value & 0x80u) != 0) value = 0x7F;
            value = (value << 1) & 0xFFu;
            if (performanceEditMode && partAssigned && selectorNegative)
                value = 0xFF;
        }
        else
        {
            value = (value << 1) & 0xFFu;
        }

        *base = static_cast<uint8_t>(value);
        return true;
    }

    // Exact F_9F00 table tail. D_9FBC is multiplied by the prepared
    // operator level-scaling coefficient (M007C); the high product byte is
    // added to the algorithm-dependent base (M007D), saturating at 0xFF.
    // The caller must still derive those two inputs from the selected voice.
    static bool BuildNoteAdjustmentTable(uint8_t coefficient, uint8_t base,
                                         uint8_t *table, unsigned tableSize)
    {
        static const uint8_t Curve[NoteAdjustmentCount] = {
            0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,
            0x0B,0x0E,0x10,0x13,0x17,0x1C,0x21,0x27,0x2F,0x39,
            0x43,0x50,0x5F,0x71,0x86,0xA0,0xBE,0xE0,0xFF
        };
        if (table == 0 || tableSize < NoteAdjustmentCount) return false;

        for (unsigned i = 0; i < NoteAdjustmentCount; ++i)
        {
            unsigned value = (static_cast<unsigned>(Curve[i]) * coefficient) >> 8;
            value += base;
            if (value > 255u) value = 255u;
            table[i] = static_cast<uint8_t>(value);
        }
        return true;
    }

    // Compose F_9F00's complete 928-byte M7943 image from the raw
    // per-slot/operator VCED values and cached firmware slot flags.
    // LevelScaling/OutputLevel arrays are operator-major (op * 8 + slot);
    // the destination is slot-major (slot * 0x74 + op * 0x1D).
    static bool BuildM7943Table(
        const uint8_t *slotLevelScaling,
        const uint8_t *slotOutputLevel,
        const uint8_t *slotBranchFlags,
        const uint8_t *slotAssignments,
        const uint8_t *slotSelectors,
        bool performanceEditMode,
        uint8_t *table, unsigned tableSize)
    {
        if (slotLevelScaling == 0 || slotOutputLevel == 0
            || slotBranchFlags == 0 || slotAssignments == 0
            || slotSelectors == 0 || table == 0
            || tableSize < M7943TableSize)
            return false;

        uint8_t staged[M7943TableSize];
        for (unsigned slot = 0; slot < FirmwareSlotCount; ++slot)
            for (unsigned op = 0; op < OperatorCount; ++op)
            {
                const unsigned source = op * FirmwareSlotCount + slot;
                uint8_t coefficient = 0;
                uint8_t mappedLevel = 0;
                uint8_t base = 0;
                if (!ScaleVcedParameter(slotLevelScaling[source], &coefficient)
                    || !MapVoiceOutputLevel(slotOutputLevel[source], &mappedLevel)
                    || !CalculateNoteAdjustmentBase(
                        op, slotBranchFlags[slot] & 0x07u, mappedLevel,
                        performanceEditMode, slotAssignments[slot] != 0,
                        (slotSelectors[slot] & 0x80u) != 0, &base))
                    return false;
                const unsigned destination =
                    slot * 0x74u + op * NoteAdjustmentCount;
                if (!BuildNoteAdjustmentTable(
                        coefficient, base, staged + destination,
                        NoteAdjustmentCount))
                    return false;
            }
        memcpy(table, staged, sizeof(staged));
        return true;
    }

    // F_A155's pre-dynamic result is stored in M78A3. M00F0 is the
    // feedback-level accumulator copied from M00F1 by F_83C0; it multiplies
    // the M78D3 coefficient. Pitch contributes separately through the
    // M7943 noteAdjustment term. M7873 is added by the caller afterward.
    static bool CalculateBase(uint8_t feedbackLevel,
                              uint8_t operatorCoefficient,
                              uint8_t operatorBase,
                              uint8_t noteAdjustment,
                              uint8_t *m78a3)
    {
        if (m78a3 == 0) return false;
        unsigned value = (static_cast<unsigned>(feedbackLevel)
                          * operatorCoefficient) >> 8;
        value += operatorBase;
        if (value > 255u) value = 255u;
        value += noteAdjustment;
        if (value > 255u) value = 255u;
        *m78a3 = static_cast<uint8_t>(value);
        return true;
    }

    static uint8_t Calculate(uint8_t keyMapValue,
                             uint8_t operatorCoefficient,
                             uint8_t operatorBase,
                             uint8_t noteAdjustment,
                             uint8_t dynamicAdjustment)
    {
        uint8_t m78a3 = 0;
        (void) CalculateBase(keyMapValue, operatorCoefficient, operatorBase,
                             noteAdjustment, &m78a3);
        unsigned value = m78a3;
        if (m78a3 != 0xff)
        {
            value += dynamicAdjustment;
            if (value > 255u) value = 255u;
        }
        return static_cast<uint8_t>(value >> 1);
    }
};

// Exact phase-2 M7873 table update from HI-bank F_A68F. The inputs are
// explicit snapshots of the firmware arrays. One invocation updates one
// 16-entry half; the other half is left untouched.
class CTX81ZDelayDynamicOperatorTable
{
public:
    static uint8_t LookupA82BForController(unsigned index)
    {
        return LookupA82B(index);
    }

    static const unsigned EntryCount = 32;
    static const unsigned StateCount = 8;

    // F_A68F's operator output follows the M7873 update. M0090 is the
    // complete operator/physical-slot index (0..31), and selects register
    // 0x60..0x7F. M0097 is only the physical-slot component of M0090.
    static bool CalculateOutput(unsigned tableIndex, uint8_t dynamicAdjustment,
                                uint8_t outputBase, uint8_t effectFlags,
                                uint8_t effectState, uint8_t *address,
                                uint8_t *value)
    {
        if (tableIndex >= EntryCount || address == 0 || value == 0)
            return false;
        unsigned sum = static_cast<unsigned>(dynamicAdjustment) + outputBase;
        if (sum > 0xFFu) sum = 0xFFu;
        const bool carryClear = (effectFlags & 0x02u) != 0
            && effectState != 0;
        *address = static_cast<uint8_t>(0x60u + tableIndex);
        *value = static_cast<uint8_t>((sum >> 1)
            | (carryClear ? 0x00u : 0x80u));
        return true;
    }

    static bool UpdateHalf(const uint8_t *voiceScale, const uint8_t *operatorBase,
                           const uint8_t *operatorExtra, const uint8_t *branchFlags,
                           unsigned half, uint8_t *dynamicTable)
    {
        if (voiceScale == 0 || operatorBase == 0 || operatorExtra == 0
            || branchFlags == 0 || dynamicTable == 0 || half > 1)
            return false;

        const unsigned halfOffset = half * 4u;
        for (int group = 3; group >= 0; --group)
        {
            for (int op = 3; op >= 0; --op)
            {
                const unsigned stateIndex = static_cast<unsigned>(op) + halfOffset;
                const unsigned destination = static_cast<unsigned>(group) * 8u
                    + static_cast<unsigned>(op) + halfOffset;
                const uint16_t product = static_cast<uint16_t>(
                    static_cast<unsigned>(voiceScale[destination])
                    * operatorBase[stateIndex]);
                const uint8_t inverseHigh = static_cast<uint8_t>(
                    ~static_cast<uint8_t>(product >> 8));
                uint8_t value = LookupA82B(inverseHigh);

                const unsigned branch = branchFlags[stateIndex] & 7u;
                bool addExtra = false;
                if (branch < 4u)
                    addExtra = group == 3;
                else if (branch == 4u)
                    addExtra = (group & 2) != 0;
                else if (branch < 7u)
                    addExtra = group != 0;
                else
                    addExtra = true;

                if (addExtra)
                {
                    const unsigned sum = static_cast<unsigned>(value)
                        + operatorExtra[stateIndex];
                    value = static_cast<uint8_t>(sum > 0xFFu ? 0xFFu : sum);
                }
                dynamicTable[destination] = value;
            }
        }
        return true;
    }

private:
    static uint8_t LookupA82B(unsigned index)
    {
        static const uint8_t Table[256] = {
            0xFF,0xFF,0xE0,0xCD,0xC0,0xB5,0xAD,0xA6,
            0xA0,0x9A,0x95,0x91,0x8D,0x89,0x86,0x82,
            0x80,0x7D,0x7A,0x78,0x75,0x73,0x71,0x6F,
            0x6D,0x6B,0x69,0x67,0x66,0x64,0x62,0x61,
            0x60,0x5E,0x5D,0x5B,0x5A,0x59,0x58,0x56,
            0x55,0x54,0x53,0x52,0x51,0x50,0x4F,0x4E,
            0x4D,0x4C,0x4B,0x4A,0x49,0x48,0x47,0x46,
            0x46,0x45,0x44,0x43,0x42,0x42,0x41,0x40,
            0x40,0x3F,0x3E,0x3D,0x3D,0x3C,0x3B,0x3B,
            0x3A,0x39,0x39,0x38,0x38,0x37,0x36,0x36,
            0x35,0x35,0x34,0x33,0x33,0x32,0x32,0x31,
            0x31,0x30,0x30,0x2F,0x2F,0x2E,0x2E,0x2D,
            0x2D,0x2C,0x2C,0x2B,0x2B,0x2A,0x2A,0x2A,
            0x29,0x29,0x28,0x28,0x27,0x27,0x26,0x26,
            0x26,0x25,0x25,0x24,0x24,0x24,0x23,0x23,
            0x22,0x22,0x22,0x21,0x21,0x21,0x20,0x20,
            0x20,0x1F,0x1F,0x1E,0x1E,0x1E,0x1D,0x1D,
            0x1D,0x1C,0x1C,0x1C,0x1B,0x1B,0x1B,0x1A,
            0x1A,0x1A,0x19,0x19,0x19,0x18,0x18,0x18,
            0x18,0x17,0x17,0x17,0x16,0x16,0x16,0x15,
            0x15,0x15,0x15,0x14,0x14,0x14,0x13,0x13,
            0x13,0x13,0x12,0x12,0x12,0x12,0x11,0x11,
            0x11,0x11,0x10,0x10,0x10,0x10,0x0F,0x0F,
            0x0F,0x0F,0x0E,0x0E,0x0E,0x0E,0x0D,0x0D,
            0x0D,0x0D,0x0C,0x0C,0x0C,0x0C,0x0B,0x0B,
            0x0B,0x0B,0x0A,0x0A,0x0A,0x0A,0x09,0x09,
            0x09,0x09,0x08,0x08,0x08,0x08,0x08,0x07,
            0x07,0x07,0x07,0x06,0x06,0x06,0x06,0x06,
            0x05,0x05,0x05,0x05,0x05,0x04,0x04,0x04,
            0x04,0x04,0x03,0x03,0x03,0x03,0x03,0x02,
            0x02,0x02,0x02,0x02,0x02,0x01,0x01,0x01,
            0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00
        };
        return Table[index & 0xFFu];
    }
};


// Exact per-entry phase-1 M7893 refresh from HI-bank F_A68F.
// Inputs are a consistent snapshot of the selected operator and part state.
// This helper models the arithmetic and returned OPZ output byte; it does not
// perform the hardware port write or mutate shared firmware state.
// Effective firmware INST_VOLUME image. This models the three confirmed
// writers: F_C7FF baseline/reset, CALC_INST_VOLUME PCED setup/edit, and
// RX_CC_VOLUME live MIDI override. It is intentionally independent of engine
// event wiring until the host's setup/edit lifecycle is reconciled.
class CTX81ZInstrumentVolumeState
{
public:
    enum { PartCount = 8 };

    CTX81ZInstrumentVolumeState()
    {
        memset(m_Values, 0, sizeof(m_Values));
    }

    // F_C7FF: when the firmware mode bit is clear, clear the whole array;
    // when set, recalculate every entry from its PCED volume byte.
    bool ApplyF_C7FF(bool recalculateFromPerformance,
                     const uint8_t *performanceVolumes)
    {
        if (recalculateFromPerformance && performanceVolumes == 0)
            return false;
        uint8_t staged[PartCount] = {};
        if (recalculateFromPerformance)
            for (unsigned i = 0; i < PartCount; ++i)
                if (!ScalePerformance(performanceVolumes[i], &staged[i]))
                    return false;
        memcpy(m_Values, staged, sizeof(m_Values));
        return true;
    }

    // F_C832 / C_C135: CALC_INST_VOLUME writes one part directly from PCED.
    bool ApplyPerformanceVolume(unsigned part, uint8_t performanceVolume)
    {
        if (part >= PartCount) return false;
        uint8_t scaled = 0;
        if (!ScalePerformance(performanceVolume, &scaled)) return false;
        m_Values[part] = scaled;
        return true;
    }

    // RX_CC_VOLUME overwrites only the addressed part's effective byte.
    bool ApplyMidiCC7(unsigned part, uint8_t midiValue)
    {
        if (part >= PartCount) return false;
        uint8_t scaled = 0;
        if (!ScaleMidiVolume(midiValue, &scaled)) return false;
        m_Values[part] = scaled;
        return true;
    }

    bool Get(unsigned part, uint8_t *value) const
    {
        if (part >= PartCount || value == 0) return false;
        *value = m_Values[part];
        return true;
    }

    bool CopyTo(uint8_t *values, unsigned count) const
    {
        if (values == 0 || count < PartCount) return false;
        memcpy(values, m_Values, sizeof(m_Values));
        return true;
    }

private:
    static bool ScalePerformance(uint8_t value, uint8_t *scaled)
    {
        if (scaled == 0 || value > 99u) return false;
        const uint8_t productHigh = static_cast<uint8_t>(
            (static_cast<unsigned>(value) * 660u) >> 8);
        *scaled = static_cast<uint8_t>(~productHigh);
        return true;
    }

    static bool ScaleMidiVolume(uint8_t value, uint8_t *scaled)
    {
        if (scaled == 0 || value > 127u) return false;
        *scaled = static_cast<uint8_t>(254u - value * 2u);
        return true;
    }

    uint8_t m_Values[PartCount];
};


// Exact phase-1 M7893/M7D23/M7D2B refresh from HI-bank F_A68F.
class CTX81ZDelayControllerRefresh
{
public:
    struct EntryInput
    {
        uint8_t operatorValue;       // M7D1B + index
        uint8_t operatorDepth;       // M7D33 + index ($18,X)
        uint8_t partSelector;        // M793B; negative means unused
        uint8_t partBreath0;         // INST_BREATH[part]
        uint8_t partFoot;            // INST_FOOT[part] == INST_BREATH[part + $08]
        uint8_t partVolume;          // INST_VOLUME[part] == INST_BREATH[part + $10]
        uint8_t partEffect;          // M7753[part]
        uint8_t feedback;            // M776D
        uint8_t effectFlags;         // M776B
        uint16_t previousController; // M7893[index]
        uint8_t previousOperatorBreath; // current M7D23 + index
        uint8_t previousOperatorLevel;  // current M7D2B + index
        uint8_t outputIndex;         // M0097, 0..7 (OPZ_OUT_A selector)
    };

    struct EntryResult
    {
        uint8_t operatorBreath;      // updated M7D23 + index
        uint8_t operatorLevel;       // updated M7D2B + index
        uint16_t controller;         // updated M7893[index], 0..510
        uint8_t outputIndex;
        uint8_t output;
        bool skipped;
        bool outputChanged;
    };

    // RX_CC_BREATH and RX_AFTERTOUCH both execute ASLA before calling
    // F_D012 with INST_BREATH as the destination. Preserve that exact
    // 7-bit MIDI to 8-bit firmware conversion (0..127 -> 0..254).
    static bool ScaleMidiBreathValue(uint8_t midiValue, uint8_t *firmwareValue)
    {
        if (firmwareValue == 0 || midiValue > 127u) return false;
        *firmwareValue = static_cast<uint8_t>(midiValue << 1);
        return true;
    }

    // RX_CC_FOOT executes ASLA before F_D012(INST_FOOT).
    static bool ScaleMidiFootValue(uint8_t midiValue, uint8_t *firmwareValue)
    {
        return ScaleMidiBreathValue(midiValue, firmwareValue);
    }

    // RX_CC_VOLUME executes ASLA, COMA, DECA before F_D012(INST_VOLUME).
    // This is the live MIDI override representation, not the PCED default.
    static bool ScaleMidiVolumeValue(uint8_t midiValue, uint8_t *firmwareValue)
    {
        if (firmwareValue == 0 || midiValue > 127u) return false;
        *firmwareValue = static_cast<uint8_t>(254u - midiValue * 2u);
        return true;
    }

    // CALC_INST_VOLUME uses MUL_660 then COMA for the PCED 0..99 value.
    static bool ScalePerformanceVolume(uint8_t performanceValue,
                                       uint8_t *firmwareValue)
    {
        if (firmwareValue == 0 || performanceValue > 99u) return false;
        const uint8_t productHigh = static_cast<uint8_t>(
            (static_cast<unsigned>(performanceValue) * 660u) >> 8);
        *firmwareValue = static_cast<uint8_t>(~productHigh);
        return true;
    }
    static bool UpdateHalf(const EntryInput *inputs, unsigned half,
                           EntryResult *results)
    {
        if (inputs == 0 || results == 0 || half > 1) return false;
        const unsigned first = half * 4u;
        for (unsigned offset = 0; offset < 4; ++offset)
        {
            const unsigned index = first + offset;
            EntryInput input = inputs[index];
            input.outputIndex = static_cast<uint8_t>(index);
            if (!CalculateEntry(input, &results[index])) return false;
        }
        return true;
    }

    static bool CalculateEntry(const EntryInput &in, EntryResult *out)
    {
        if (out == 0 || in.outputIndex > 7u) return false;
        out->operatorBreath = in.previousOperatorBreath;
        out->operatorLevel = in.previousOperatorLevel;
        out->controller = in.previousController;
        out->outputIndex = in.outputIndex;
        out->output = 0;
        out->skipped = true;
        out->outputChanged = false;
        if ((in.partSelector & 0x80u) != 0) return true;

        // A=M7D33; MUL INST_BREATH[part]; STAA M00F4;
        // M7D23 = M7D33 - high(product), with byte wrap.
        const uint8_t depthScale = static_cast<uint8_t>(
            (static_cast<unsigned>(in.operatorDepth) * in.partBreath0) >> 8);
        const uint8_t adjustedBreath = static_cast<uint8_t>(
            in.operatorDepth - depthScale);
        out->operatorBreath = adjustedBreath;

        // M7D2B = M7D1B - high(M7D1B*breath[+8]) + breath[+16].
        // SUBA/ADDA carry saturates to $FF before COMA.
        const uint8_t levelScale = static_cast<uint8_t>(
            (static_cast<unsigned>(in.operatorValue) * in.partFoot) >> 8);
        const uint8_t levelSub = static_cast<uint8_t>(
            in.operatorValue - levelScale);
        const unsigned levelAdd = static_cast<unsigned>(levelSub)
            + in.partVolume;
        const uint8_t levelBeforeComplement = levelAdd > 0xFFu
            ? 0xFFu : static_cast<uint8_t>(levelAdd);

        unsigned level = LookupA82B(static_cast<uint8_t>(
            ~levelBeforeComplement));
        level += LookupA82B(static_cast<uint8_t>(~in.feedback));
        if (level > 0xFFu) level = 0xFFu;
        else if ((in.effectFlags & 0x02u) != 0)
        {
            level += LookupA82B(static_cast<uint8_t>(~in.partEffect));
            if (level > 0xFFu) level = 0xFFu;
        }
        out->operatorLevel = static_cast<uint8_t>(level);

        // CLRA; ADDB D_A82B[~M7D23]; ROLA produces a 9-bit D value.
        const uint16_t controller = static_cast<uint16_t>(
            level + LookupA82B(static_cast<uint8_t>(~adjustedBreath)));
        out->controller = controller;
        out->skipped = false;

        // Firmware stores the new value before subtracting it from the old.
        // Convert a negative 16-bit difference to its unsigned magnitude.
        const uint16_t oldController = in.previousController;
        uint16_t difference = static_cast<uint16_t>(
            oldController - controller);
        if (oldController < controller)
            difference = static_cast<uint16_t>(~difference + 1u);
        if (difference == 0) return true;

        out->outputChanged = true;
        out->output = difference < 32u ? LookupA92B(difference) : 0;
        return true;
    }

private:
    static uint8_t LookupA82B(unsigned index)
    {
        return CTX81ZDelayDynamicOperatorTable::LookupA82BForController(index);
    }
    static uint8_t LookupA92B(unsigned index)
    {
        static const uint8_t Table[32] = {
            0x30,0x30,0x30,0x20,0x1C,0x1B,0x1A,0x19,
            0x18,0x17,0x16,0x15,0x14,0x13,0x12,0x11,
            0x10,0x0F,0x0E,0x0D,0x0C,0x09,0x09,0x09,
            0x09,0x08,0x08,0x08,0x08,0x06,0x04,0x02
        };
        return Table[index];
    }
};


// Pure, ordered half-cycle model of the complete F_A68F refresh.
// The caller supplies one coherent firmware-state snapshot and publishes
// the returned arrays/writes as one unit; this class performs no I/O.
class CTX81ZDelayFirmwareRefresh
{
public:
    struct TWrite
    {
        uint8_t Register;
        uint8_t Value;
    };

    struct TResult
    {
        CTX81ZDelayControllerRefresh::EntryResult ControllerEntries[8];
        uint8_t OperatorBreath[8];
        uint8_t OperatorLevel[8];
        uint8_t DynamicTable[32];
        TWrite Writes[20];
        unsigned WriteCount;
        unsigned ControllerWriteCount;
        unsigned OperatorWriteCount;
    };

    static const unsigned LiveInstrumentCount = 8;
    static const unsigned VcedOperatorValueOffset = 0x43;
    static const unsigned VcedOperatorDepthOffset = 0x4C;

    // F_A100/F_A110 read each allocated performance part once, then
    // F_9AD2 expands the scaled VCED values into the eight physical OPZ
    // instrument slots according to M00F6/M793B. slotParts is that exact
    // slot-to-part map; -1 marks an unused slot. Stage all outputs before
    // publishing so a bad active voice cannot partially refresh the snapshot.
    static bool BuildInstrumentParameterArrays(
        const uint8_t *const vcedDataByPart[LiveInstrumentCount],
        const int8_t slotParts[LiveInstrumentCount],
        uint8_t operatorValues[LiveInstrumentCount],
        uint8_t operatorDepths[LiveInstrumentCount])
    {
        if (vcedDataByPart == 0 || slotParts == 0
            || operatorValues == 0 || operatorDepths == 0)
            return false;
        uint8_t stagedValues[LiveInstrumentCount] = {};
        uint8_t stagedDepths[LiveInstrumentCount] = {};
        for (unsigned slot = 0; slot < LiveInstrumentCount; ++slot)
        {
            const int part = slotParts[slot];
            if (part < 0) continue;
            if (part >= static_cast<int>(LiveInstrumentCount)
                || vcedDataByPart[part] == 0
                || !CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                    vcedDataByPart[part][VcedOperatorValueOffset],
                    &stagedValues[slot])
                || !CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                    vcedDataByPart[part][VcedOperatorDepthOffset],
                    &stagedDepths[slot]))
                return false;
        }
        memcpy(operatorValues, stagedValues, sizeof(stagedValues));
        memcpy(operatorDepths, stagedDepths, sizeof(stagedDepths));
        return true;
    }

    // Live shared-allocator counterpart to BuildInstrumentParameterArrays.
    // Each physical slot supplies the exact voice image captured by the engine
    // allocator; two slots owned by one part may legitimately reference
    // different voice targets. This mirrors F_A100/F_A110 after F_9AD2 has
    // expanded the selected voice parameter into that slot.
    static bool BuildInstrumentParameterArraysFromSlots(
        const uint8_t *const vcedDataBySlot[LiveInstrumentCount],
        const int8_t slotParts[LiveInstrumentCount],
        uint8_t operatorValues[LiveInstrumentCount],
        uint8_t operatorDepths[LiveInstrumentCount])
    {
        if (vcedDataBySlot == 0 || slotParts == 0
            || operatorValues == 0 || operatorDepths == 0)
            return false;
        uint8_t stagedValues[LiveInstrumentCount] = {};
        uint8_t stagedDepths[LiveInstrumentCount] = {};
        for (unsigned slot = 0; slot < LiveInstrumentCount; ++slot)
        {
            const int part = slotParts[slot];
            if (part < -1 || part >= static_cast<int>(LiveInstrumentCount))
                return false;
            if (part < 0)
            {
                if (vcedDataBySlot[slot] != 0) return false;
                continue;
            }
            if (vcedDataBySlot[slot] == 0
                || !CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                    vcedDataBySlot[slot][VcedOperatorValueOffset],
                    &stagedValues[slot])
                || !CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                    vcedDataBySlot[slot][VcedOperatorDepthOffset],
                    &stagedDepths[slot]))
                return false;
        }
        memcpy(operatorValues, stagedValues, sizeof(stagedValues));
        memcpy(operatorDepths, stagedDepths, sizeof(stagedDepths));
        return true;
    }

    static bool UpdateHalf(
        const CTX81ZDelayControllerRefresh::EntryInput *controllerInputs,
        const uint8_t *voiceScale, const uint8_t *branchFlags,
        const uint8_t *operatorOutputBase, const uint8_t *previousDynamic,
        unsigned half, uint8_t effectFlags, uint8_t effectState,
        TResult *result)
    {
        if (controllerInputs == 0 || voiceScale == 0 || branchFlags == 0
            || operatorOutputBase == 0 || previousDynamic == 0
            || result == 0 || half > 1)
            return false;

        TResult stagedResult = {};
        stagedResult.WriteCount = 0;
        stagedResult.ControllerWriteCount = 0;
        stagedResult.OperatorWriteCount = 0;
        for (unsigned i = 0; i < 8; ++i)
        {
            stagedResult.OperatorBreath[i] = controllerInputs[i].previousOperatorBreath;
            stagedResult.OperatorLevel[i] = controllerInputs[i].previousOperatorLevel;
        }
        for (unsigned i = 0; i < 32; ++i)
            stagedResult.DynamicTable[i] = previousDynamic[i];

        if (!CTX81ZDelayControllerRefresh::UpdateHalf(
                controllerInputs, half, stagedResult.ControllerEntries))
            return false;

        const unsigned first = half * 4u;
        for (unsigned i = first; i < first + 4u; ++i)
        {
            const CTX81ZDelayControllerRefresh::EntryResult &entry =
                stagedResult.ControllerEntries[i];
            stagedResult.OperatorBreath[i] = entry.operatorBreath;
            stagedResult.OperatorLevel[i] = entry.operatorLevel;
            if (entry.outputChanged)
            {
                TWrite &write = stagedResult.Writes[stagedResult.WriteCount++];
                write.Register = entry.outputIndex;
                write.Value = entry.output;
                ++stagedResult.ControllerWriteCount;
            }
        }

        if (!CTX81ZDelayDynamicOperatorTable::UpdateHalf(
                voiceScale, stagedResult.OperatorBreath, stagedResult.OperatorLevel,
                branchFlags, half, stagedResult.DynamicTable))
            return false;

        const unsigned halfOffset = half * 4u;
        for (int group = 3; group >= 0; --group)
        {
            for (int op = 3; op >= 0; --op)
            {
                const unsigned destination = static_cast<unsigned>(group) * 8u
                    + static_cast<unsigned>(op) + halfOffset;
                uint8_t address = 0;
                uint8_t value = 0;
                if (!CTX81ZDelayDynamicOperatorTable::CalculateOutput(
                        destination,
                        stagedResult.DynamicTable[destination],
                        operatorOutputBase[destination], effectFlags,
                        effectState, &address, &value))
                    return false;
                TWrite &write = stagedResult.Writes[stagedResult.WriteCount++];
                write.Register = address;
                write.Value = value;
                ++stagedResult.OperatorWriteCount;
            }
        }
        if (stagedResult.WriteCount > 20u
            || stagedResult.ControllerWriteCount > 4u
            || stagedResult.OperatorWriteCount != 16u)
            return false;
        *result = stagedResult;
        return true;
    }
};



 
// Pure model of the upstream F_EC17/F_EC77/F_ECFE/F_ED1E state
// construction feeding the phase-effect M7753[8] table. Caller supplies
// firmware slot flags and INST_VOLUME snapshots; this class performs no
// scheduling or hardware I/O. Important: its M7753[8] and M775D[8]
// arrays, plus M7751/M7752 intermediates, overlap the four-record Delay
// structure-of-arrays region (see docs/DELAY-FOUR-RECORD-LIFECYCLE.md).
// This logical model is not independent backing RAM that can safely coexist
// with CTX81ZDelayRecordBank.
class CTX81ZDelayEffectState
{
public:
    enum { SlotCount = 8, RefreshPeriod = 60 };

    struct TState
    {
        uint8_t M775B;
        uint8_t M775C;
        uint8_t M7753[SlotCount];
        uint8_t RefreshCounter;
        uint8_t ModulationCounter;
    };

    struct TInputs
    {
        uint8_t PartFlags[SlotCount]; // M775D indexed by physical slot; bit 0 active, bit 1 selects M7752
        uint8_t InstrumentVolume[SlotCount];
        uint8_t EffectFlags;          // M776B
        uint8_t EffectDepth;          // EF2D
        uint8_t EffectRate;           // EF2R_VALUE
        uint8_t EffectSwap;           // EF2S
        uint8_t NoteNumber;
        uint8_t NoteVelocity;
        uint8_t AlternateValue;       // M7836
    };

    // F_E963 builds M775D[physicalSlot] from M7933[physicalSlot] and
    // M793B[physicalSlot]. Despite the legacy PartFlags name below, these
    // are eight physical-slot flags, not eight part-indexed flags. The
    // firmware skips empty/odd assignment bytes and selectors with bit 7
    // set; accepted assignment bytes are masked to even bits and marked
    // active with bit 0.
    static bool BuildPartFlags(const uint8_t assignment[SlotCount],
                               const uint8_t selector[SlotCount],
                               uint8_t flags[SlotCount])
    {
        if (assignment == 0 || selector == 0 || flags == 0) return false;
        uint8_t staged[SlotCount] = {};
        bool enabled = false;
        for (unsigned i = 0; i < SlotCount; ++i)
        {
            if (assignment[i] == 0 || (assignment[i] & 0x01u) != 0
                || (selector[i] & 0x80u) != 0)
                continue;
            staged[i] = static_cast<uint8_t>((assignment[i] & 0xFEu) | 0x01u);
            enabled = true;
        }
        memcpy(flags, staged, sizeof(staged));
        return enabled;
    }

    // F_C7C2: initialization-time upper bound for Master Volume.
    static uint8_t ClampM776DForInitialization(uint8_t value)
    {
        return value > 0xB1 ? 0xB1 : value;
    }

    // F_AB9E: UI/editor event handling for the Master Volume M776D value.
    // Indices 0x0D/0x0E only clear M009A; index 0x0B decrements the
    // seven-bit value, all other accepted indices increment it.
    static bool UpdateM776D(uint8_t current, uint8_t eventIndex,
                            uint8_t *next, bool *updateFlag)
    {
        if (next == 0 || updateFlag == 0) return false;
        if (eventIndex == 0x0D || eventIndex == 0x0E)
        {
            *next = current;
            *updateFlag = false;
            return true;
        }
        unsigned value = current >> 1;
        if (eventIndex == 0x0B)
        {
            if (value != 0) --value;
        }
        else if (value != 0x7F)
            ++value;
        *next = static_cast<uint8_t>(value << 1);
        *updateFlag = true;
        return true;
    }

    static void Reset(TState *state)
    {
        if (state == 0) return;
        memset(state, 0, sizeof(*state));
    }

    // F_EC17: refreshes M775B/M775C and the periodic counter. M775D and
    // InstrumentVolume are both indexed by physical firmware slot. It returns
    // true only on the 60th enabled tick, when a new snapshot is produced.
    static bool Refresh(TState *state, const TInputs &in)
    {
        if (state == 0 || (in.EffectFlags & 0x02u) == 0) return false;
        state->RefreshCounter = static_cast<uint8_t>(state->RefreshCounter + 1u);
        if (state->RefreshCounter != RefreshPeriod) return false;
        state->RefreshCounter = 0;

        uint8_t maximumVolume = 0;
        for (unsigned i = 0; i < SlotCount; ++i)
            if (in.PartFlags[i] != 0 && in.InstrumentVolume[i] > maximumVolume)
                maximumVolume = in.InstrumentVolume[i];

        const uint8_t inverse = CTX81ZDelayDynamicOperatorTable::
            LookupA82BForController(static_cast<uint8_t>(~maximumVolume));
        const uint8_t curveIndex = static_cast<uint8_t>(~inverse);
        state->M775B = LookupEF41(curveIndex);

        if (in.EffectDepth == 0)
            state->M775C = HighProduct(state->M775B, in.EffectRate);
        else if (in.EffectRate >= 0x40u)
            state->M775C = state->M775B;
        else
            state->M775C = HighProduct(state->M775B,
                static_cast<uint8_t>(in.EffectRate << 2));
        return true;
    }

    // F_EC77's note/velocity path. slotIndex is the physical firmware slot
    // whose M775D flag enables the event. F_ED1E then writes M7753 by slot,
    // selecting M7751/M7752 from that slot's M7933 bit 1. Caller models
    // F_ECDD's matching decrement separately.
    static bool ApplyNoteEvent(TState *state, const TInputs &in,
                               unsigned slotIndex)
    {
        if (state == 0 || slotIndex >= SlotCount
            || (in.EffectFlags & 0x02u) == 0 || in.EffectDepth == 0
            || in.PartFlags[slotIndex] == 0)
            return false;
        state->ModulationCounter = static_cast<uint8_t>(
            state->ModulationCounter + 1u);
        if (state->ModulationCounter != 1u) return false;

        uint8_t modulation = static_cast<uint8_t>(
            (in.EffectDepth == 1u ? in.NoteVelocity : in.NoteNumber) << 1);
        if (in.EffectRate >= 0x41u && modulation != 0x80u)
        {
            if (modulation >= 0x80u)
            {
                const uint8_t centered = static_cast<uint8_t>(modulation - 0x80u);
                const uint16_t product = HighProduct16(centered, in.EffectRate);
                if ((product >> 8) >= 0x20u) modulation = 0xFF;
                else modulation = static_cast<uint8_t>(
                    ((product << 2) >> 8) + 0x80u);
            }
            else
            {
                const uint8_t centered = static_cast<uint8_t>(
                    static_cast<uint8_t>(0u - modulation) - 0x80u);
                const uint16_t product = HighProduct16(centered, in.EffectRate);
                if ((product >> 8) >= 0x20u) modulation = 0;
                else modulation = static_cast<uint8_t>(
                    0u - static_cast<uint8_t>(((product << 2) >> 8) + 0x80u));
            }
        }
        ApplyED1E(state, in, modulation);
        return true;
    }

    // F_ECFE's alternate M7836 path, only called when EF2D is zero. Its
    // F_ED1E writeback also addresses M7753 by physical firmware slot.
    static bool ApplyAlternateEvent(TState *state, const TInputs &in)
    {
        if (state == 0 || in.EffectDepth != 0
            || (in.EffectFlags & 0x02u) == 0) return false;
        const uint8_t difference = static_cast<uint8_t>(
            in.AlternateValue - 0x3Fu);
        const uint8_t magnitude = difference < 0x80u
            ? static_cast<uint8_t>(difference << 1)
            : static_cast<uint8_t>(static_cast<uint8_t>(~difference) << 1);
        ApplyED1E(state, in, magnitude);
        return true;
    }

    static void EndNoteEvent(TState *state, const TInputs &in,
                             unsigned slotIndex)
    {
        if (state == 0 || slotIndex >= SlotCount
            || (in.EffectFlags & 0x02u) == 0 || in.EffectDepth == 0
            || in.PartFlags[slotIndex] == 0) return;
        if (state->ModulationCounter != 0)
            --state->ModulationCounter;
    }

private:
    static uint16_t HighProduct16(uint8_t a, uint8_t b)
    { return static_cast<uint16_t>(static_cast<unsigned>(a) * b); }

    static uint8_t HighProduct(uint8_t a, uint8_t b)
    { return static_cast<uint8_t>(HighProduct16(a, b) >> 8); }

    static uint8_t LookupEF41(unsigned index)
    {
        static const uint8_t Table[256] = {
            0x00,0x08,0x0c,0x13,0x18,0x1d,0x20,0x27,
            0x2b,0x30,0x33,0x38,0x3c,0x3f,0x43,0x47,
            0x4b,0x50,0x54,0x58,0x5b,0x5f,0x63,0x65,
            0x68,0x6c,0x6f,0x72,0x75,0x78,0x7b,0x7d,
            0x80,0x83,0x9a,0x9c,0x8b,0x8d,0x90,0x92,
            0x94,0x96,0x99,0x9b,0x9d,0x9f,0xa1,0xa3,
            0xa5,0xa7,0xa9,0xab,0xad,0xae,0xb0,0xb2,
            0xb3,0xb5,0xb7,0xb8,0xba,0xbb,0xbd,0xbe,
            0xbf,0xc1,0xc2,0xc4,0xc5,0xc6,0xc7,0xc9,
            0xca,0xcb,0xcc,0xcd,0xce,0xcf,0xd1,0xd1,
            0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd8,
            0xd9,0xda,0xdb,0xdc,0xdc,0xdd,0xde,0xde,
            0xdf,0xe0,0xe1,0xe1,0xe2,0xe2,0xe3,0xe4,
            0xe4,0xe5,0xe5,0xe6,0xe6,0xe7,0xe7,0xe8,
            0xe8,0xe9,0xe9,0xea,0xea,0xeb,0xeb,0xeb,
            0xec,0xec,0xed,0xed,0xed,0xee,0xee,0xee,
            0xef,0xef,0xf0,0xf0,0xf0,0xf0,0xf1,0xf1,
            0xf1,0xf2,0xf2,0xf2,0xf2,0xf3,0xf3,0xf3,
            0xf3,0xf4,0xf4,0xf4,0xf4,0xf5,0xf5,0xf5,
            0xf5,0xf5,0xf6,0xf6,0xf6,0xf6,0xf6,0xf6,
            0xf7,0xf7,0xf7,0xf7,0xf7,0xf7,0xf8,0xf8,
            0xf8,0xf8,0xf8,0xf8,0xf8,0xf9,0xf9,0xf9,
            0xf9,0xf9,0xf9,0xf9,0xf9,0xfa,0xfa,0xfa,
            0xfa,0xfa,0xfa,0xfa,0xfa,0xfa,0xfa,0xfa,
            0xfb,0xfb,0xfb,0xfb,0xfb,0xfb,0xfb,0xfb,
            0xfb,0xfb,0xfb,0xfb,0xfb,0xfc,0xfc,0xfc,
            0xfc,0xfc,0xfc,0xfc,0xfc,0xfc,0xfc,0xfc,
            0xfc,0xfc,0xfc,0xfc,0xfc,0xfc,0xfc,0xfc,
            0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,
            0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,
            0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,0xfd,
            0xfd,0xfd,0xfd,0xfd,0xfd,0xfe,0xfe,0xff
        };
        return Table[index & 0xFFu];
    }

    static void ApplyED1E(TState *state, const TInputs &in,
                          uint8_t modulation)
    {
        uint8_t productHigh;
        if (in.EffectDepth == 0)
            productHigh = HighProduct(modulation, in.EffectRate);
        else if (in.EffectRate < 0x40u)
            productHigh = HighProduct(modulation,
                static_cast<uint8_t>(in.EffectRate << 2));
        else
            productHigh = HighProduct(modulation, state->M775B);

        uint8_t first = static_cast<uint8_t>(state->M775C - productHigh);
        uint8_t second = productHigh;
        if (in.EffectSwap != 0)
        {
            const uint8_t temporary = first;
            first = second;
            second = temporary;
        }
        for (unsigned i = 0; i < SlotCount; ++i)
        {
            if (in.PartFlags[i] == 0)
                state->M7753[i] = 0;
            else
                state->M7753[i] = (in.PartFlags[i] & 0x02u)
                    ? second : first;
        }
    }
};


// Four native DX11 Delay records. Firmware stores their fields as six
// four-byte arrays beginning at M7751, M7755, M7759, M775D, M7761 and M7765;
// M7751..M7754 are the four source-note bytes, not structure base addresses.
// This host model uses records for convenient ownership while keeping the
// feedback accumulator separate from MIDI velocity/operator output level.
class CTX81ZDelayRecordBank
{
public:
    static const unsigned Capacity = 4;
    static const unsigned MaxEventsPerTick = Capacity * 2;

    enum EEventType { EchoStart, EchoStop };

    struct TSourceIdentity
    {
        // 0xFF means that the caller did not supply allocator ownership.
        uint8_t Part;
        uint8_t Instrument;
        uint8_t VoiceNumber;
        uint32_t AllocatorToken;
    };

    struct TEvent
    {
        EEventType Type;
        uint8_t SourceNote;
        uint8_t Note;
        uint8_t Level;
        uint8_t EchoIndex;
        uint8_t InstrumentCode;
        uint8_t RecordIndex;
        uint32_t RecordId;
        TSourceIdentity Source;
    };

    // Two-phase allocation for the live engine. Preparing an allocation
    // identifies the record incarnation that must be silenced before record
    // zero can be reused. No record state changes until CommitAllocation().
    struct TAllocation
    {
        uint8_t SourceNote;
        uint8_t EffectLevel;
        uint8_t Level;
        uint8_t DelayTime;
        uint8_t Pitch;
        uint8_t Feedback;
        uint8_t RecordIndex;
        uint32_t ExpectedBankAge;
        uint32_t ExpectedAllocationGeneration;
        uint32_t NewRecordId;
        uint32_t EvictedRecordId;
        TSourceIdentity Source;
        bool ReplacesActiveRecord;
        // Detect accidental edits to this caller-visible preparation value.
        // This is an integrity check, not a security boundary.
        uint32_t ValidationTag;
    };

    struct TRecordIdentity
    {
        uint8_t RecordIndex;
        uint32_t RecordId;
    };

    // Preview a timer tick so the live engine can acknowledge OPZ events
    // before committing the associated firmware countdown changes.
    struct TTickPlan
    {
        uint32_t ExpectedStateGeneration;
        unsigned EventCount;
        TEvent Events[MaxEventsPerTick];
    };

    bool PrepareTick(TTickPlan *plan) const
    {
        if (plan == 0) return false;
        CTX81ZDelayRecordBank staged = *this;
        TTickPlan result = {};
        result.ExpectedStateGeneration = m_StateGeneration;
        result.EventCount = staged.Tick(result.Events, MaxEventsPerTick);
        *plan = result;
        return true;
    }

    bool CommitTick(const TTickPlan &plan)
    {
        if (plan.ExpectedStateGeneration != m_StateGeneration
            || plan.EventCount > MaxEventsPerTick)
            return false;
        CTX81ZDelayRecordBank staged = *this;
        TEvent events[MaxEventsPerTick];
        const unsigned count = staged.Tick(events, MaxEventsPerTick);
        if (count != plan.EventCount) return false;
        for (unsigned i = 0; i < count; ++i)
            if (!SameEvent(events[i], plan.Events[i])) return false;
        memcpy(m_Records, staged.m_Records, sizeof(m_Records));
        m_Age = staged.m_Age;
        m_StateGeneration = staged.m_StateGeneration;
        return true;
    }

    bool PrepareAllocation(uint8_t sourceNote, unsigned effectLevel,
                           unsigned delayTime, unsigned pitch,
                           unsigned feedback, const TSourceIdentity &source,
                           TAllocation *allocation) const
    {
        if (allocation == 0 || sourceNote > 127 || effectLevel > 99
            || delayTime > 127 || pitch > 48 || feedback > 7
            || !IsValidSourceIdentity(source))
            return false;
        uint8_t level = 0;
        if (!CTX81ZDelayFeedback::InitializeForNote(
                effectLevel, sourceNote, &level))
            return false;

        unsigned slot = Capacity;
        for (unsigned i = 0; i < Capacity; ++i)
            if (!m_Records[i].Active) { slot = i; break; }
        const bool replacing = slot == Capacity;
        if (replacing) slot = 0;

        TAllocation staged;
        staged.SourceNote = sourceNote;
        staged.EffectLevel = static_cast<uint8_t>(effectLevel);
        staged.Level = level;
        staged.DelayTime = static_cast<uint8_t>(delayTime);
        staged.Pitch = static_cast<uint8_t>(pitch);
        staged.Feedback = static_cast<uint8_t>(feedback);
        staged.RecordIndex = static_cast<uint8_t>(slot);
        staged.ExpectedBankAge = m_Age;
        staged.ExpectedAllocationGeneration = m_AllocationGeneration;
        staged.NewRecordId = m_Age + 1u;
        if (staged.NewRecordId == 0) staged.NewRecordId = 1;
        staged.EvictedRecordId = replacing ? m_Records[slot].Age : 0;
        staged.Source = source;
        staged.ReplacesActiveRecord = replacing;
        staged.ValidationTag = AllocationTag(staged);
        *allocation = staged;
        return true;
    }

    // Commit only if the bank has not changed since preparation and the
    // selected slot still has the exact incarnation reported for eviction.
    // The caller must stop/acknowledge all voices for EvictedRecordId first.
    bool CommitAllocation(const TAllocation &allocation,
                          TRecordIdentity *createdRecord = 0)
    {
        const uint32_t expectedRecordId = NextRecordId(m_Age);
        if (allocation.RecordIndex >= Capacity
            || allocation.SourceNote > 127 || allocation.EffectLevel > 99
            || allocation.Level == 0 || allocation.DelayTime > 127 || allocation.Pitch > 48
            || allocation.Feedback > 7
            || !IsValidSourceIdentity(allocation.Source)
            || allocation.NewRecordId != expectedRecordId
            || allocation.ExpectedBankAge != m_Age
            || allocation.ExpectedAllocationGeneration != m_AllocationGeneration
            || allocation.ValidationTag != AllocationTag(allocation))
            return false;

        // Recompute the firmware allocation policy as well as validating the
        // record incarnation. TAllocation is a caller-visible value object;
        // changing its slot/replacement flags must not redirect an eviction.
        unsigned expectedSlot = Capacity;
        for (unsigned i = 0; i < Capacity; ++i)
            if (!m_Records[i].Active) { expectedSlot = i; break; }
        const bool expectedReplacement = expectedSlot == Capacity;
        if (expectedReplacement) expectedSlot = 0;
        if (allocation.RecordIndex != expectedSlot
            || allocation.ReplacesActiveRecord != expectedReplacement)
            return false;

        const TRecord &current = m_Records[allocation.RecordIndex];
        if (allocation.ReplacesActiveRecord)
        {
            if (!current.Active || current.Age != allocation.EvictedRecordId
                || allocation.EvictedRecordId == 0)
                return false;
        }
        else if (current.Active || allocation.EvictedRecordId != 0)
            return false;

        uint8_t expectedLevel = 0;
        if (!CTX81ZDelayFeedback::InitializeForNote(
                allocation.EffectLevel, allocation.SourceNote, &expectedLevel)
            || expectedLevel != allocation.Level)
            return false;
        TRecord record;
        memset(&record, 0, sizeof(record));
        record.Active = true;
        record.SourceNote = allocation.SourceNote;
        record.Level = allocation.Level;
        record.EchoCount = 1;
        record.EchoCountdown = static_cast<uint8_t>(allocation.DelayTime + 1u);
        record.DelayTime = allocation.DelayTime;
        record.Pitch = allocation.Pitch;
        record.Feedback = allocation.Feedback;
        record.Age = allocation.NewRecordId;
        record.Source = allocation.Source;
        m_Records[allocation.RecordIndex] = record;
        m_Age = allocation.NewRecordId;
        m_AllocationGeneration = NextRecordId(m_AllocationGeneration);
        ++m_StateGeneration;
        if (createdRecord)
        {
            createdRecord->RecordIndex = allocation.RecordIndex;
            createdRecord->RecordId = allocation.NewRecordId;
        }
        return true;
    }

    CTX81ZDelayRecordBank() : m_Age(0), m_StateGeneration(0),
        m_AllocationGeneration(0)
    { memset(m_Records, 0, sizeof(m_Records)); }

    void Reset()
    {
        m_Age = 0;
        m_AllocationGeneration = NextRecordId(m_AllocationGeneration);
        ++m_StateGeneration;
        memset(m_Records, 0, sizeof(m_Records));
    }

    bool Allocate(uint8_t sourceNote, unsigned effectLevel,
                  unsigned delayTime, unsigned pitch, unsigned feedback,
                  bool *stopInstrumentVoices = 0)
    {
        TSourceIdentity source = { 0xFF, 0xFF, 0xFF, 0 };
        return AllocateOwned(sourceNote, effectLevel, delayTime, pitch,
                             feedback, source, stopInstrumentVoices);
    }

    // Allocator-facing variant. Ownership is copied into the record and every
    // start/stop event, so an eventual engine adapter can route generated
    // notes and release them without guessing from MIDI note or current part.
    bool AllocateOwned(uint8_t sourceNote, unsigned effectLevel,
                       unsigned delayTime, unsigned pitch, unsigned feedback,
                       const TSourceIdentity &source,
                       bool *stopInstrumentVoices = 0)
    {
        if (stopInstrumentVoices) *stopInstrumentVoices = false;
        if (sourceNote > 127 || delayTime > 127 || pitch > 48 || feedback > 7
            || !IsValidSourceIdentity(source))
            return false;

        // Validate the initial recurrence before modifying a full record bank.
        uint8_t level = 0;
        if (!CTX81ZDelayFeedback::InitializeForNote(
                effectLevel, sourceNote, &level))
            return false;

        unsigned slot = Capacity;
        for (unsigned i = 0; i < Capacity; ++i)
            if (!m_Records[i].Active) { slot = i; break; }
        // F_EA0E clears record zero and calls F_E821 before reusing it.
        if (slot == Capacity)
        {
            slot = 0;
            memset(&m_Records[slot], 0, sizeof(m_Records[slot]));
            if (stopInstrumentVoices) *stopInstrumentVoices = true;
        }

        TRecord record;
        memset(&record, 0, sizeof(record));
        record.Active = true;
        record.SourceNote = sourceNote;
        record.Level = level;
        record.EchoCount = 1;
        record.EchoCountdown = static_cast<uint8_t>(delayTime + 1u);
        record.DelayTime = static_cast<uint8_t>(delayTime);
        record.Pitch = static_cast<uint8_t>(pitch);
        record.Feedback = static_cast<uint8_t>(feedback);
        m_Age = NextRecordId(m_Age);
        record.Age = m_Age;
        record.Source = source;
        m_Records[slot] = record;
        m_AllocationGeneration = NextRecordId(m_AllocationGeneration);
        ++m_StateGeneration;
        return true;
    }

    // F_EA9B starts the stop sequence for the oldest matching record that
    // has not already received Note Off.
    bool NoteOff(uint8_t sourceNote)
    {
        return NoteOffMatching(sourceNote, 0, false);
    }

    // Disambiguate overlapping same-pitch keys from different parts or
    // allocator generations. This selects the oldest matching owned record,
    // preserving the firmware's record ordering within that owner.
    bool NoteOffOwned(uint8_t sourceNote, const TSourceIdentity &source)
    {
        return NoteOffMatching(sourceNote, &source, true);
    }

    // One F_EAE6 timer service. Echo processing precedes stop processing,
    // matching the firmware's instruction order for each record.
    unsigned Tick(TEvent *events, unsigned capacity)
    {
        if (events == 0 || capacity < MaxEventsPerTick) return 0;
        unsigned count = 0;
        for (unsigned i = 0; i < Capacity; ++i)
        {
            TRecord &record = m_Records[i];
            if (!record.Active) continue;

            if (record.Level != 0)
            {
                --record.EchoCountdown;
                if (record.EchoCountdown == 0)
                {
                    if (count < capacity)
                    {
                        TEvent &event = events[count++];
                        event.Type = EchoStart;
                        event.SourceNote = record.SourceNote;
                        event.Level = record.Level;
                        event.EchoIndex = record.EchoCount;
                        event.InstrumentCode = InstrumentCode(record.EchoCount);
                        event.RecordIndex = static_cast<uint8_t>(i);
                        event.RecordId = record.Age;
                        event.Source = record.Source;
                        if (!CTX81ZDelayPitch::Calculate(record.SourceNote,
                                record.Pitch, record.EchoCount, &event.Note))
                            --count;
                    }

                    ++record.EchoCount;
                    uint8_t nextLevel = 0;
                    if (!CTX81ZDelayFeedback::Advance(record.Level,
                            record.Feedback, &nextLevel))
                        record.Level = 0;
                    else
                    {
                        record.Level = nextLevel;
                        record.EchoCountdown =
                            static_cast<uint8_t>(record.DelayTime + 1u);
                    }
                }
            }

            if (record.StopCount != 0)
            {
                --record.StopCountdown;
                if (record.StopCountdown == 0)
                {
                    if (count < capacity)
                    {
                        TEvent &event = events[count++];
                        event.Type = EchoStop;
                        event.SourceNote = record.SourceNote;
                        event.Level = 0;
                        event.EchoIndex = record.StopCount;
                        event.InstrumentCode = InstrumentCode(record.StopCount);
                        event.RecordIndex = static_cast<uint8_t>(i);
                        event.RecordId = record.Age;
                        event.Source = record.Source;
                        if (!CTX81ZDelayPitch::Calculate(record.SourceNote,
                                record.Pitch, record.StopCount, &event.Note))
                            --count;
                    }

                    ++record.StopCount;
                    if (record.StopCount == record.EchoCount
                        && record.Level == 0)
                        memset(&record, 0, sizeof(record));
                    else
                        record.StopCountdown =
                            static_cast<uint8_t>(record.DelayTime + 1u);
                }
            }
        }
        ++m_StateGeneration;
        return count;
    }

    unsigned GetActiveCount() const
    {
        unsigned count = 0;
        for (unsigned i = 0; i < Capacity; ++i)
            if (m_Records[i].Active) ++count;
        return count;
    }

private:
    static uint32_t AllocationTag(const TAllocation &allocation)
    {
        // Hash fields individually; never include structure padding.
        uint32_t hash = 2166136261u;
        const uint32_t values[] = {
            allocation.SourceNote, allocation.EffectLevel, allocation.Level,
            allocation.DelayTime, allocation.Pitch, allocation.Feedback,
            allocation.RecordIndex, allocation.ExpectedBankAge,
            allocation.ExpectedAllocationGeneration, allocation.NewRecordId,
            allocation.EvictedRecordId, allocation.Source.Part,
            allocation.Source.Instrument, allocation.Source.VoiceNumber,
            allocation.Source.AllocatorToken,
            allocation.ReplacesActiveRecord ? 1u : 0u
        };
        for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        {
            uint32_t value = values[i];
            for (unsigned byte = 0; byte < 4; ++byte)
            {
                hash ^= static_cast<uint8_t>(value);
                hash *= 16777619u;
                value >>= 8;
            }
        }
        return hash == 0 ? 1u : hash;
    }

    static bool SameEvent(const TEvent &a, const TEvent &b)
    {
        return a.Type == b.Type && a.SourceNote == b.SourceNote
            && a.Note == b.Note && a.Level == b.Level
            && a.EchoIndex == b.EchoIndex
            && a.InstrumentCode == b.InstrumentCode
            && a.RecordIndex == b.RecordIndex && a.RecordId == b.RecordId
            && a.Source.Part == b.Source.Part
            && a.Source.Instrument == b.Source.Instrument
            && a.Source.VoiceNumber == b.Source.VoiceNumber
            && a.Source.AllocatorToken == b.Source.AllocatorToken;
    }

    static uint32_t NextRecordId(uint32_t current)
    {
        const uint32_t next = current + 1u;
        return next == 0 ? 1u : next;
    }

    static bool IsValidSourceIdentity(const TSourceIdentity &source)
    {
        // Legacy Allocate() uses an entirely absent identity. A tracked
        // source must provide every ownership field and a nonzero generation
        // token; partially populated identities cannot safely match Note Off.
        if (source.AllocatorToken == 0)
            return source.Part == 0xFFu
                && source.Instrument == 0xFFu
                && source.VoiceNumber == 0xFFu;
        return source.Part < 8 && source.Instrument < 8
            && source.VoiceNumber < 160;
    }

    bool NoteOffMatching(uint8_t sourceNote,
                         const TSourceIdentity *source, bool matchSource)
    {
        int selected = -1;
        for (unsigned i = 0; i < Capacity; ++i)
        {
            const TRecord &record = m_Records[i];
            if (!record.Active || record.SourceNote != sourceNote
                || record.StopCount != 0) continue;
            if (matchSource
                && (record.Source.Part != source->Part
                    || record.Source.Instrument != source->Instrument
                    || record.Source.VoiceNumber != source->VoiceNumber
                    || record.Source.AllocatorToken != source->AllocatorToken))
                continue;
            if (selected < 0 || IsOlder(record.Age, m_Records[selected].Age))
                selected = static_cast<int>(i);
        }
        if (selected < 0) return false;
        TRecord &record = m_Records[selected];
        record.StopCount = 1;
        record.StopCountdown = static_cast<uint8_t>(record.DelayTime + 1u);
        ++m_StateGeneration;
        return true;
    }

    struct TRecord
    {
        bool Active;
        uint8_t SourceNote;
        uint8_t Level;
        uint8_t EchoCount;
        uint8_t StopCount;
        uint8_t EchoCountdown;
        uint8_t StopCountdown;
        uint8_t DelayTime;
        uint8_t Pitch;
        uint8_t Feedback;
        uint32_t Age;
        TSourceIdentity Source;
    };

    static bool IsOlder(uint32_t candidate, uint32_t reference)
    { return static_cast<int32_t>(candidate - reference) < 0; }

    static uint8_t InstrumentCode(unsigned count)
    {
        return count <= 1 ? 0x0C : count == 2 ? 0x14
            : count == 3 ? 0x24 : 0x44;
    }

    TRecord m_Records[Capacity];
    uint32_t m_Age;
    uint32_t m_StateGeneration;
    // Changes only when records are reset or allocated, so timer ticks and
    // Note Off do not invalidate a prepared replacement after key-off work.
    uint32_t m_AllocationGeneration;
};

// Source-key ownership survives allocator slot reuse. A physical OPZ slot
// may be stolen before MIDI Note Off arrives, so the live engine keeps this
// bounded key ledger separately from TSlot. Tokens are allocated by the
// engine and must be unique for each source-key lifetime.
class CTX81ZDelaySourceTracker
{
public:
    static const unsigned Capacity = 32;

    struct TSource
    {
        uint8_t Note;
        uint8_t Part;
        uint8_t Instrument;
        uint8_t VoiceNumber;
        uint32_t AllocatorToken;
        uint32_t Age;
        bool KeyDown;
    };

    CTX81ZDelaySourceTracker() : m_Count(0), m_Age(0)
    { memset(m_Sources, 0, sizeof(m_Sources)); }

    void Reset()
    {
        m_Count = 0;
        m_Age = 0;
        memset(m_Sources, 0, sizeof(m_Sources));
    }

    bool Register(uint8_t note, uint8_t part, uint8_t instrument,
                  uint8_t voiceNumber, uint32_t allocatorToken)
    {
        if (note > 127 || part >= 8 || instrument >= 8
            || voiceNumber >= 160 || allocatorToken == 0
            || m_Count == Capacity)
            return false;
        for (unsigned i = 0; i < m_Count; ++i)
            if (m_Sources[i].AllocatorToken == allocatorToken)
                return false;

        TSource source;
        source.Note = note;
        source.Part = part;
        source.Instrument = instrument;
        source.VoiceNumber = voiceNumber;
        source.AllocatorToken = allocatorToken;
        source.Age = ++m_Age;
        source.KeyDown = true;
        m_Sources[m_Count++] = source;
        return true;
    }

    // Inspect the oldest physical key-down lifetime without consuming it.
    // This allows sustain to retain ownership until pedal release.
    bool FindOldest(uint8_t part, uint8_t note, TSource *source) const
    {
        if (part >= 8 || note > 127 || source == 0) return false;
        int selected = -1;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if (m_Sources[i].Part != part || m_Sources[i].Note != note
                || !m_Sources[i].KeyDown)
                continue;
            if (selected < 0 || IsOlder(m_Sources[i].Age, m_Sources[selected].Age))
                selected = static_cast<int>(i);
        }
        if (selected < 0) return false;
        *source = m_Sources[selected];
        return true;
    }

    bool TakeOldest(uint8_t part, uint8_t note, TSource *source)
    {
        if (!FindOldest(part, note, source)) return false;
        return RemoveToken(source->AllocatorToken);
    }

    bool GetAt(unsigned index, TSource *source) const
    {
        if (source == 0 || index >= m_Count) return false;
        *source = m_Sources[index];
        return true;
    }

    bool MarkSustained(uint32_t allocatorToken)
    {
        for (unsigned i = 0; i < m_Count; ++i)
            if (m_Sources[i].AllocatorToken == allocatorToken)
            {
                m_Sources[i].KeyDown = false;
                return true;
            }
        return false;
    }

    bool RemoveToken(uint32_t allocatorToken)
    {
        for (unsigned i = 0; i < m_Count; ++i)
            if (m_Sources[i].AllocatorToken == allocatorToken)
            {
                Erase(i);
                return true;
            }
        return false;
    }

    unsigned RemoveSustained(uint8_t part)
    {
        unsigned removed = 0;
        for (unsigned i = 0; i < m_Count; )
        {
            if (m_Sources[i].Part != part || m_Sources[i].KeyDown)
            { ++i; continue; }
            Erase(i);
            ++removed;
        }
        return removed;
    }

    unsigned ClearPart(uint8_t part)
    {
        unsigned removed = 0;
        for (unsigned i = 0; i < m_Count; )
        {
            if (m_Sources[i].Part != part) { ++i; continue; }
            Erase(i);
            ++removed;
        }
        return removed;
    }

    unsigned GetCount() const { return m_Count; }

private:
    static bool IsOlder(uint32_t candidate, uint32_t reference)
    { return static_cast<int32_t>(candidate - reference) < 0; }

    void Erase(unsigned index)
    {
        for (unsigned i = index + 1; i < m_Count; ++i)
            m_Sources[i - 1] = m_Sources[i];
        --m_Count;
        memset(&m_Sources[m_Count], 0, sizeof(m_Sources[m_Count]));
    }

    TSource m_Sources[Capacity];
    unsigned m_Count;
    uint32_t m_Age;
};

class CTX81ZDelayScheduler
{
public:
    // Temporary host-side pending queue. Yamaha firmware uses four logical
    // records in a structure-of-arrays RAM layout, with coupled echo/stop
    // counters; this queue is not yet a full replacement for that lifecycle.
    static const unsigned Capacity = 32;

    // Sequence numbers are compared modulo 2^32. With at most 32 live
    // events, their age distance is always far below the signed half-range.
    static bool IsOlderAge(uint32_t candidate, uint32_t reference)
    { return static_cast<int32_t>(candidate - reference) < 0; }

    struct TEvent
    {
        uint8_t Note;
        uint8_t Velocity;
        int8_t PitchSemitones;
        uint32_t DueMilliseconds;
        uint8_t EchoCount;
        uint32_t Age;
        uint32_t Group;
    };

    CTX81ZDelayScheduler() : m_Age(0), m_Count(0)
    { memset(m_Events, 0, sizeof(m_Events)); }

    void Reset()
    { m_Age = 0; m_Count = 0; memset(m_Events, 0, sizeof(m_Events)); }

    // delayTime is the DX11 parameter 0..127 (10 ms..1280 ms).
    // pitch is the DX11 parameter 0..48 (24 semitones below..above).
    bool Schedule(uint8_t note, uint8_t velocity, unsigned delayTime,
                  unsigned pitch, uint32_t nowMilliseconds, uint32_t group,
                  unsigned tickMilliseconds = 10, unsigned echoCount = 1)
    {
        if (note > 127 || velocity > 127 || delayTime > 127 || pitch > 48
            || tickMilliseconds == 0 || tickMilliseconds > 100
            || echoCount == 0 || echoCount > 255)
            return false;

        // Never discard an already accepted delayed note to make room
        // for a newer one. A full queue rejects the new event; callers can
        // retain their source-key bookkeeping and report the scheduling miss.
        if (m_Count == Capacity) return false;
        const unsigned slot = m_Count++;

        TEvent event;
        event.Note = note;
        event.Velocity = velocity;
        event.PitchSemitones = static_cast<int8_t>(static_cast<int>(pitch) - 24);
        event.DueMilliseconds = nowMilliseconds + (delayTime + 1u) * tickMilliseconds;
        event.EchoCount = static_cast<uint8_t>(echoCount);
        event.Age = ++m_Age;
        event.Group = group;
        m_Events[slot] = event;
        return true;
    }

    // Inspect the oldest due event without consuming it. The live engine
    // can prepare its OPZ operation first and commit the queue removal only
    // after the hardware write has succeeded.
    bool PeekDue(uint32_t nowMilliseconds, TEvent *event) const
    {
        if (event == 0) return false;
        int selected = -1;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if (static_cast<int32_t>(nowMilliseconds - m_Events[i].DueMilliseconds) < 0)
                continue;
            if (selected < 0 || IsOlderAge(m_Events[i].Age, m_Events[selected].Age))
                selected = static_cast<int>(i);
        }
        if (selected < 0) return false;
        *event = m_Events[selected];
        return true;
    }

    // Commit only the exact event returned by PeekDue. A stale, forged, or
    // no-longer-due token leaves the queue unchanged.
    bool CommitDue(uint32_t nowMilliseconds, const TEvent &event)
    {
        if (static_cast<int32_t>(nowMilliseconds - event.DueMilliseconds) < 0)
            return false;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            const TEvent &candidate = m_Events[i];
            if (candidate.Age != event.Age
                || candidate.Note != event.Note
                || candidate.Velocity != event.Velocity
                || candidate.PitchSemitones != event.PitchSemitones
                || candidate.DueMilliseconds != event.DueMilliseconds
                || candidate.EchoCount != event.EchoCount
                || candidate.Group != event.Group)
                continue;
            for (unsigned j = i + 1; j < m_Count; ++j)
                m_Events[j - 1] = m_Events[j];
            --m_Count;
            return true;
        }
        return false;
    }

    // Compatibility helper for callers that intentionally consume before
    // performing their work. New live-engine paths should use PeekDue and
    // CommitDue around the acknowledged operation.
    bool PopDue(uint32_t nowMilliseconds, TEvent *event)
    {
        if (!PeekDue(nowMilliseconds, event)) return false;
        return CommitDue(nowMilliseconds, *event);
    }

    unsigned CancelGroup(uint32_t group)
    {
        unsigned removed = 0;
        for (unsigned i = 0; i < m_Count; )
        {
            if (m_Events[i].Group != group) { ++i; continue; }
            for (unsigned j = i + 1; j < m_Count; ++j)
                m_Events[j - 1] = m_Events[j];
            --m_Count;
            ++removed;
        }
        return removed;
    }

    // A source voice may have been stolen by the allocator before MIDI
    // Note Off arrives. In that case the pending native Delay event still
    // needs to be cancelled by matching the oldest queued event for the key.
    unsigned CancelOldestGroupForNote(uint8_t note)
    {
        int selected = -1;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if (m_Events[i].Note != note) continue;
            if (selected < 0 || IsOlderAge(m_Events[i].Age, m_Events[selected].Age))
                selected = static_cast<int>(i);
        }
        if (selected < 0) return 0;
        return CancelGroup(m_Events[selected].Group);
    }

    unsigned GetPendingCount() const { return m_Count; }

private:
    TEvent m_Events[Capacity];
    uint32_t m_Age;
    unsigned m_Count;
};

#endif // _tx81zperformanceeffects_h

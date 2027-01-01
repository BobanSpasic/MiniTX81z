//
// tx81zdelayvoicesnapshot.h
//
// Host-side assembly of the voice-derived firmware Delay tables.
// This is a pure snapshot builder; it performs no OPZ I/O and does not
// connect the native Delay scheduler to the audio path.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayvoicesnapshot_h
#define _tx81zdelayvoicesnapshot_h

#include <stdint.h>
#include <string.h>
#include "tx81zvoice.h"
#include "tx81zperformance.h"
#include "tx81zfirmwareopzkey.h"
#include "tx81zperformanceeffects.h"
#include "tx81zdelaym780e.h"
#include "tx81zdelaym781e.h"
#include "tx81zdelayopzregister.h"

class CTX81ZDelayVoiceSnapshot
{
public:
    enum { SlotCount = 8, OperatorCount = 4 };

    struct TState
    {
        uint8_t M7853[32];
        uint8_t M78D3[64];
        uint8_t M7943[CTX81ZDelayOperatorLevel::M7943TableSize];
        uint8_t M791B[SlotCount];
        uint8_t M7913[SlotCount];
        uint8_t M7933[SlotCount];
        uint8_t M793B[SlotCount];
        uint8_t M7846[SlotCount];
        // Exact voice-bank identity for both M780E/M781E producer inputs.
        // The following source bytes are VCED $37 (Breath Pitch Bias) and
        // $36 (Breath Controller Amplitude), respectively.
        uint16_t M780ESourceVoiceTarget[SlotCount];
        uint8_t M780ESourceBreathPitchBias[SlotCount];
        uint16_t M780EIncrement[SlotCount];
        uint8_t M781ESourceBreathControllerAmplitude[SlotCount];
        uint16_t M781EIncrement[SlotCount];
        uint8_t M781EOPZRegister[SlotCount];
        uint8_t M781EOPZValue[SlotCount];
        uint16_t M781EOPZSourceVoiceTarget[SlotCount];
        uint8_t M781EOPZSourceInstrument[SlotCount];
        uint8_t M781EOPZValidMask;
        uint8_t M780ESourceValidMask;
        uint8_t M7850;
        uint8_t M7851;
        // HI_CALL_0F's first and second allocated performance instrument indices.
        // F_EA0E/F_EA9B accept Delay record allocation and Note Off only
        // when the caller's instrument index matches M784E.
        uint8_t M784E;
        uint8_t M784F;
        uint8_t ValidMask;
        // Runtime editor state, independent of the stored VCED voice image.
        uint8_t OperatorEnableMask;
    };

    // Export each allocator-selected voice to the native 93-byte VCED
    // representation before reading F_A100/F_A110 offsets $43/$4C.
    // GetRawData() is the 128-byte VMEM image and must not be passed directly
    // to the VCED-offset helper: those layouts are not byte-for-byte aligned.
    // Inactive slots require null voice pointers; output is published atomically.
    static bool BuildInstrumentParameterArraysFromVoices(
        const CTX81ZVoice *const voicesBySlot[SlotCount],
        const int8_t slotParts[SlotCount],
        uint8_t operatorValues[SlotCount],
        uint8_t operatorDepths[SlotCount])
    {
        if (voicesBySlot == 0 || slotParts == 0
            || operatorValues == 0 || operatorDepths == 0)
            return false;

        uint8_t vcedImages[SlotCount][CTX81ZVoice::VCEDSize];
        const uint8_t *vcedPointers[SlotCount] = {};
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if (slotParts[slot] < -1
                || slotParts[slot] >= static_cast<int8_t>(
                    CTX81ZPerformance::PartCount))
                return false;
            if (slotParts[slot] < 0)
            {
                if (voicesBySlot[slot] != 0) return false;
                continue;
            }
            if (voicesBySlot[slot] == 0
                || !voicesBySlot[slot]->ExportVCED(vcedImages[slot]))
                return false;
            vcedPointers[slot] = vcedImages[slot];
        }
        return CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArraysFromSlots(
            vcedPointers, slotParts, operatorValues, operatorDepths);
    }

    // Build the voice-derived arrays for the eight physical firmware slots.
    // Voices are indexed by PCED performance part, not by physical slot.
    // The expanded M00F6 map selects the owner of each slot. Unallocated
    // slots retain their previous table bytes because firmware preparation
    // routines only visit slots allocated to a part.
    //
    // performanceEditMode represents the firmware M7772 bit-2 condition;
    // it is explicit because the host's current runtime mode is not yet a
    // proven equivalent of that UI/firmware flag.
    static bool BuildPerformance(
        const CTX81ZPerformance &performance,
        const CTX81ZVoice *const voices[CTX81ZPerformance::PartCount],
        bool performanceEditMode,
        const TState *previous,
        TState *result,
        const int8_t *runtimeSlotParts = 0,
        const CTX81ZVoice *const slotVoices[SlotCount] = 0,
        const uint16_t *slotVoiceTargets = 0)
    {
        if (result == 0
            || (voices == 0 && (runtimeSlotParts == 0 || slotVoices == 0)))
            return false;

        TState staged;
        if (previous != 0)
            memcpy(&staged, previous, sizeof(staged));
        else
        {
            memset(&staged, 0, sizeof(staged));
            staged.OperatorEnableMask = 0x0F; // Firmware voice-load default.
        }

        CTX81ZPerformance::TPart parts[CTX81ZPerformance::PartCount];
        uint8_t maxNotes[CTX81ZPerformance::PartCount];
        int8_t slotParts[SlotCount];
        for (unsigned part = 0; part < CTX81ZPerformance::PartCount; ++part)
        {
            if (!performance.GetPart(part, &parts[part])) return false;
            maxNotes[part] = parts[part].MaxNotes;
        }
        if (runtimeSlotParts != 0)
        {
            // The live 32-channel engine uses a shared allocator. Its local
            // eight-slot ownership can therefore differ from the firmware's
            // static MaxNotes partition. Callers may supply the actual owner
            // of each local channel; -1 denotes an inactive channel.
            for (unsigned slot = 0; slot < SlotCount; ++slot)
            {
                if (runtimeSlotParts[slot] < -1
                    || runtimeSlotParts[slot] >= static_cast<int8_t>(
                        CTX81ZPerformance::PartCount))
                    return false;
                slotParts[slot] = runtimeSlotParts[slot];
            }
        }
        else if (!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(
                     maxNotes, slotParts))
            return false;

        uint8_t scaleIndices[OperatorCount * SlotCount] = {};
        uint8_t keyVelocity[OperatorCount * SlotCount] = {};
        uint8_t levelScaling[OperatorCount * SlotCount] = {};
        uint8_t outputLevel[OperatorCount * SlotCount] = {};
        uint8_t branchFlags[SlotCount] = {};
        uint8_t assignmentFlags[SlotCount] = {};
        uint8_t selectors[SlotCount] = {};
        uint8_t noteShifts[SlotCount] = {};
        uint8_t stagedMask = 0;
        staged.M781EOPZValidMask = 0;

        // HI_CALL_0F scans M00F6 by performance instrument index. M784E
        // and M784F therefore contain the first two enabled part indices,
        // not the first two physical OPZ channels currently sounding.
        uint8_t firstInstrument[2] = { 0xFF, 0xFF };
        unsigned allocatedCount = 0;
        for (unsigned instrument = 0; instrument < CTX81ZPerformance::PartCount; ++instrument)
        {
            if (maxNotes[instrument] == 0) continue;
            if (allocatedCount < 2)
                firstInstrument[allocatedCount] =
                    static_cast<uint8_t>(instrument);
            ++allocatedCount;
        }
        staged.M784E = firstInstrument[0];
        staged.M784F = firstInstrument[1];

        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            const int owner = slotParts[slot];
            selectors[slot] = owner < 0
                ? static_cast<uint8_t>(0xFF)
                : static_cast<uint8_t>(owner);
            staged.M793B[slot] = selectors[slot];

            uint8_t routing = 0;
            if (owner >= 0)
            {
                const unsigned lfoSelect = parts[owner].LFOSelect;
                if (lfoSelect >= 3)
                    routing = 3;
                else if (lfoSelect != 0)
                {
                    const uint8_t source = firstInstrument[lfoSelect - 1u];
                    if (source < CTX81ZPerformance::PartCount)
                        routing = static_cast<uint8_t>((source << 2) | lfoSelect);
                }
            }
            staged.M7846[slot] = routing;

            // F_9A1C resolves an unused slot to performance part zero when
            // constructing M7933, so its output-assignment flags persist.
            const unsigned flagPart = owner < 0 ? 0u
                : static_cast<unsigned>(owner);
            if (!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(
                    parts[flagPart].OutputAssign, &assignmentFlags[slot]))
                return false;
            staged.M7933[slot] = assignmentFlags[slot];

            if (owner < 0) continue;
            // A live allocator slot retains its selected VoiceNumber. Prefer
            // that exact voice image when supplied; otherwise preserve the
            // legacy per-performance-part lookup.
            const CTX81ZVoice *slotVoice = slotVoices != 0
                ? slotVoices[slot] : voices[owner];
            if (slotVoice == 0) return false;
            staged.M781EOPZRegister[slot] = CTX81ZDelayOPZRegister::NoRegister;
            staged.M781EOPZValue[slot] = 0;
            staged.M781EOPZSourceVoiceTarget[slot] = 0xFFFFu;
            staged.M781EOPZSourceInstrument[slot] = 0xFFu;
            staged.M781EOPZValidMask = static_cast<uint8_t>(
                staged.M781EOPZValidMask & ~(1u << slot));

            uint8_t m7913 = 0;
            if (!CTX81ZFirmwareOPZKey::BuildM7913Value(
                    *slotVoice, assignmentFlags[slot], &m7913))
                return false;
            branchFlags[slot] = m7913;
            staged.M7913[slot] = m7913;

            CTX81ZVoice::TGlobal global;
            if (!slotVoice->GetGlobalParameters(&global)) return false;
            noteShifts[slot] =
                CTX81ZDelayOperatorLevel::CalculateNoteShift(
                    global.Transpose, parts[owner].NoteShift,
                    performanceEditMode, false);
            staged.M791B[slot] = noteShifts[slot];
            staged.M780ESourceVoiceTarget[slot] = slotVoiceTargets != 0
                ? slotVoiceTargets[slot]
                : static_cast<uint16_t>(
                    static_cast<unsigned>(parts[owner].VoiceNumberMSB) * 128u
                    + parts[owner].VoiceNumber);
            staged.M780ESourceBreathPitchBias[slot] = global.BreathPitchBias;
            staged.M781ESourceBreathControllerAmplitude[slot] =
                global.BreathControllerAmplitude;
            if (!CTX81ZDelayM781E::CalculateFromBreathControllerAmplitude(
                    global.BreathControllerAmplitude,
                    &staged.M781EIncrement[slot]))
                return false;
            if (!CTX81ZDelayM780E::CalculateFromBreathPitchBias(
                    global.BreathPitchBias, &staged.M780EIncrement[slot]))
                return false;
            staged.M780ESourceValidMask = static_cast<uint8_t>(
                staged.M780ESourceValidMask | (1u << slot));

            for (unsigned op = 0; op < OperatorCount; ++op)
            {
                CTX81ZVoice::TOperator voiceOperator;
                if (!slotVoice->GetOperator(op, &voiceOperator))
                    return false;
                const unsigned index = op * SlotCount + slot;
                scaleIndices[index] = voiceOperator.EGBiasSensitivity;
                keyVelocity[index] = voiceOperator.KeyVelocitySensitivity;
                levelScaling[index] = voiceOperator.LevelScaling;
                outputLevel[index] = voiceOperator.OutputLevel;
            }
            stagedMask = static_cast<uint8_t>(stagedMask | (1u << slot));
        }

        // F_9B02's LFO branch resolves the source voice from M7846 bits
        // 2..4, then writes one OPZ register per routed physical slot.
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if ((stagedMask & (1u << slot)) == 0) continue;
            const uint8_t routing = staged.M7846[slot];
            const uint8_t selector = routing & 0x03u;
            if (selector != 1u && selector != 2u) continue;
            const unsigned sourceInstrument = routing >> 2;
            if (sourceInstrument >= CTX81ZPerformance::PartCount || voices == 0
                || voices[sourceInstrument] == 0)
                return false;
            const uint8_t *sourceData =
                voices[sourceInstrument]->GetRawData();
            if (sourceData == 0) return false;
            CTX81ZDelayOPZRegister::TResult write;
            if (!CTX81ZDelayOPZRegister::Calculate(
                    routing, sourceData[0x36], sourceData[0x3B], &write))
                return false;
            staged.M781EOPZRegister[slot] = write.Register;
            staged.M781EOPZValue[slot] = write.Value;
            staged.M781EOPZSourceVoiceTarget[slot] =
                static_cast<uint16_t>(
                    static_cast<unsigned>(parts[sourceInstrument].VoiceNumberMSB)
                    * 128u + parts[sourceInstrument].VoiceNumber);
            staged.M781EOPZSourceInstrument[slot] =
                static_cast<uint8_t>(sourceInstrument);
            staged.M781EOPZValidMask = static_cast<uint8_t>(
                staged.M781EOPZValidMask | (1u << slot));
        }

        uint8_t scaleTable[OperatorCount * SlotCount];
        uint8_t keyVelocityTerms[CTX81ZDelayOperatorLevel::M78D3TableSize];
        if (!CTX81ZDelayOperatorLevel::BuildVoiceScaleTable(
                scaleIndices, scaleTable, sizeof(scaleTable))
            || !CTX81ZDelayOperatorLevel::BuildM78D3Terms(
                keyVelocity, keyVelocityTerms, sizeof(keyVelocityTerms)))
            return false;

        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if ((stagedMask & (1u << slot)) == 0) continue;
            for (unsigned op = 0; op < OperatorCount; ++op)
            {
                const unsigned index = op * SlotCount + slot;
                staged.M7853[index] = scaleTable[index];
                staged.M78D3[index] = keyVelocityTerms[index];
                staged.M78D3[index + OperatorCount * SlotCount] =
                    keyVelocityTerms[index + OperatorCount * SlotCount];

                uint8_t coefficient = 0;
                uint8_t mappedLevel = 0;
                uint8_t base = 0;
                uint8_t curve[CTX81ZDelayOperatorLevel::NoteAdjustmentCount];
                if (!CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                        levelScaling[index], &coefficient)
                    || !CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(
                        outputLevel[index], &mappedLevel)
                    || !CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
                        op, branchFlags[slot] & 0x07u, mappedLevel,
                        performanceEditMode, assignmentFlags[slot] != 0,
                        false, &base)
                    || !CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
                        coefficient, base, curve, sizeof(curve)))
                    return false;

                const unsigned destination = slot * 0x74u
                    + op * CTX81ZDelayOperatorLevel::NoteAdjustmentCount;
                memcpy(staged.M7943 + destination, curve, sizeof(curve));
            }
        }

        staged.M7850 = 0xFF;
        staged.M7851 = 0xFF;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            const unsigned selector = staged.M7846[slot] & 0x03u;
            if (selector == 1u && staged.M7850 == 0xFF)
                staged.M7850 = static_cast<uint8_t>(slot);
            else if (selector == 2u && staged.M7851 == 0xFF)
                staged.M7851 = static_cast<uint8_t>(slot);
        }

        staged.ValidMask = stagedMask;
        staged.M780ESourceValidMask = stagedMask;
        memcpy(result, &staged, sizeof(staged));
        return true;
    }

    struct TFinalLFOOverrides
    {
        // Bit 0 is OPZ register $18 (LFO1); bit 1 is register $16 (LFO2).
        uint8_t ValidMask;
        uint8_t LFO1Register18;
        uint8_t LFO2Register16;
        uint8_t LFO1LastSlot;
        uint8_t LFO2LastSlot;
    };

    // HI_CALL_0F's non-performance branch replaces the initially derived
    // LFO routing with M7846[0..7] = 1, M7850 = 0 and M7851 = $FF.
    // Consequently every allocated single-mode slot runs F_9B02 against
    // physical slot zero and writes the shared LFO1 register ($18). The
    // final write is therefore the same source-derived byte at the highest
    // allocated physical slot. This is deliberately separate from the
    // performance-mode M7846/M7850/M7851 construction.
    static bool BuildSingleModeLFOOverrides(
        const uint8_t maxNotes[CTX81ZPerformance::PartCount],
        const CTX81ZVoice *const voices[CTX81ZPerformance::PartCount],
        TFinalLFOOverrides *result)
    {
        if (maxNotes == 0 || voices == 0 || result == 0)
            return false;

        int8_t slotParts[SlotCount];
        if (!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(
                maxNotes, slotParts))
            return false;

        unsigned allocated = 0;
        for (unsigned slot = 0; slot < SlotCount; ++slot)
            if (slotParts[slot] >= 0) ++allocated;
        if (allocated == 0 || slotParts[0] != 0 || voices[0] == 0)
            return false;

        const uint8_t *sourceData = voices[0]->GetRawData();
        if (sourceData == 0) return false;
        CTX81ZDelayOPZRegister::TResult write;
        if (!CTX81ZDelayOPZRegister::Calculate(
                1u, sourceData[0x36], sourceData[0x3B], &write)
            || write.Register != 0x18u)
            return false;

        TFinalLFOOverrides staged = {
            0x01u, write.Value, 0u,
            static_cast<uint8_t>(allocated - 1u), 0xFFu
        };
        *result = staged;
        return true;
    }

    // F_9B02 visits active physical slots in ascending order. If several
    // slots target the same global LFO register, each later write replaces
    // the previous value. Resolve the final register state without I/O.
    static bool ResolveFinalLFOOverrides(
        const TState &snapshot, TFinalLFOOverrides *result)
    {
        if (result == 0) return false;
        TFinalLFOOverrides staged = { 0, 0, 0, 0xFFu, 0xFFu };
        for (unsigned slot = 0; slot < SlotCount; ++slot)
        {
            if ((snapshot.M781EOPZValidMask & (1u << slot)) == 0)
                continue;
            const uint8_t address = snapshot.M781EOPZRegister[slot];
            if (address == 0x18u)
            {
                staged.LFO1Register18 = snapshot.M781EOPZValue[slot];
                staged.ValidMask = static_cast<uint8_t>(
                    staged.ValidMask | 0x01u);
                staged.LFO1LastSlot = static_cast<uint8_t>(slot);
            }
            else if (address == 0x16u)
            {
                staged.LFO2Register16 = snapshot.M781EOPZValue[slot];
                staged.ValidMask = static_cast<uint8_t>(
                    staged.ValidMask | 0x02u);
                staged.LFO2LastSlot = static_cast<uint8_t>(slot);
            }
            else
                return false;
        }
        *result = staged;
        return true;
    }

    // Decode the firmware's OP_ENABLE state from SysEx parameter $5D.
    // The firmware shifts SYSEX_B4 LSB-first into OP_ENABLE[3..0], so the
    // resulting logical operator mask is the reversed low nibble.
    // Bit N in the result corresponds to OP_ENABLE[N] bit zero.
    static uint8_t DecodeOperatorEnableMask(uint8_t sysexB4)
    {
        uint8_t mask = 0;
        for (unsigned operatorNumber = 0; operatorNumber < OperatorCount;
             ++operatorNumber)
        {
            const unsigned sourceBit = OperatorCount - 1u - operatorNumber;
            if ((sysexB4 & (1u << sourceBit)) != 0)
                mask = static_cast<uint8_t>(mask | (1u << operatorNumber));
        }
        return mask;
    }

    struct TNoteResult
    {
        uint8_t M78A3[OperatorCount];
        uint8_t OutputAddress[OperatorCount];
        uint8_t OutputValue[OperatorCount];
        uint8_t NoteAdjustmentIndex[OperatorCount];
        uint8_t OperatorEnabled[OperatorCount];
    };

    // F_A155 emits values in firmware loop-operator order (M0085), whose
    // register groups are ordered 0,1,2,3. CTX81ZOPZDriver accepts logical
    // voice-operator order and writes those groups at offsets 24,16,8,0.
    // D_OPERATOR_MAP bridges the two orderings.
    static bool BuildLogicalOperatorLevels(
        const TNoteResult &noteResult, uint8_t levels[OperatorCount])
    {
        static const uint8_t OperatorMap[OperatorCount] = { 3, 1, 2, 0 };
        if (levels == 0) return false;

        const unsigned firmwareSlot =
            static_cast<unsigned>(noteResult.OutputAddress[0]) - 0x60u;
        if (firmwareSlot >= SlotCount) return false;

        uint8_t staged[OperatorCount];
        for (unsigned loopOperator = 0;
             loopOperator < OperatorCount; ++loopOperator)
        {
            const unsigned expectedAddress = 0x60u
                + loopOperator * SlotCount + firmwareSlot;
            if (noteResult.OutputAddress[loopOperator] != expectedAddress
                || noteResult.OutputValue[loopOperator] > 127u)
                return false;
            staged[OperatorMap[loopOperator]] =
                noteResult.OutputValue[loopOperator];
        }
        memcpy(levels, staged, sizeof(staged));
        return true;
    }

    // Engine snapshots carry the current transient OP_ENABLE state. This
    // overload prevents callers from silently substituting an algorithm- or
    // voice-derived value when calculating the firmware's F_A155 levels.
    static bool CalculateNoteSlot(const TState &snapshot, unsigned firmwareSlot,
                                  unsigned pitchNote, unsigned feedbackLevel,
                                  const uint8_t *dynamicTable,
                                  TNoteResult *result)
    {
        return CalculateNoteSlot(snapshot, firmwareSlot, pitchNote,
            feedbackLevel, snapshot.OperatorEnableMask, dynamicTable, result);
    }

    // Bridge one firmware record-bank EchoStart event into F_A155 inputs.
    // TEvent::Level is the record's current $04 feedback level copied to
    // M00F1/M00F0 before NOTE_START; TEvent::Note is the generated pitch.
    // Stop events do not create a voice and are rejected here.
    static bool CalculateEchoNoteSlot(
        const TState &snapshot, unsigned firmwareSlot,
        const CTX81ZDelayRecordBank::TEvent &echoEvent,
        const uint8_t *dynamicTable, TNoteResult *result)
    {
        if (echoEvent.Type != CTX81ZDelayRecordBank::EchoStart)
            return false;
        return CalculateNoteSlot(snapshot, firmwareSlot, echoEvent.Note,
            echoEvent.Level, dynamicTable, result);
    }

    // Complete the firmware EchoStart -> OPZ logical-operator conversion.
    // Both outputs are staged so a rejected event or malformed table cannot
    // leave the caller with a partially updated set of operator levels.
    static bool CalculateEchoOperatorLevels(
        const TState &snapshot, unsigned firmwareSlot,
        const CTX81ZDelayRecordBank::TEvent &echoEvent,
        const uint8_t *dynamicTable, uint8_t levels[OperatorCount],
        TNoteResult *noteResult = 0)
    {
        if (levels == 0) return false;
        TNoteResult stagedResult;
        uint8_t stagedLevels[OperatorCount];
        if (!CalculateEchoNoteSlot(snapshot, firmwareSlot, echoEvent,
                dynamicTable, &stagedResult)
            || !BuildLogicalOperatorLevels(stagedResult, stagedLevels))
            return false;
        memcpy(levels, stagedLevels, sizeof(stagedLevels));
        if (noteResult != 0)
            memcpy(noteResult, &stagedResult, sizeof(stagedResult));
        return true;
    }

    // Exact F_A354 selection performed before F_A155. slotControl is
    // M7846[0..7]; lfo1SourceSlot/lfo2SourceSlot are M7850/M7851.
    // A source with its sign bit set is unavailable and falls back to the
    // original input slot. A nonnegative source must be a physical slot 0..7.
    static bool ResolveF_A354Slot(unsigned inputSlot,
                                  const uint8_t *slotControl,
                                  uint8_t lfo1SourceSlot,
                                  uint8_t lfo2SourceSlot,
                                  uint8_t *resolvedSlot)
    {
        if (inputSlot >= SlotCount || slotControl == 0
            || resolvedSlot == 0)
            return false;
        const unsigned selector = slotControl[inputSlot] & 0x03u;
        uint8_t selected = static_cast<uint8_t>(inputSlot);
        if (selector == 1u)
        {
            if (lfo1SourceSlot < 0x80u)
            {
                if (lfo1SourceSlot >= SlotCount) return false;
                selected = lfo1SourceSlot;
            }
        }
        else if (selector == 2u)
        {
            if (lfo2SourceSlot < 0x80u)
            {
                if (lfo2SourceSlot >= SlotCount) return false;
                selected = lfo2SourceSlot;
            }
        }
        *resolvedSlot = selected;
        return true;
    }

    // F_A354 resolves the incoming physical slot through M7846/M7850/
    // M7851 before it reads M780E[resolvedSlot]. Return that exact 16-bit
    // increment and optionally expose the selected slot for diagnostics.
    static bool ResolveM780EIncrement(const TState &snapshot,
                                      unsigned inputSlot,
                                      uint16_t *increment,
                                      uint8_t *resolvedSlot = 0)
    {
        if (increment == 0) return false;
        uint8_t selected = 0;
        if (!ResolveF_A354Slot(inputSlot, snapshot.M7846,
                               snapshot.M7850, snapshot.M7851, &selected)
            || (snapshot.M780ESourceValidMask & (1u << selected)) == 0)
            return false;
        const uint16_t staged = snapshot.M780EIncrement[selected];
        *increment = staged;
        if (resolvedSlot != 0) *resolvedSlot = selected;
        return true;
    }

    // Exact F_A354 note-start decision. After resolving the selected
    // source slot, firmware preserves M7796/M77A6 only when M780E is $1300;
    // every other value clears both 16-bit accumulators for that slot.
    static bool ResolveM780EForNote(const TState &snapshot,
                                    unsigned inputSlot,
                                    uint16_t *increment,
                                    bool *resetAccumulators,
                                    uint8_t *resolvedSlot = 0)
    {
        if (increment == 0 || resetAccumulators == 0) return false;
        uint16_t selectedIncrement = 0;
        uint8_t selected = 0;
        if (!ResolveM780EIncrement(snapshot, inputSlot,
                                   &selectedIncrement, &selected))
            return false;
        *increment = selectedIncrement;
        *resetAccumulators = selectedIncrement != 0x1300u;
        if (resolvedSlot != 0) *resolvedSlot = selected;
        return true;
    }

    // F_A155's note-specific arithmetic for one firmware slot.
    // firmwareSlot is M0084 after F_A354 has resolved the incoming slot
    // through M7846/M7850/M7851. It is not necessarily the original
    // M0053>>1 slot; the caller must supply the resolved value explicitly.
    // operatorEnableMask is deliberately explicit: its bits represent the
    // low-bit enable state of OP_ENABLE[0..3]. The host's current algorithm /
    // operator-enable state has not yet been proven equivalent.
    //
    // The loop operator order is M0085=0..3. Firmware remaps that order
    // through D_OPERATOR_MAP={3,1,2,0} for OP_ENABLE and the M7943 curve,
    // while M78D3, M78A3 and M7873 use the unremapped loop index.
    // Output addresses are 0x60 + (loopOperator * 8 + firmwareSlot).
    static bool CalculateNoteSlot(const TState &snapshot, unsigned firmwareSlot,
                                  unsigned pitchNote, unsigned feedbackLevel,
                                  uint8_t operatorEnableMask,
                                  const uint8_t *dynamicTable,
                                  TNoteResult *result)
    {
        static const uint8_t OperatorMap[OperatorCount] = { 3, 1, 2, 0 };
        if (firmwareSlot >= SlotCount || pitchNote > 127
            || feedbackLevel > 255 || dynamicTable == 0 || result == 0
            || (snapshot.ValidMask & (1u << firmwareSlot)) == 0)
            return false;

        // F_83C0 copies M00F1 to M00F0, then passes NOTE_NUMBER-$0D
        // separately to F_A155. The pitch selects the M7943 curve entry;
        // M00F0 multiplies the M78D3 coefficient. It is not a MIDI velocity
        // and must not be replaced by D_VELOCITY_MAP[pitchNote].
        const uint8_t noteArgument =
            static_cast<uint8_t>(pitchNote - 0x0Du);

        TNoteResult staged;
        for (unsigned loopOperator = 0; loopOperator < OperatorCount;
             ++loopOperator)
        {
            const unsigned mappedOperator = OperatorMap[loopOperator];
            const unsigned voiceIndex = loopOperator * SlotCount + firmwareSlot;
            const unsigned curveOffset = firmwareSlot * 0x74u
                + mappedOperator * CTX81ZDelayOperatorLevel::NoteAdjustmentCount;
            const bool enabled =
                (operatorEnableMask & (1u << mappedOperator)) != 0;

            uint8_t noteIndex = 0;
            if (!CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndexFromBytes(
                    snapshot.M791B[firmwareSlot], noteArgument, &noteIndex))
                return false;
            if (noteIndex >= CTX81ZDelayOperatorLevel::NoteAdjustmentCount)
                return false;

            uint8_t base = 0xFF;
            if (enabled
                && !CTX81ZDelayOperatorLevel::CalculateBase(
                    static_cast<uint8_t>(feedbackLevel),
                    snapshot.M78D3[voiceIndex + OperatorCount * SlotCount],
                    snapshot.M78D3[voiceIndex],
                    snapshot.M7943[curveOffset + noteIndex],
                    &base))
                return false;

            unsigned finalLevel = base;
            if (base != 0xFF)
            {
                finalLevel += dynamicTable[voiceIndex];
                if (finalLevel > 0xFFu) finalLevel = 0xFFu;
            }

            staged.M78A3[loopOperator] = base;
            staged.OutputAddress[loopOperator] =
                static_cast<uint8_t>(0x60u + voiceIndex);
            staged.OutputValue[loopOperator] =
                static_cast<uint8_t>(finalLevel >> 1);
            staged.NoteAdjustmentIndex[loopOperator] = noteIndex;
            staged.OperatorEnabled[loopOperator] = enabled ? 1u : 0u;
        }
        memcpy(result, &staged, sizeof(staged));
        return true;
    }

};

#endif // _tx81zdelayvoicesnapshot_h

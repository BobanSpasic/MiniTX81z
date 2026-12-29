#include "../src/tx81zfirmwareopzkey.h"
#include "../src/tx81zperformance.h"
#include <assert.h>
#include <stdint.h>

static void CheckValidAllocations(unsigned part, unsigned remaining,
                                  uint8_t notes[8])
{
    if (part == 8)
    {
        int8_t actual[8];
        assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(notes, actual));
        unsigned slot = 0;
        for (unsigned owner = 0; owner < 8; ++owner)
            for (unsigned n = 0; n < notes[owner]; ++n)
                assert(actual[slot++] == static_cast<int8_t>(owner));
        while (slot < 8) assert(actual[slot++] == -1);
        return;
    }
    for (unsigned count = 0; count <= remaining; ++count)
    {
        notes[part] = static_cast<uint8_t>(count);
        CheckValidAllocations(part + 1, remaining - count, notes);
    }
}

static void CheckOverflowAllocations(unsigned part, unsigned remaining,
                                     uint8_t notes[8])
{
    if (part == 8)
    {
        if (remaining != 0) return;
        int8_t actual[8];
        for (unsigned slot = 0; slot < 8; ++slot) actual[slot] = 0x5a;
        assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(notes, actual));
        for (unsigned slot = 0; slot < 8; ++slot) assert(actual[slot] == 0x5a);
        return;
    }
    const unsigned maximum = remaining < 8 ? remaining : 8;
    for (unsigned count = 0; count <= maximum; ++count)
    {
        notes[part] = static_cast<uint8_t>(count);
        CheckOverflowAllocations(part + 1, remaining - count, notes);
    }
}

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

    // Exhaust every eight-part allocation whose total fits the eight
    // physical OPZ slots, then every per-part-valid allocation totaling nine.
    // This checks ordering, unallocated tails, cumulative rejection, and
    // failure atomicity over the complete small allocation state space.
    uint8_t exhaustiveNotes[8] = {0};
    CheckValidAllocations(0, 8, exhaustiveNotes);
    CheckOverflowAllocations(0, 9, exhaustiveNotes);

    // HI_CALL_0F slot map: repeat each part index MaxNotes times.
    uint8_t maxNotes[8] = {2, 0, 3, 0, 3, 0, 0, 0};
    int8_t slotParts[8];
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(
        maxNotes, slotParts));
    const int8_t expectedParts[8] = {0, 0, 2, 2, 2, 4, 4, 4};
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(slotParts[slot] == expectedParts[slot]);

    uint8_t outputAssign[8] = {0, 1, 2, 3, 3, 2, 1, 0};
    uint8_t slotFlags[8] = {0};
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        maxNotes, outputAssign, slotFlags));
    const uint8_t expectedFlags[8] = {0, 0, 4, 4, 4, 7, 7, 7};
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(slotFlags[slot] == expectedFlags[slot]);

    // Build the per-slot M7913 refresh from the owning part's voice.
    CTX81ZVoice voices[8];
    const CTX81ZVoice *voicePointers[8];
    uint8_t partVCED[CTX81ZVoice::VCEDSize] = {0};
    for (unsigned i = 77; i <= 86; ++i) partVCED[i] = ' ';
    for (unsigned part = 0; part < 8; ++part)
    {
        partVCED[52] = static_cast<uint8_t>(part);
        partVCED[53] = static_cast<uint8_t>(7 - part);
        assert(voices[part].LoadVCED(partVCED));
        voicePointers[part] = &voices[part];
    }
    uint8_t registerValues[8] = {0};
    uint8_t validMask = 0;
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, outputAssign, voicePointers, registerValues, &validMask));
    assert(validMask == 0xff);
    for (unsigned slot = 0; slot < 8; ++slot)
    {
        const unsigned part = static_cast<unsigned>(expectedParts[slot]);
        const uint8_t expected = static_cast<uint8_t>(
            (((7 - part) << 3) | part)
            | ((expectedFlags[slot] & 0x04) ? 0x80 : 0));
        assert(registerValues[slot] == expected);
    }

    // Typed overload reads MaxNotes and OutputAssign from PCED parts.
    CTX81ZPerformance performance;
    for (unsigned part = 0; part < 8; ++part)
    {
        CTX81ZPerformance::TPart entry;
        assert(performance.GetPart(part, &entry));
        entry.MaxNotes = maxNotes[part];
        entry.OutputAssign = outputAssign[part];
        assert(performance.SetPart(part, &entry));
    }
    uint8_t typedRegisterValues[8] = {0};
    uint8_t typedValidMask = 0;
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        performance, voicePointers, typedRegisterValues, &typedValidMask));
    assert(typedValidMask == validMask);
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(typedRegisterValues[slot] == registerValues[slot]);

    // Unallocated OPZ slots fall back to part zero for M7933 flags, but
    // are not refreshed by F_9A41 and therefore remain absent in the mask.
    uint8_t sparseNotes[8] = {2, 0, 0, 0, 0, 0, 0, 0};
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(
        sparseNotes, slotParts));
    assert(slotParts[0] == 0 && slotParts[1] == 0);
    for (unsigned slot = 2; slot < 8; ++slot) assert(slotParts[slot] == -1);
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        sparseNotes, outputAssign, slotFlags));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(slotFlags[slot] == 0);
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        sparseNotes, outputAssign, voicePointers, registerValues, &validMask));
    assert(validMask == 0x03);

    // Single-mode M7933 initialization is distinct from performance
    // Output Assign. The special two-instrument editor uses 2/4 halves.
    uint8_t singleFlags[8] = {0};
    assert(CTX81ZFirmwareOPZKey::BuildSingleModeSlotFlags(false, singleFlags));
    for (unsigned slot = 0; slot < 8; ++slot) assert(singleFlags[slot] == 7);
    assert(CTX81ZFirmwareOPZKey::BuildSingleModeSlotFlags(true, singleFlags));
    for (unsigned slot = 0; slot < 4; ++slot) assert(singleFlags[slot] == 2);
    for (unsigned slot = 4; slot < 8; ++slot) assert(singleFlags[slot] == 4);
    assert(!CTX81ZFirmwareOPZKey::BuildSingleModeSlotFlags(true, 0));

    uint8_t singleNotes[8] = {4, 4, 0, 0, 0, 0, 0, 0};
    assert(CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        singleNotes, voicePointers, true, registerValues, &validMask));
    assert(validMask == 0xff);
    for (unsigned slot = 0; slot < 8; ++slot)
    {
        const unsigned part = slot < 4 ? 0 : 1;
        const uint8_t base = static_cast<uint8_t>(((7 - part) << 3) | part);
        const uint8_t expected = static_cast<uint8_t>(
            base | ((slot < 4) ? 0x00 : 0x80));
        assert(registerValues[slot] == expected);
    }
    assert(CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        singleNotes, voicePointers, false, registerValues, &validMask));
    assert(validMask == 0xff);
    for (unsigned slot = 0; slot < 8; ++slot)
        assert((registerValues[slot] & 0x80) != 0);

    // Invalid over-budget allocation and missing assigned voice are rejected
    // without partially modifying caller output buffers.
    uint8_t overBudget[8] = {5, 4, 0, 0, 0, 0, 0, 0};
    for (unsigned slot = 0; slot < 8; ++slot) slotParts[slot] = 7;
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(
        overBudget, slotParts));
    for (unsigned slot = 0; slot < 8; ++slot) assert(slotParts[slot] == 7);
    uint8_t invalidAssign[8] = {0, 0, 0, 0, 4, 0, 0, 0};
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        maxNotes, invalidAssign, slotFlags));
    const CTX81ZVoice *missingVoicePointers[8];
    for (unsigned part = 0; part < 8; ++part)
        missingVoicePointers[part] = voicePointers[part];
    missingVoicePointers[2] = 0;
    for (unsigned slot = 0; slot < 8; ++slot) registerValues[slot] = 0xaa;
    validMask = 0x55;
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, outputAssign, missingVoicePointers, registerValues, &validMask));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == 0xaa);
    assert(validMask == 0x55);
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, 0, voicePointers, registerValues, &validMask));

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
    // Rejected scalar key/register requests preserve the complete caller output.
    write.Address = 0xa5;
    write.Value = 0x5a;
    assert(!CTX81ZFirmwareOPZKey::BuildKeyOn(8, 0x12, &write));
    assert(write.Address == 0xa5 && write.Value == 0x5a);
    assert(!CTX81ZFirmwareOPZKey::BuildKeyOff(8, 0x12, &write));
    assert(write.Address == 0xa5 && write.Value == 0x5a);

    flags = 0xa5;
    assert(!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(4, &flags));
    assert(flags == 0xa5);

    value = 0x5a;
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(8, 0, 0, &value));
    assert(value == 0x5a);
    assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(0, 8, 0, &value));
    assert(value == 0x5a);

    // All slot-register builders stage results before publishing them.
    // Invalid allocation and missing-voice failures preserve every output.
    for (unsigned slot = 0; slot < 8; ++slot) {
        registerValues[slot] = static_cast<uint8_t>(0xc0 + slot);
        slotFlags[slot] = static_cast<uint8_t>(0xd0 + slot);
    }
    validMask = 0x69;
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        overBudget, outputAssign, slotFlags));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(slotFlags[slot] == static_cast<uint8_t>(0xd0 + slot));

    assert(!CTX81ZFirmwareOPZKey::BuildSlotRegisterData(
        overBudget, voicePointers, slotFlags, registerValues, &validMask));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == static_cast<uint8_t>(0xc0 + slot));
    assert(validMask == 0x69);

    assert(!CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        overBudget, voicePointers, true, registerValues, &validMask));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == static_cast<uint8_t>(0xc0 + slot));
    assert(validMask == 0x69);

    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, invalidAssign, voicePointers, registerValues, &validMask));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == static_cast<uint8_t>(0xc0 + slot));
    assert(validMask == 0x69);

    // Null-argument matrix: every output-producing builder rejects
    // missing required inputs without changing any other caller outputs.
    for (unsigned slot = 0; slot < 8; ++slot) {
        registerValues[slot] = static_cast<uint8_t>(0x30 + slot);
        slotFlags[slot] = static_cast<uint8_t>(0x40 + slot);
    }
    validMask = 0x96;
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(0, slotParts));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(maxNotes, 0));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        0, outputAssign, slotFlags));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        maxNotes, 0, slotFlags));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotFlags(
        maxNotes, outputAssign, 0));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(slotFlags[slot] == static_cast<uint8_t>(0x40 + slot));

    assert(!CTX81ZFirmwareOPZKey::BuildSlotRegisterData(
        0, voicePointers, slotFlags, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSlotRegisterData(
        maxNotes, 0, slotFlags, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSlotRegisterData(
        maxNotes, voicePointers, 0, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSlotRegisterData(
        maxNotes, voicePointers, slotFlags, 0, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSlotRegisterData(
        maxNotes, voicePointers, slotFlags, registerValues, 0));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == static_cast<uint8_t>(0x30 + slot));
    assert(validMask == 0x96);

    assert(!CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        0, voicePointers, true, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        singleNotes, 0, true, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        singleNotes, voicePointers, true, 0, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        singleNotes, voicePointers, true, registerValues, 0));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == static_cast<uint8_t>(0x30 + slot));
    assert(validMask == 0x96);

    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        0, outputAssign, voicePointers, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, 0, voicePointers, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, outputAssign, 0, registerValues, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, outputAssign, voicePointers, 0, &validMask));
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        maxNotes, outputAssign, voicePointers, registerValues, 0));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == static_cast<uint8_t>(0x30 + slot));
    assert(validMask == 0x96);

    // An empty performance allocation is valid: it produces no refresh
    // entries and must not require voice pointers for unallocated parts.
    uint8_t noNotes[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    const CTX81ZVoice *noVoices[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (unsigned slot = 0; slot < 8; ++slot)
        registerValues[slot] = 0xee;
    validMask = 0xff;
    assert(CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData(
        noNotes, outputAssign, noVoices, registerValues, &validMask));
    assert(validMask == 0);
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == 0);

    // A per-part allocation larger than the physical slot budget is
    // rejected transactionally, independently of cumulative overflow.
    uint8_t singlePartOverBudget[8] = {9, 0, 0, 0, 0, 0, 0, 0};
    for (unsigned slot = 0; slot < 8; ++slot) slotParts[slot] = 6;
    assert(!CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap(
        singlePartOverBudget, slotParts));
    for (unsigned slot = 0; slot < 8; ++slot) assert(slotParts[slot] == 6);

    // Single-mode sparse allocation must require voice data only for
    // instruments that own slots. An unused editor instrument may be absent.
    uint8_t oneInstrumentNotes[8] = {4, 0, 0, 0, 0, 0, 0, 0};
    const CTX81ZVoice *oneInstrumentVoices[8] =
        {&voices[0], 0, 0, 0, 0, 0, 0, 0};
    for (unsigned slot = 0; slot < 8; ++slot) registerValues[slot] = 0xcc;
    validMask = 0x5a;
    assert(CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        oneInstrumentNotes, oneInstrumentVoices, true,
        registerValues, &validMask));
    assert(validMask == 0x0f);
    const uint8_t oneInstrumentExpected =
        static_cast<uint8_t>(((7u << 3) | 0u) & 0x7f);
    for (unsigned slot = 0; slot < 4; ++slot)
        assert(registerValues[slot] == oneInstrumentExpected);
    for (unsigned slot = 4; slot < 8; ++slot)
        assert(registerValues[slot] == 0);

    // No allocated single-mode slots is a valid no-op refresh, and does
    // not require any voice pointers even in the two-instrument editor.
    for (unsigned slot = 0; slot < 8; ++slot) registerValues[slot] = 0xdd;
    validMask = 0xa5;
    assert(CTX81ZFirmwareOPZKey::BuildSingleModeSlotRegisterData(
        noNotes, noVoices, true, registerValues, &validMask));
    assert(validMask == 0);
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(registerValues[slot] == 0);

    // Exhaust the complete byte domain for key-state writes. Regardless
    // of cached register contents, only bit 6 may change for every slot.
    for (unsigned slot = 0; slot < CTX81ZFirmwareOPZKey::SlotCount; ++slot)
    {
        for (unsigned raw = 0; raw <= 0xff; ++raw)
        {
            const uint8_t original = static_cast<uint8_t>(raw);
            assert(CTX81ZFirmwareOPZKey::BuildKeyOn(slot, original, &write));
            assert(write.Address == 0x20 + slot);
            assert(write.Value == static_cast<uint8_t>(original | 0x40));
            assert(CTX81ZFirmwareOPZKey::BuildKeyOff(slot, original, &write));
            assert(write.Address == 0x20 + slot);
            assert(write.Value == static_cast<uint8_t>(original & 0xbf));
        }
    }

    // Invalid scalar domains are rejected across their full byte ranges,
    // preserving the caller's output sentinel on every failure.
    for (unsigned invalid = 4; invalid <= 0xff; ++invalid)
    {
        flags = 0xa5;
        assert(!CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(
            static_cast<uint8_t>(invalid), &flags));
        assert(flags == 0xa5);
    }
    for (unsigned invalid = 8; invalid <= 0xff; ++invalid)
    {
        value = 0x5a;
        assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(
            static_cast<uint8_t>(invalid), 0, 0, &value));
        assert(value == 0x5a);
        assert(!CTX81ZFirmwareOPZKey::BuildM7913Value(
            0, static_cast<uint8_t>(invalid), 0, &value));
        assert(value == 0x5a);
    }

    return 0;
}

#include "../src/tx81zdelayvoicesnapshot.h"
#include "../src/tx81zdelayaccumulator.h"
#include <assert.h>
#include <string.h>


static void TestDelayInstrumentParametersUseExportedVCEDPerSlot()
{
    uint8_t raw[8][CTX81ZVoice::DataSize] = {};
    CTX81ZVoice voices[8];
    const CTX81ZVoice *voicePointers[8] = {};
    int8_t slotParts[8] = { 2, 2, -1, 1, -1, 7, -1, -1 };
    for (unsigned slot = 0; slot < 8; ++slot)
    {
        if (slotParts[slot] < 0) continue;
        // VMEM bytes $32/$38 are exported as VCED bytes $43/$4C.
        // Distinct values ensure each allocator slot uses its own voice image.
        raw[slot][50] = static_cast<uint8_t>(20u + slot * 3u);
        raw[slot][56] = static_cast<uint8_t>(10u + slot * 4u);
        voices[slot] = CTX81ZVoice(raw[slot]);
        voicePointers[slot] = &voices[slot];
    }

    uint8_t values[8];
    uint8_t depths[8];
    memset(values, 0xA5, sizeof(values));
    memset(depths, 0x5A, sizeof(depths));
    assert(CTX81ZDelayVoiceSnapshot::BuildInstrumentParameterArraysFromVoices(
        voicePointers, slotParts, values, depths));

    for (unsigned slot = 0; slot < 8; ++slot)
    {
        if (slotParts[slot] < 0)
        {
            assert(values[slot] == 0 && depths[slot] == 0);
            continue;
        }
        uint8_t expectedValue = 0;
        uint8_t expectedDepth = 0;
        assert(CTX81ZDelayOperatorLevel::ScaleVcedParameter(
            static_cast<uint8_t>(20u + slot * 3u), &expectedValue));
        assert(CTX81ZDelayOperatorLevel::ScaleVcedParameter(
            static_cast<uint8_t>(10u + slot * 4u), &expectedDepth));
        assert(values[slot] == expectedValue);
        assert(depths[slot] == expectedDepth);
    }
    assert(values[0] != values[1]);
    assert(depths[0] != depths[1]);

    // A missing active voice or stale voice pointer on an inactive slot is
    // rejected without publishing any partially built arrays.
    const uint8_t beforeValues[8] = {
        values[0], values[1], values[2], values[3],
        values[4], values[5], values[6], values[7]
    };
    const uint8_t beforeDepths[8] = {
        depths[0], depths[1], depths[2], depths[3],
        depths[4], depths[5], depths[6], depths[7]
    };
    const CTX81ZVoice *saved = voicePointers[3];
    voicePointers[3] = 0;
    assert(!CTX81ZDelayVoiceSnapshot::BuildInstrumentParameterArraysFromVoices(
        voicePointers, slotParts, values, depths));
    assert(memcmp(values, beforeValues, sizeof(values)) == 0);
    assert(memcmp(depths, beforeDepths, sizeof(depths)) == 0);
    voicePointers[3] = saved;
    voicePointers[2] = &voices[2];
    assert(!CTX81ZDelayVoiceSnapshot::BuildInstrumentParameterArraysFromVoices(
        voicePointers, slotParts, values, depths));
    assert(memcmp(values, beforeValues, sizeof(values)) == 0);
    assert(memcmp(depths, beforeDepths, sizeof(depths)) == 0);
}

static void TestFirmwareLoopOrderMapsToLogicalOperatorLevels()
{
    CTX81ZDelayVoiceSnapshot::TNoteResult result = {};
    // Firmware loop order writes $60+slot, $68+slot, $70+slot, $78+slot.
    result.OutputAddress[0] = 0x63;
    result.OutputAddress[1] = 0x6B;
    result.OutputAddress[2] = 0x73;
    result.OutputAddress[3] = 0x7B;
    result.OutputValue[0] = 11;
    result.OutputValue[1] = 22;
    result.OutputValue[2] = 33;
    result.OutputValue[3] = 44;

    uint8_t logical[4] = { 0xA5, 0xA5, 0xA5, 0xA5 };
    assert(CTX81ZDelayVoiceSnapshot::BuildLogicalOperatorLevels(
        result, logical));
    // Logical op0 receives loop3, op1 loop1, op2 loop2, op3 loop0.
    assert(logical[0] == 44);
    assert(logical[1] == 22);
    assert(logical[2] == 33);
    assert(logical[3] == 11);

    // An address sequence from mixed physical slots is rejected atomically.
    const uint8_t before[4] = {
        logical[0], logical[1], logical[2], logical[3]
    };
    result.OutputAddress[2] = 0x74;
    assert(!CTX81ZDelayVoiceSnapshot::BuildLogicalOperatorLevels(
        result, logical));
    assert(memcmp(logical, before, sizeof(logical)) == 0);

    result.OutputAddress[2] = 0x73;
    result.OutputValue[1] = 128;
    assert(!CTX81ZDelayVoiceSnapshot::BuildLogicalOperatorLevels(
        result, logical));
    assert(memcmp(logical, before, sizeof(logical)) == 0);
}

static void TestNativeEchoEventToLogicalOperatorLevels()
{
    CTX81ZDelayVoiceSnapshot::TState snapshot = {};
    snapshot.ValidMask = 0x01;
    snapshot.OperatorEnableMask = 0x0F;
    snapshot.M791B[0] = 0;
    uint8_t dynamicTable[64] = {};

    // Give each firmware-loop operator a distinct note-curve value. The
    // source level is the record's feedback accumulator, not MIDI velocity.
    uint8_t noteIndex = 0;
    assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndexFromBytes(
        snapshot.M791B[0], static_cast<uint8_t>(60u - 0x0Du), &noteIndex));
    static const uint8_t operatorMap[4] = {3, 1, 2, 0};
    static const uint8_t curveValues[4] = {10, 20, 30, 40};
    for (unsigned loopOperator = 0; loopOperator < 4; ++loopOperator)
    {
        const unsigned voiceIndex = loopOperator * 8u;
        snapshot.M78D3[voiceIndex] = 0;
        snapshot.M78D3[voiceIndex + 32u] = 0xFF;
        const unsigned curveOffset = operatorMap[loopOperator] * 29u;
        snapshot.M7943[curveOffset + noteIndex] = curveValues[loopOperator];
    }

    CTX81ZDelayRecordBank::TEvent echo = {};
    echo.Type = CTX81ZDelayRecordBank::EchoStart;
    echo.Note = 60;
    echo.Level = 64; // firmware feedback accumulator M00F1/M00F0
    uint8_t logicalLevels[4] = {0xA5, 0xA5, 0xA5, 0xA5};
    CTX81ZDelayVoiceSnapshot::TNoteResult noteResult = {};
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        snapshot, 0, echo, dynamicTable, logicalLevels, &noteResult));

    // F_A155 emits loop order 0,1,2,3; the driver consumes logical
    // operator order 3,1,2,0. Each base is (64*255)>>8 + curve.
    assert(noteResult.M78A3[0] == 73);
    assert(noteResult.M78A3[1] == 83);
    assert(noteResult.M78A3[2] == 93);
    assert(noteResult.M78A3[3] == 103);
    assert(logicalLevels[0] == 51);
    assert(logicalLevels[1] == 41);
    assert(logicalLevels[2] == 46);
    assert(logicalLevels[3] == 36);

    // M7873 is added after the note/voice calculation and saturates at
    // 0xFF before the OPZ's seven-bit shift. Exercise the dynamic-table path
    // independently from the static M78D3/M7943 contribution.
    dynamicTable[0] = 250;
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        snapshot, 0, echo, dynamicTable, logicalLevels, &noteResult));
    assert(noteResult.M78A3[0] == 73); // base excludes M7873
    assert(noteResult.OutputValue[0] == 0x7F); // saturated (base + M7873) >> 1
    assert(logicalLevels[3] == 0x7F);
    dynamicTable[0] = 0;
    dynamicTable[8] = 250; // loop operator 1, not remapped logical operator 3
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        snapshot, 0, echo, dynamicTable, logicalLevels, &noteResult));
    assert(noteResult.M78A3[1] == 83);
    assert(noteResult.OutputValue[1] == 0x7F);
    assert(logicalLevels[1] == 0x7F);
    dynamicTable[8] = 0;
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        snapshot, 0, echo, dynamicTable, logicalLevels, &noteResult));

    // A stop event must not be accepted as a new note and must not publish
    // partial operator levels.
    echo.Type = CTX81ZDelayRecordBank::EchoStop;
    const uint8_t before[4] = {
        logicalLevels[0], logicalLevels[1],
        logicalLevels[2], logicalLevels[3]
    };
    assert(!CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        snapshot, 0, echo, dynamicTable, logicalLevels));
    assert(memcmp(logicalLevels, before, sizeof(before)) == 0);

    // Disabled operators are handled by the same transient OP_ENABLE mask
    // used by the live engine, and become the firmware's $FF sentinel.
    echo.Type = CTX81ZDelayRecordBank::EchoStart;
    snapshot.OperatorEnableMask = 0x05;
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        snapshot, 0, echo, dynamicTable, logicalLevels, &noteResult));
    assert(noteResult.M78A3[0] == 0xFF);
    assert(noteResult.M78A3[1] == 0xFF);
    assert(noteResult.M78A3[2] == 93);
    assert(noteResult.M78A3[3] == 103);
}

static void TestOperatorEnableSysExBitOrder()
{
    // The firmware maps the high-to-low bits of SYSEX_B4 to OP_ENABLE[0..3].
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0x00) == 0x00);
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0x01) == 0x08);
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0x02) == 0x04);
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0x04) == 0x02);
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0x08) == 0x01);
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0x0F) == 0x0F);
    // Bits outside the four-operator field are ignored.
    assert(CTX81ZDelayVoiceSnapshot::DecodeOperatorEnableMask(0xF5) == 0x0A);
}


static const uint8_t ScaleMap[8] =
    { 0x00,0x25,0x49,0x6E,0x92,0xB7,0xDB,0xFF };


static void TestM780ESourceSnapshotIdentityAndRefresh()
{
    CTX81ZPerformance performance;
    CTX81ZPerformance::TPart part;
    for (unsigned partNumber = 0; partNumber < 8; ++partNumber)
    {
        assert(performance.GetPart(partNumber, &part));
        part.MaxNotes = 0;
        assert(performance.SetPart(partNumber, &part));
    }
    assert(performance.GetPart(1, &part));
    part.MaxNotes = 2;
    part.VoiceNumberMSB = 0;
    part.VoiceNumber = 5;
    assert(performance.SetPart(1, &part));
    assert(performance.GetPart(3, &part));
    part.MaxNotes = 1;
    part.VoiceNumberMSB = 0;
    part.VoiceNumber = 5;
    assert(performance.SetPart(3, &part));

    CTX81ZVoice sharedVoice;
    assert(sharedVoice.SetGlobalParameter(23, 44));
    const CTX81ZVoice *voicePointers[8] = {};
    voicePointers[1] = &sharedVoice;
    voicePointers[3] = &sharedVoice;

    CTX81ZDelayVoiceSnapshot::TState first;
    memset(&first, 0xA5, sizeof(first));
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, false, 0, &first));
    assert(first.M780ESourceValidMask == 0x07);
    for (unsigned slot = 0; slot < 3; ++slot)
    {
        assert(first.M780ESourceVoiceTarget[slot] == 5);
        assert(first.M780ESourceBreathPitchBias[slot] == 44);
        assert(first.M781ESourceBreathControllerAmplitude[slot] == 0);
        assert(first.M781EIncrement[slot] == 0x0001);
        uint16_t expectedM780E = 0;
        assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(44, &expectedM780E));
        assert(first.M780EIncrement[slot] == expectedM780E);
    }

    // Editing VCED byte $37 changes the source value for every slot that
    // resolves to this shared voice target.
    assert(sharedVoice.SetGlobalParameter(23, 72));
    CTX81ZDelayVoiceSnapshot::TState updated;
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, false, &first, &updated));
    for (unsigned slot = 0; slot < 3; ++slot)
    {
        assert(updated.M780ESourceVoiceTarget[slot] == 5);
        assert(updated.M780ESourceBreathPitchBias[slot] == 72);
        uint16_t expectedM780E = 0;
        assert(CTX81ZDelayM780E::CalculateFromBreathPitchBias(72, &expectedM780E));
        assert(updated.M780EIncrement[slot] == expectedM780E);
    }

    // A target change is observable even when the replacement voice has the
    // same byte-$37 value. The target identity must therefore be part of any
    // future cache key, not just the parameter value.
    CTX81ZVoice replacementVoice;
    assert(replacementVoice.SetGlobalParameter(23, 72));
    assert(performance.GetPart(3, &part));
    part.VoiceNumber = 6;
    assert(performance.SetPart(3, &part));
    voicePointers[3] = &replacementVoice;
    CTX81ZDelayVoiceSnapshot::TState retargeted;
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, false, &updated, &retargeted));
    assert(retargeted.M780ESourceVoiceTarget[0] == 5);
    assert(retargeted.M780ESourceVoiceTarget[1] == 5);
    assert(retargeted.M780ESourceVoiceTarget[2] == 6);
    assert(retargeted.M780ESourceBreathPitchBias[2] == 72);

    // A bank-image replacement is represented by the newly selected voice
    // image on the next snapshot build, even when its target identity stays.
    CTX81ZVoice bankReplacement;
    assert(bankReplacement.SetGlobalParameter(23, 13));
    voicePointers[1] = &bankReplacement;
    voicePointers[3] = &replacementVoice;
    CTX81ZDelayVoiceSnapshot::TState bankReloaded;
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, false, &retargeted, &bankReloaded));
    assert(bankReloaded.M780ESourceVoiceTarget[0] == 5);
    assert(bankReloaded.M780ESourceBreathPitchBias[0] == 13);
    assert(bankReloaded.M780ESourceBreathPitchBias[1] == 13);

    // Invalid source resolution cannot partially overwrite the caller's
    // previously published snapshot.
    CTX81ZDelayVoiceSnapshot::TState untouched;
    memset(&untouched, 0x6B, sizeof(untouched));
    CTX81ZDelayVoiceSnapshot::TState before = untouched;
    voicePointers[3] = 0;
    assert(!CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, false, &bankReloaded, &untouched));
    assert(memcmp(&untouched, &before, sizeof(untouched)) == 0);
}

static void TestF_9B02OPZRegisterSnapshot()
{
    CTX81ZPerformance performance;
    CTX81ZPerformance::TPart part;
    for (unsigned p = 0; p < CTX81ZPerformance::PartCount; ++p)
    {
        assert(performance.GetPart(p, &part));
        part.MaxNotes = 0;
        assert(performance.SetPart(p, &part));
    }
    assert(performance.GetPart(0, &part));
    part.MaxNotes = 1;
    part.LFOSelect = 0;
    part.VoiceNumber = 0;
    assert(performance.SetPart(0, &part));
    assert(performance.GetPart(1, &part));
    part.MaxNotes = 1;
    part.LFOSelect = 1;
    part.VoiceNumber = 1;
    assert(performance.SetPart(1, &part));
    assert(performance.GetPart(2, &part));
    part.MaxNotes = 1;
    part.LFOSelect = 2;
    part.VoiceNumber = 2;
    assert(performance.SetPart(2, &part));

    uint8_t sourceData[CTX81ZVoice::DataSize] = {};
    sourceData[0x36] = 22;
    sourceData[0x3B] = 0;
    uint8_t consumerData[CTX81ZVoice::DataSize] = {};
    consumerData[0x36] = 7;
    consumerData[0x3B] = 3;
    uint8_t consumer2Data[CTX81ZVoice::DataSize] = {};
    consumer2Data[0x36] = 9;
    consumer2Data[0x3B] = 0;
    CTX81ZVoice sourceVoice(sourceData);
    CTX81ZVoice consumerVoice(consumerData);
    CTX81ZVoice consumer2Voice(consumer2Data);
    const CTX81ZVoice *voices[CTX81ZPerformance::PartCount] = {};
    voices[0] = &sourceVoice;
    voices[1] = &consumerVoice;
    voices[2] = &consumer2Voice;

    CTX81ZDelayVoiceSnapshot::TState snapshot = {};
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voices, false, 0, &snapshot));
    // Firmware Delay records are accepted only for M784E, the first
    // allocated performance instrument index; M784F retains the second.
    assert(snapshot.M784E == 0);
    assert(snapshot.M784F == 1);
    assert(snapshot.M7846[0] == 0);
    assert(snapshot.M7846[1] == 1);
    assert(snapshot.M7846[2] == 6);
    assert((snapshot.M781EOPZValidMask & 0x06u) == 0x06u);
    assert(snapshot.M781EOPZRegister[1] == 0x18);
    assert(snapshot.M781EOPZValue[1] == static_cast<uint8_t>(~static_cast<uint8_t>(0x46)));
    assert(snapshot.M781EOPZSourceInstrument[1] == 0);
    assert(snapshot.M781EOPZSourceVoiceTarget[1] == 0);
    assert(snapshot.M781EOPZRegister[2] == 0x16);
    assert(snapshot.M781EOPZValue[2] == static_cast<uint8_t>((7u * 660u) >> 8));
    assert(snapshot.M781EOPZSourceInstrument[2] == 1);
    assert(snapshot.M781EOPZSourceVoiceTarget[2] == 1);

    // The special byte $3B == 3 bypasses D_A82B and writes MUL_660 directly.
    uint8_t specialData[CTX81ZVoice::DataSize] = {};
    specialData[0x36] = 99;
    specialData[0x3B] = 3;
    CTX81ZVoice specialVoice(specialData);
    voices[0] = &specialVoice;
    CTX81ZDelayVoiceSnapshot::TState specialSnapshot = {};
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voices, false, &snapshot, &specialSnapshot));
    assert(specialSnapshot.M781EOPZRegister[1] == 0x18);
    assert(specialSnapshot.M781EOPZValue[1] ==
        static_cast<uint8_t>((99u * 660u) >> 8));
    assert(specialSnapshot.M781EOPZRegister[2] == 0x16);
    // Slot 2 selects slot 1, whose special byte $3B is 3, so the raw
    // MUL_660 result is used without applying D_A82B.

    // When the routing selector changes back to 0, a rebuild based on the
    // previous snapshot must not retain stale pending OPZ writes.
    assert(performance.GetPart(1, &part));
    part.LFOSelect = 0;
    assert(performance.SetPart(1, &part));
    assert(performance.GetPart(2, &part));
    part.LFOSelect = 0;
    assert(performance.SetPart(2, &part));
    CTX81ZDelayVoiceSnapshot::TState unrouted;
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voices, false, &specialSnapshot, &unrouted));
    assert(unrouted.M781EOPZValidMask == 0);

}

static void TestSingleModeF9B02LFOOverrides()
{
    uint8_t sourceData[CTX81ZVoice::DataSize] = {};
    sourceData[0x36] = 22;
    sourceData[0x3B] = 0;
    uint8_t secondData[CTX81ZVoice::DataSize] = {};
    secondData[0x36] = 99;
    secondData[0x3B] = 3;
    CTX81ZVoice firstVoice(sourceData);
    CTX81ZVoice secondVoice(secondData);
    const CTX81ZVoice *voices[CTX81ZPerformance::PartCount] = {};
    voices[0] = &firstVoice;
    voices[1] = &secondVoice;

    // Ordinary single mode allocates all eight physical slots to instrument
    // zero. HI_CALL_0F forces every M7846 entry to selector 1/source slot 0.
    uint8_t maxNotes[CTX81ZPerformance::PartCount] = {8,0,0,0,0,0,0,0};
    CTX81ZDelayVoiceSnapshot::TFinalLFOOverrides result =
        {0xA5,0xA5,0xA5,0xA5,0xA5};
    assert(CTX81ZDelayVoiceSnapshot::BuildSingleModeLFOOverrides(
        maxNotes, voices, &result));
    CTX81ZDelayOPZRegister::TResult expected;
    assert(CTX81ZDelayOPZRegister::Calculate(1, 22, 0, &expected));
    assert(result.ValidMask == 0x01);
    assert(result.LFO1Register18 == expected.Value);
    assert(result.LFO1LastSlot == 7);
    assert(result.LFO2LastSlot == 0xFF);

    // The two-instrument editor allocates four slots to each instrument, but
    // the single-mode override still routes every F_9B02 call to slot zero.
    maxNotes[0] = 4;
    maxNotes[1] = 4;
    assert(CTX81ZDelayVoiceSnapshot::BuildSingleModeLFOOverrides(
        maxNotes, voices, &result));
    assert(result.ValidMask == 0x01);
    assert(result.LFO1Register18 == expected.Value);
    assert(result.LFO1LastSlot == 7);
    CTX81ZDelayOPZRegister::TResult secondExpected;
    assert(CTX81ZDelayOPZRegister::Calculate(1, 99, 3, &secondExpected));
    assert(result.LFO1Register18 != secondExpected.Value);

    // A missing instrument-zero source or an over-budget map fails without
    // changing the caller's previously published result.
    CTX81ZDelayVoiceSnapshot::TFinalLFOOverrides before = result;
    const CTX81ZVoice *missing[CTX81ZPerformance::PartCount] = {};
    missing[1] = &secondVoice;
    assert(!CTX81ZDelayVoiceSnapshot::BuildSingleModeLFOOverrides(
        maxNotes, missing, &result));
    assert(memcmp(&result, &before, sizeof(result)) == 0);
    maxNotes[0] = 8;
    maxNotes[1] = 1;
    assert(!CTX81ZDelayVoiceSnapshot::BuildSingleModeLFOOverrides(
        maxNotes, voices, &result));
    assert(memcmp(&result, &before, sizeof(result)) == 0);
}

static void TestFinalF9B02LFORegisterOverrides()
{
    CTX81ZDelayVoiceSnapshot::TState snapshot = {};
    snapshot.M781EOPZValidMask = 0x27u; // slots 0, 1, 2 and 5
    snapshot.M781EOPZRegister[0] = 0x18;
    snapshot.M781EOPZValue[0] = 0x11;
    snapshot.M781EOPZRegister[1] = 0x16;
    snapshot.M781EOPZValue[1] = 0x22;
    snapshot.M781EOPZRegister[2] = 0x18;
    snapshot.M781EOPZValue[2] = 0x33;
    snapshot.M781EOPZRegister[5] = 0x16;
    snapshot.M781EOPZValue[5] = 0x55;

    CTX81ZDelayVoiceSnapshot::TFinalLFOOverrides finalWrites = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    assert(CTX81ZDelayVoiceSnapshot::ResolveFinalLFOOverrides(
        snapshot, &finalWrites));
    assert(finalWrites.ValidMask == 0x03);
    assert(finalWrites.LFO1Register18 == 0x33); // last slot targeting $18
    assert(finalWrites.LFO2Register16 == 0x55); // last slot targeting $16
    assert(finalWrites.LFO1LastSlot == 2);
    assert(finalWrites.LFO2LastSlot == 5);

    snapshot.M781EOPZValidMask = 0;
    assert(CTX81ZDelayVoiceSnapshot::ResolveFinalLFOOverrides(
        snapshot, &finalWrites));
    assert(finalWrites.ValidMask == 0);
    assert(finalWrites.LFO1Register18 == 0 && finalWrites.LFO2Register16 == 0);
    assert(finalWrites.LFO1LastSlot == 0xFFu && finalWrites.LFO2LastSlot == 0xFFu);

    snapshot.M781EOPZValidMask = 0x01;
    snapshot.M781EOPZRegister[0] = 0x17; // invalid destination must fail atomically
    finalWrites.ValidMask = 0xA5;
    finalWrites.LFO1Register18 = 0xA5;
    finalWrites.LFO2Register16 = 0xA5;
    assert(!CTX81ZDelayVoiceSnapshot::ResolveFinalLFOOverrides(
        snapshot, &finalWrites));
    assert(finalWrites.ValidMask == 0xA5
           && finalWrites.LFO1Register18 == 0xA5
           && finalWrites.LFO2Register16 == 0xA5);
}

int main()
{
    TestDelayInstrumentParametersUseExportedVCEDPerSlot();
    TestFirmwareLoopOrderMapsToLogicalOperatorLevels();
    TestOperatorEnableSysExBitOrder();
    TestM780ESourceSnapshotIdentityAndRefresh();
    TestF_9B02OPZRegisterSnapshot();
    TestFinalF9B02LFORegisterOverrides();
    TestSingleModeF9B02LFOOverrides();
    CTX81ZPerformance performance;
    CTX81ZVoice voices[8];
    const CTX81ZVoice *voicePointers[8];
    for (unsigned part = 0; part < 8; ++part)
    {
        CTX81ZPerformance::TPart entry;
        assert(performance.GetPart(part, &entry));
        entry.MaxNotes = 0;
        entry.OutputAssign = static_cast<uint8_t>(part & 3u);
        entry.LFOSelect = 0;
        entry.NoteShift = static_cast<uint8_t>(24u + part);
        assert(performance.SetPart(part, &entry));

        for (unsigned op = 0; op < 4; ++op)
        {
            assert(voices[part].SetOperatorParameter(
                op, 7, static_cast<uint8_t>((part + op * 2u) & 7u)));
            assert(voices[part].SetOperatorParameter(
                op, 8, static_cast<uint8_t>((part + op) & 7u)));
            assert(voices[part].SetOperatorParameter(
                op, 5, static_cast<uint8_t>(20u + part * 5u + op)));
            assert(voices[part].SetOperatorParameter(
                op, 9, static_cast<uint8_t>(10u + part * 7u + op)));
        }
        voicePointers[part] = &voices[part];
    }

    CTX81ZPerformance::TPart part;
    assert(performance.GetPart(1, &part));
    part.MaxNotes = 2;
    part.OutputAssign = 3;
    part.LFOSelect = 1;
    part.NoteShift = 30;
    assert(performance.SetPart(1, &part));
    assert(performance.GetPart(3, &part));
    part.MaxNotes = 1;
    part.OutputAssign = 2;
    part.LFOSelect = 2;
    part.NoteShift = 48;
    assert(performance.SetPart(3, &part));

    CTX81ZDelayVoiceSnapshot::TState previous;
    memset(&previous, 0xA5, sizeof(previous));
    CTX81ZDelayVoiceSnapshot::TState result;
    memset(&result, 0x5A, sizeof(result));
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, true, &previous, &result));

    // M00F6 expands part 1 into slots 0/1 and part 3 into slot 2.
    assert(result.ValidMask == 0x07);
    assert(result.M793B[0] == 1 && result.M793B[1] == 1
           && result.M793B[2] == 3);
    // HI_CALL_0F: M784E/M784F are instrument indices 1 and 3.
    // Part 1 selects LFO1; part 3 selects LFO2. M7850/M7851 remain the
    // first physical channels selecting those resources (0 and 2).
    assert(result.M7846[0] == 5);  // (instrument 1 * 4) + LFO1
    assert(result.M7846[1] == 5);
    assert(result.M7846[2] == 14); // (instrument 3 * 4) + LFO2
    assert(result.M7850 == 0 && result.M7851 == 2);
    for (unsigned slot = 3; slot < 8; ++slot) {
        assert(result.M793B[slot] == 0xFF);
        assert(result.M7846[slot] == 0);
    }

    // M7933 is refreshed for all slots. Empty slots resolve through part 0.
    uint8_t flags = 0;
    assert(CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(3, &flags));
    assert(result.M7933[0] == flags && result.M7933[1] == flags);
    assert(CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(2, &flags));
    assert(result.M7933[2] == flags);
    assert(CTX81ZFirmwareOPZKey::BuildSlotFlagsFromOutputAssign(0, &flags));
    for (unsigned slot = 3; slot < 8; ++slot)
        assert(result.M7933[slot] == flags);

    for (unsigned slot = 0; slot < 3; ++slot)
    {
        const unsigned owner = slot < 2 ? 1u : 3u;
        uint8_t expectedM7913 = 0;
        assert(CTX81ZFirmwareOPZKey::BuildM7913Value(
            voices[owner], result.M7933[slot], &expectedM7913));
        assert(result.M7913[slot] == expectedM7913);
        const uint8_t expectedShift = owner == 1 ? 0xEE : 0x00;
        assert(result.M791B[slot] == expectedShift);

        for (unsigned op = 0; op < 4; ++op)
        {
            CTX81ZVoice::TOperator voiceOperator;
            assert(voices[owner].GetOperator(op, &voiceOperator));
            const unsigned index = op * 8 + slot;
            assert(result.M7853[index] ==
                   ScaleMap[voiceOperator.EGBiasSensitivity]);

            uint8_t terms[64];
            // Verify the individual M78D3 pair with the same firmware builder.
            uint8_t allValues[32] = {};
            for (unsigned op2 = 0; op2 < 4; ++op2)
                for (unsigned slot2 = 0; slot2 < 8; ++slot2)
                    if (slot2 < 3)
                    {
                        const unsigned owner2 = slot2 < 2 ? 1u : 3u;
                        CTX81ZVoice::TOperator other;
                        assert(voices[owner2].GetOperator(op2, &other));
                        allValues[op2 * 8 + slot2] =
                            other.KeyVelocitySensitivity;
                    }
            assert(CTX81ZDelayOperatorLevel::BuildM78D3Terms(
                allValues, terms, sizeof(terms)));
            assert(result.M78D3[index] == terms[index]);
            assert(result.M78D3[index + 32] == terms[index + 32]);

            uint8_t coefficient = 0, mapped = 0, base = 0;
            assert(CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                voiceOperator.LevelScaling, &coefficient));
            assert(CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(
                voiceOperator.OutputLevel, &mapped));
            assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
                op, result.M7913[slot] & 7u, mapped, true,
                result.M7933[slot] != 0, false, &base));
            uint8_t curve[29];
            assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
                coefficient, base, curve, sizeof(curve)));
            const unsigned offset = slot * 0x74u + op * 0x1Du;
            assert(memcmp(result.M7943 + offset, curve, sizeof(curve)) == 0);
        }
    }


    // F_A155 keeps pitch and feedback level independent: NOTE_NUMBER-$0D
    // selects the M7943 curve, while M00F0 (copied from M00F1 by F_83C0)
    // multiplies the M78D3 coefficient. D_VELOCITY_MAP is used upstream
    // when the feedback accumulator is initialized, not in F_A155.
    uint8_t dynamicTable[32];
    for (unsigned i = 0; i < 32; ++i)
        dynamicTable[i] = static_cast<uint8_t>(i * 3u);
    const unsigned pitchNote = 60;
    const uint8_t feedbackLevel = 0x35;
    CTX81ZDelayVoiceSnapshot::TNoteResult noteResult;
    memset(&noteResult, 0xCC, sizeof(noteResult));
    assert(CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, 0, pitchNote, feedbackLevel, 0x0D, dynamicTable, &noteResult));
    result.OperatorEnableMask = 0x0D;
    CTX81ZDelayVoiceSnapshot::TNoteResult snapshotMaskResult;
    assert(CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, 0, pitchNote, feedbackLevel, dynamicTable,
        &snapshotMaskResult));
    assert(memcmp(&snapshotMaskResult, &noteResult,
                  sizeof(noteResult)) == 0);
    CTX81ZDelayRecordBank::TEvent echoEvent = {};
    echoEvent.Type = CTX81ZDelayRecordBank::EchoStart;
    echoEvent.Note = static_cast<uint8_t>(pitchNote);
    echoEvent.Level = feedbackLevel;
    CTX81ZDelayVoiceSnapshot::TNoteResult echoNoteResult;
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoNoteSlot(
        result, 0, echoEvent, dynamicTable, &echoNoteResult));
    assert(memcmp(&echoNoteResult, &noteResult, sizeof(noteResult)) == 0);
    uint8_t echoOperatorLevels[4] = { 0xA5, 0xA5, 0xA5, 0xA5 };
    CTX81ZDelayVoiceSnapshot::TNoteResult convertedEchoResult;
    assert(CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        result, 0, echoEvent, dynamicTable, echoOperatorLevels,
        &convertedEchoResult));
    assert(memcmp(&convertedEchoResult, &echoNoteResult,
                  sizeof(echoNoteResult)) == 0);
    uint8_t expectedEchoOperatorLevels[4] = {};
    assert(CTX81ZDelayVoiceSnapshot::BuildLogicalOperatorLevels(
        echoNoteResult, expectedEchoOperatorLevels));
    assert(memcmp(echoOperatorLevels, expectedEchoOperatorLevels,
                  sizeof(echoOperatorLevels)) == 0);
    echoEvent.Type = CTX81ZDelayRecordBank::EchoStop;
    CTX81ZDelayVoiceSnapshot::TNoteResult rejectedEchoResult;
    memset(&rejectedEchoResult, 0x6B, sizeof(rejectedEchoResult));
    CTX81ZDelayVoiceSnapshot::TNoteResult rejectedEchoBefore =
        rejectedEchoResult;
    assert(!CTX81ZDelayVoiceSnapshot::CalculateEchoNoteSlot(
        result, 0, echoEvent, dynamicTable, &rejectedEchoResult));
    assert(memcmp(&rejectedEchoResult, &rejectedEchoBefore,
                  sizeof(rejectedEchoResult)) == 0);
    uint8_t rejectedLevels[4] = { 1, 2, 3, 4 };
    const uint8_t rejectedLevelsBefore[4] = { 1, 2, 3, 4 };
    assert(!CTX81ZDelayVoiceSnapshot::CalculateEchoOperatorLevels(
        result, 0, echoEvent, dynamicTable, rejectedLevels));
    assert(memcmp(rejectedLevels, rejectedLevelsBefore,
                  sizeof(rejectedLevels)) == 0);
    uint8_t noteIndex = 0;
    assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndexFromBytes(
        result.M791B[0], static_cast<uint8_t>(pitchNote - 0x0Du), &noteIndex));
    const unsigned operatorMap[4] = { 3, 1, 2, 0 };
    for (unsigned op = 0; op < 4; ++op)
    {
        const unsigned voiceIndex = op * 8;
        const unsigned curveOffset = operatorMap[op] * 0x1Du;
        const bool enabled = (0x0Du & (1u << operatorMap[op])) != 0;
        assert(noteResult.OperatorEnabled[op] == (enabled ? 1u : 0u));
        assert(noteResult.NoteAdjustmentIndex[op] == noteIndex);
        assert(noteResult.OutputAddress[op] == 0x60u + voiceIndex);
        uint8_t expectedBase = 0xFF;
        if (enabled)
        {
            // Independent transcription of F_A155: MUL M00F0 by the
            // M78D3 coefficient, add the M78D3 base, then add M7943.
            unsigned expected = (static_cast<unsigned>(feedbackLevel)
                * result.M78D3[voiceIndex + 32]) >> 8;
            expected += result.M78D3[voiceIndex];
            if (expected > 0xFFu) expected = 0xFFu;
            expected += result.M7943[curveOffset + noteIndex];
            if (expected > 0xFFu) expected = 0xFFu;
            expectedBase = static_cast<uint8_t>(expected);
        }
        assert(noteResult.M78A3[op] == expectedBase);
        const unsigned finalLevel = expectedBase == 0xFF ? 0xFF
            : ((static_cast<unsigned>(expectedBase) + dynamicTable[voiceIndex]
                > 0xFFu) ? 0xFFu
                : static_cast<unsigned>(expectedBase) + dynamicTable[voiceIndex]);
        assert(noteResult.OutputValue[op] == (finalLevel >> 1));
    }
    // Changing only M00F0 changes the operator level, not the pitch curve.
    CTX81ZDelayVoiceSnapshot::TNoteResult differentFeedback;
    assert(CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, 0, pitchNote, 0x18, 0x0D, dynamicTable, &differentFeedback));
    bool feedbackChangedLevel = false;
    for (unsigned op = 0; op < 4; ++op)
    {
        assert(differentFeedback.NoteAdjustmentIndex[op] == noteResult.NoteAdjustmentIndex[op]);
        if (differentFeedback.M78A3[op] != noteResult.M78A3[op])
            feedbackChangedLevel = true;
    }
    assert(feedbackChangedLevel);
    // Changing only pitch leaves the feedback multiplier independent.
    CTX81ZDelayVoiceSnapshot::TNoteResult differentPitch;
    assert(CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, 0, 67, feedbackLevel, 0x0D, dynamicTable, &differentPitch));
    assert(differentPitch.NoteAdjustmentIndex[0] != noteResult.NoteAdjustmentIndex[0]);

    // F_A354 chooses M7850/M7851 only for M7846 selectors 1/2;
    // unavailable signed source values and selectors 0/3 keep the input.
    uint8_t slotControl[8] = { 1, 2, 1, 3, 0, 0, 0, 0 };
    uint8_t resolvedSlot = 0xFF;
    assert(CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        0, slotControl, 2, 0, &resolvedSlot) && resolvedSlot == 2);
    assert(CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        1, slotControl, 2, 0, &resolvedSlot) && resolvedSlot == 0);
    assert(CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        2, slotControl, 0xFF, 0, &resolvedSlot) && resolvedSlot == 2);
    assert(CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        3, slotControl, 2, 0, &resolvedSlot) && resolvedSlot == 3);
    assert(!CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        0, slotControl, 8, 0, &resolvedSlot));
    assert(!CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        8, slotControl, 2, 0, &resolvedSlot));

    // F_A354 uses the same resolved physical slot for M780E lookup.
    // Force slot 0 to borrow slot 2's M780E source and verify the value is
    // selected from slot 2 rather than the original input slot.
    CTX81ZDelayVoiceSnapshot::TState m780eRouting = result;
    m780eRouting.M7846[0] = 1;
    m780eRouting.M7850 = 2;
    uint16_t selectedM780E = 0;
    uint8_t selectedM780ESlot = 0xFF;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EIncrement(
        m780eRouting, 0, &selectedM780E, &selectedM780ESlot));
    assert(selectedM780ESlot == 2);
    assert(selectedM780E == result.M780EIncrement[2]);
    // An unavailable signed LFO source falls back to the input slot.
    m780eRouting.M7850 = 0xFF;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EIncrement(
        m780eRouting, 0, &selectedM780E, &selectedM780ESlot));
    assert(selectedM780ESlot == 0);
    // Unallocated resolved slots and invalid inputs leave outputs untouched.
    selectedM780E = 0xA55A;
    selectedM780ESlot = 0xA5;
    m780eRouting.M7846[0] = 1;
    m780eRouting.M7850 = 7;
    assert(!CTX81ZDelayVoiceSnapshot::ResolveM780EIncrement(
        m780eRouting, 0, &selectedM780E, &selectedM780ESlot));
    assert(selectedM780E == 0xA55A && selectedM780ESlot == 0xA5);

    // F_A354 preserves the selected slot's M7796/M77A6 history only for
    // the firmware's exact $1300 M780E sentinel. Other values request reset.
    bool resetM780E = false;
    selectedM780E = 0;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EForNote(
        result, 0, &selectedM780E, &resetM780E, &selectedM780ESlot));
    assert(selectedM780E == result.M780EIncrement[0]);
    assert(resetM780E == (selectedM780E != 0x1300u));
    CTX81ZDelayVoiceSnapshot::TState sentinel = result;
    sentinel.M780EIncrement[0] = 0x1300;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EForNote(
        sentinel, 0, &selectedM780E, &resetM780E, &selectedM780ESlot));
    assert(selectedM780E == 0x1300 && !resetM780E);
    sentinel.M780EIncrement[0] = 0x12FF;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EForNote(
        sentinel, 0, &selectedM780E, &resetM780E, &selectedM780ESlot));
    assert(selectedM780E == 0x12FF && resetM780E);
    // Invalid output arguments and unavailable source slots are failure-atomic.
    selectedM780E = 0xA55A;
    resetM780E = false;
    selectedM780ESlot = 0xA5;
    assert(!CTX81ZDelayVoiceSnapshot::ResolveM780EForNote(
        result, 0, &selectedM780E, 0, &selectedM780ESlot));
    assert(selectedM780E == 0xA55A && !resetM780E && selectedM780ESlot == 0xA5);

    // F_A354 may resolve an incoming note slot to another physical
    // firmware slot through the shared LFO owner. The caller passes that
    // resolved M0084 explicitly; all per-slot tables and output addresses
    // must then follow it (slot 2 here, not the original slot 0).
    CTX81ZDelayVoiceSnapshot::TNoteResult remappedResult;
    assert(CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot(
        0, slotControl, 2, 0, &resolvedSlot));
    assert(CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, resolvedSlot, 60, 0x35, 0x0D, dynamicTable, &remappedResult));
    for (unsigned op = 0; op < 4; ++op)
        assert(remappedResult.OutputAddress[op] == 0x60u + op * 8u + 2u);

    // Unallocated slots and invalid inputs are rejected atomically.
    CTX81ZDelayVoiceSnapshot::TNoteResult noteUntouched;
    memset(&noteUntouched, 0x6B, sizeof(noteUntouched));
    CTX81ZDelayVoiceSnapshot::TNoteResult noteBefore = noteUntouched;
    assert(!CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, 4, 60, 0x35, 0x0F, dynamicTable, &noteUntouched));
    assert(memcmp(&noteUntouched, &noteBefore, sizeof(noteUntouched)) == 0);
    assert(!CTX81ZDelayVoiceSnapshot::CalculateNoteSlot(
        result, 0, 128, 0x35, 0x0F, dynamicTable, &noteUntouched));
    assert(memcmp(&noteUntouched, &noteBefore, sizeof(noteUntouched)) == 0);

    // Unallocated slot data is deliberately retained, not zero-filled.
    for (unsigned i = 0; i < 32; ++i)
        if ((i % 8) >= 3) assert(result.M7853[i] == 0xA5);
    for (unsigned i = 0; i < 64; ++i)
        if ((i % 8) >= 3) assert(result.M78D3[i] == 0xA5);
    for (unsigned slot = 3; slot < 8; ++slot)
    {
        assert(result.M7913[slot] == 0xA5);
        assert(result.M791B[slot] == 0xA5);
        for (unsigned op = 0; op < 4; ++op)
            for (unsigned n = 0; n < 29; ++n)
                assert(result.M7943[slot * 0x74u + op * 0x1Du + n] == 0xA5);
    }

    // Failure is atomic: a missing voice for an allocated part leaves output unchanged.
    const CTX81ZVoice *missing[8];
    for (unsigned i = 0; i < 8; ++i) missing[i] = voicePointers[i];
    missing[1] = 0;
    CTX81ZDelayVoiceSnapshot::TState untouched;
    memset(&untouched, 0x3C, sizeof(untouched));
    CTX81ZDelayVoiceSnapshot::TState before = untouched;
    assert(!CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, missing, true, &previous, &untouched));
    assert(memcmp(&untouched, &before, sizeof(untouched)) == 0);

    // No previous snapshot means unallocated table regions start deterministically at zero.
    CTX81ZDelayVoiceSnapshot::TState fresh;
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, false, 0, &fresh));
    assert(fresh.ValidMask == 0x07);
    assert(fresh.M791B[0] == 0xE8); // voice transpose 0 minus 24
    assert(fresh.M791B[1] == 0xE8);
    assert(fresh.M791B[2] == 0xE8);

    // The live four-chip engine uses a shared 32-slot allocator, so the
    // actual part owning a local OPZ channel need not match the static PCED
    // MaxNotes partition. Supply that runtime ownership explicitly.
    const int8_t runtimeOwners[8] = { 3, -1, 1, 1, -1, 0, -1, -1 };
    CTX81ZDelayVoiceSnapshot::TState runtimeSnapshot;
    memset(&runtimeSnapshot, 0, sizeof(runtimeSnapshot));
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, true, 0, &runtimeSnapshot,
        runtimeOwners));
    assert(runtimeSnapshot.ValidMask == 0x2D);
    assert(runtimeSnapshot.M793B[0] == 3);
    assert(runtimeSnapshot.M793B[1] == 0xFF);
    assert(runtimeSnapshot.M793B[2] == 1);
    assert(runtimeSnapshot.M793B[3] == 1);
    assert(runtimeSnapshot.M793B[4] == 0xFF);
    assert(runtimeSnapshot.M793B[5] == 0);
    // M784E/M784F are instrument indices from the PCED MaxNotes table,
    // independent of the currently sounding runtime channel-owner map.
    assert(runtimeSnapshot.M784E == 1);
    assert(runtimeSnapshot.M784F == 3);
    // M7846 encodes the selected instrument index in bits 2..4 and the
    // LFO selector in bits 0..1.
    assert(runtimeSnapshot.M7846[0] == 14); // owner 3 selects LFO2 from instrument 3
    assert(runtimeSnapshot.M7846[2] == 5);  // owner 1 selects LFO1 from instrument 1
    assert(runtimeSnapshot.M7846[3] == 5);
    assert(runtimeSnapshot.M7850 == 2 && runtimeSnapshot.M7851 == 0);
    assert(runtimeSnapshot.M7913[0] == result.M7913[2]);
    assert(runtimeSnapshot.M7913[2] == result.M7913[0]);

    // Reordering the active runtime channel owners cannot change the
    // firmware instrument selectors or M7846's instrument-index encoding.
    const int8_t reorderedRuntimeOwners[8] =
        { 0, 3, 1, 1, -1, -1, -1, -1 };
    CTX81ZDelayVoiceSnapshot::TState reorderedRuntimeSnapshot;
    memset(&reorderedRuntimeSnapshot, 0,
           sizeof(reorderedRuntimeSnapshot));
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, true, 0, &reorderedRuntimeSnapshot,
        reorderedRuntimeOwners));
    assert(reorderedRuntimeSnapshot.M784E == 1);
    assert(reorderedRuntimeSnapshot.M784F == 3);
    assert(reorderedRuntimeSnapshot.M7846[1] == 14);
    assert(reorderedRuntimeSnapshot.M7846[2] == 5);

    // A physical slot may retain a voice selected when its note began.
    // Supply per-slot voice images and prove that same-owner slots can use
    // different voice data without changing their performance-part owner.
    const CTX81ZVoice *runtimeSlotVoices[8] =
        { &voices[3], 0, &voices[6], &voices[4], 0, &voices[0], 0, 0 };
    CTX81ZDelayVoiceSnapshot::TState perSlotVoiceSnapshot;
    memset(&perSlotVoiceSnapshot, 0, sizeof(perSlotVoiceSnapshot));
    assert(CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, true, 0, &perSlotVoiceSnapshot,
        runtimeOwners, runtimeSlotVoices));
    assert(perSlotVoiceSnapshot.ValidMask == runtimeSnapshot.ValidMask);
    assert(perSlotVoiceSnapshot.M793B[2] == 1
           && perSlotVoiceSnapshot.M793B[3] == 1);
    assert(perSlotVoiceSnapshot.M784E == 1
           && perSlotVoiceSnapshot.M784F == 3);
    assert(perSlotVoiceSnapshot.M7846[2] == 5
           && perSlotVoiceSnapshot.M7846[3] == 5);
    assert(perSlotVoiceSnapshot.M781EOPZSourceInstrument[2] == 1);
    assert(perSlotVoiceSnapshot.M781EOPZSourceInstrument[3] == 1);
    CTX81ZDelayOPZRegister::TResult expectedInstrumentLFO;
    const uint8_t *instrumentOneData = voices[1].GetRawData();
    assert(CTX81ZDelayOPZRegister::Calculate(
        perSlotVoiceSnapshot.M7846[2], instrumentOneData[0x36],
        instrumentOneData[0x3B], &expectedInstrumentLFO));
    assert(perSlotVoiceSnapshot.M781EOPZValue[2] ==
           expectedInstrumentLFO.Value);
    assert(perSlotVoiceSnapshot.M781EOPZValue[3] ==
           expectedInstrumentLFO.Value);
    uint8_t expectedPerSlotM7913 = 0;
    assert(CTX81ZFirmwareOPZKey::BuildM7913Value(
        voices[6], perSlotVoiceSnapshot.M7933[2], &expectedPerSlotM7913));
    assert(perSlotVoiceSnapshot.M7913[2] == expectedPerSlotM7913);
    CTX81ZVoice::TOperator perSlotOperator;
    assert(voices[6].GetOperator(0, &perSlotOperator));
    assert(perSlotVoiceSnapshot.M7853[2] ==
           ScaleMap[perSlotOperator.EGBiasSensitivity]);
    assert(voices[4].GetOperator(0, &perSlotOperator));
    assert(perSlotVoiceSnapshot.M7853[3] ==
           ScaleMap[perSlotOperator.EGBiasSensitivity]);

    // A missing per-slot voice fails atomically, even when its owner is valid.
    const CTX81ZVoice *missingSlotVoices[8] =
        { &voices[3], 0, 0, &voices[4], 0, &voices[0], 0, 0 };
    CTX81ZDelayVoiceSnapshot::TState perSlotUntouched;
    memset(&perSlotUntouched, 0xD2, sizeof(perSlotUntouched));
    CTX81ZDelayVoiceSnapshot::TState perSlotBefore = perSlotUntouched;
    assert(!CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, true, 0, &perSlotUntouched,
        runtimeOwners, missingSlotVoices));
    assert(memcmp(&perSlotUntouched, &perSlotBefore,
                  sizeof(perSlotUntouched)) == 0);

    // Invalid runtime owners fail atomically and never index the part arrays.
    int8_t invalidRuntimeOwners[8] = { 3, -1, 8, 1, -1, 0, -1, -1 };
    CTX81ZDelayVoiceSnapshot::TState runtimeUntouched;
    memset(&runtimeUntouched, 0xC7, sizeof(runtimeUntouched));
    CTX81ZDelayVoiceSnapshot::TState runtimeBefore = runtimeUntouched;
    assert(!CTX81ZDelayVoiceSnapshot::BuildPerformance(
        performance, voicePointers, true, 0, &runtimeUntouched,
        invalidRuntimeOwners));
    assert(memcmp(&runtimeUntouched, &runtimeBefore,
                  sizeof(runtimeUntouched)) == 0);


    // Cross-check the F_A354 routing decision with the per-slot accumulator
    // reset helper: reset the selected source slot, never the input slot.
    CTX81ZDelayVoiceSnapshot::TState fA354State = {};
    fA354State.M7846[0] = 1;
    fA354State.M7850 = 2;
    fA354State.M780ESourceValidMask = 0x04;
    fA354State.M780EIncrement[2] = 0x1200;
    uint16_t fA354Increment = 0;
    bool fA354Reset = false;
    uint8_t fA354ResolvedSlot = 0xFF;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EForNote(
        fA354State, 0, &fA354Increment, &fA354Reset, &fA354ResolvedSlot));
    assert(fA354ResolvedSlot == 2 && fA354Increment == 0x1200 && fA354Reset);
    uint16_t initialM7796[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint16_t initialM77A6[8] = { 11, 12, 13, 14, 15, 16, 17, 18 };
    CTX81ZDelayAccumulator::TState fA354Accumulators;
    CTX81ZDelayAccumulator::Initialize(
        &fA354Accumulators, initialM7796, initialM77A6);
    assert(CTX81ZDelayAccumulator::PrepareSlotForNote(
        &fA354Accumulators, fA354ResolvedSlot, fA354Increment));
    assert(fA354Accumulators.M7796[2] == 0
           && fA354Accumulators.M77A6[2] == 0);
    assert(fA354Accumulators.M7796[0] == 1
           && fA354Accumulators.M77A6[0] == 11);
    fA354Accumulators.M7796[2] = 0x2345;
    fA354Accumulators.M77A6[2] = 0x6789;
    fA354State.M780EIncrement[2] = 0x1300;
    assert(CTX81ZDelayVoiceSnapshot::ResolveM780EForNote(
        fA354State, 0, &fA354Increment, &fA354Reset, &fA354ResolvedSlot));
    assert(!fA354Reset && fA354Increment == 0x1300);
    assert(CTX81ZDelayAccumulator::PrepareSlotForNote(
        &fA354Accumulators, fA354ResolvedSlot, fA354Increment));
    assert(fA354Accumulators.M7796[2] == 0x2345
           && fA354Accumulators.M77A6[2] == 0x6789);

    TestOperatorEnableSysExBitOrder();
    TestNativeEchoEventToLogicalOperatorLevels();

    return 0;
}

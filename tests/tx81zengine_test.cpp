#include "../src/tx81zengine.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <vector>

class CTestSink : public CTX81ZRegisterSink
{
public:
    struct TWrite { uint8_t Address; uint8_t Data; };
    std::vector<TWrite> Writes;
    bool HasLFO = false;
    uint8_t LFOValue = 64;
    unsigned LFOReads = 0;
    bool FailNextKeyOff = false;
    unsigned KeyOffsBeforeFailure = 0;
    bool WriteRegister(uint8_t address, uint8_t data) override
    {
        if (address == 0x08 && data < 8 && FailNextKeyOff)
        {
            if (KeyOffsBeforeFailure != 0) --KeyOffsBeforeFailure;
            else { FailNextKeyOff = false; return false; }
        }
        TWrite w = { address, data }; Writes.push_back(w); return true;
    }
    bool GetLFOValue(uint8_t *value) override
    { ++LFOReads; if (!HasLFO || value == 0) return false; *value = LFOValue; return true; }
};

static uint8_t LastRegisterData(const CTestSink &sink, uint8_t address)
{
    for (size_t i = sink.Writes.size(); i > 0; --i)
        if (sink.Writes[i - 1].Address == address)
            return sink.Writes[i - 1].Data;
    return 0xff;
}

static int FindTLChannel(const CTestSink &sink)
{
    for (size_t i = 0; i < sink.Writes.size(); ++i)
        if (sink.Writes[i].Address >= 0x60 && sink.Writes[i].Address <= 0x7F)
            return sink.Writes[i].Address & 0x07;
    return -1;
}

static void MakeVoice(uint8_t data[CTX81ZVoice::DataSize])
{
    memset(data, 0, CTX81ZVoice::DataSize);
    data[40] = 0x2d; data[41] = 44; data[42] = 55;
    data[43] = 66; data[44] = 77; data[45] = 0x35;
    data[46] = 24; data[47] = 2; data[48] = 0x15; // Valid Poly mode, sustain enabled, portamento disabled.
    data[49] = 33; data[50] = 99; data[56] = 99; // FC Volume and BC EG Bias.
    for (unsigned op = 0; op < 4; ++op)
    {
        const unsigned rawOperatorOffset = (3 - op) * 10;
        data[rawOperatorOffset + 6] = 0x38; // EBS sensitivity 7.
        data[rawOperatorOffset + 7] = 80;   // Output level.
    }
    memcpy(data + 57, "TESTVOICE ", 10);
}

int main()
{
    CTestSink sink;
    CTX81ZEngine engine(&sink);

    // Calibration values are independently configurable and validated.
    CTestSink tuningSink;
    CTX81ZEngine tuningEngine(&tuningSink);
    TTX81ZTuningParameters tuning;
    tuning.PEGSemitonesPer50Levels = 42;
    tuning.PEGFastestStageMs = 25;
    tuning.PEGLowRateStageMs = 4200;
    tuning.PanRangeScalePercent = 125;
    tuning.PortamentoMaximumDurationMs = 24000;
    tuning.PortamentoMaximumIntervalSemitones = 48;
    assert(tuningEngine.SetTuningParameters(tuning));
    TTX81ZTuningParameters invalidTuning = tuning;
    invalidTuning.PEGFastestStageMs = 0;
    assert(!tuningEngine.SetTuningParameters(invalidTuning));
    invalidTuning = tuning;
    invalidTuning.PEGLowRateStageMs = invalidTuning.PEGFastestStageMs - 1;
    assert(!tuningEngine.SetTuningParameters(invalidTuning));
    invalidTuning = tuning;
    invalidTuning.PanRangeScalePercent = 201;
    assert(!tuningEngine.SetTuningParameters(invalidTuning));
    invalidTuning = tuning;
    invalidTuning.PortamentoMaximumDurationMs = 0;
    assert(!tuningEngine.SetTuningParameters(invalidTuning));

    // F_A100/F_A110 use MUL_660 to scale the two VCED per-operator
    // source parameters into M7D1B and M7D33. Compare all legal inputs to
    // the literal 16-bit firmware multiply/shift sequence.
    for (unsigned value = 0; value <= 99; ++value)
    {
        uint8_t scaled = 0;
        assert(CTX81ZDelayOperatorLevel::ScaleVcedParameter(value, &scaled));
        const uint16_t product = static_cast<uint16_t>(value * 0xa5u);
        const uint8_t expected = static_cast<uint8_t>(
            static_cast<uint16_t>(product << 2) >> 8);
        assert(scaled == expected);
    }
    uint8_t untouchedScale = 0x5a;
    assert(!CTX81ZDelayOperatorLevel::ScaleVcedParameter(100, &untouchedScale));
    assert(!CTX81ZDelayOperatorLevel::ScaleVcedParameter(0, 0));
    assert(untouchedScale == 0x5a);

    // F_9F00 builds each 29-entry operator note-level table from the
    // firmware's D_9FBC curve, high-byte multiply and saturating base add.
    uint8_t noteAdjustmentTable[CTX81ZDelayOperatorLevel::NoteAdjustmentCount];
    assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
        0xff, 0, noteAdjustmentTable, sizeof(noteAdjustmentTable)));
    assert(noteAdjustmentTable[0] == 0);
    assert(noteAdjustmentTable[10] == 10);
    assert(noteAdjustmentTable[28] == 254);
    assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
        0, 0xff, noteAdjustmentTable, sizeof(noteAdjustmentTable)));
    for (unsigned i = 0; i < CTX81ZDelayOperatorLevel::NoteAdjustmentCount; ++i)
        assert(noteAdjustmentTable[i] == 0xff);
    uint8_t untouchedTable[CTX81ZDelayOperatorLevel::NoteAdjustmentCount];
    memset(untouchedTable, 0x5a, sizeof(untouchedTable));
    assert(!CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
        1, 2, 0, sizeof(untouchedTable)));
    assert(!CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
        1, 2, untouchedTable, sizeof(untouchedTable) - 1));
    for (unsigned i = 0; i < sizeof(untouchedTable); ++i)
        assert(untouchedTable[i] == 0x5a);

    // Exhaustively compare every coefficient/base pair against an independent
    // integer reference for all 29 firmware curve entries.
    static const uint8_t firmwareCurve[29] = {
        0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,
        0x0B,0x0E,0x10,0x13,0x17,0x1C,0x21,0x27,0x2F,0x39,
        0x43,0x50,0x5F,0x71,0x86,0xA0,0xBE,0xE0,0xFF
    };
    for (unsigned coefficient = 0; coefficient <= 255; ++coefficient)
    {
        for (unsigned base = 0; base <= 255; ++base)
        {
            assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
                static_cast<uint8_t>(coefficient), static_cast<uint8_t>(base),
                noteAdjustmentTable, sizeof(noteAdjustmentTable)));
            for (unsigned i = 0; i < 29; ++i)
            {
                unsigned expected = (static_cast<unsigned>(firmwareCurve[i])
                    * coefficient) >> 8;
                expected += base;
                if (expected > 255) expected = 255;
                assert(noteAdjustmentTable[i] == expected);
            }
        }
    }

    // Native DX11 EFG data is retained per engine after validated bulk SysEx.
    uint8_t effectData[CTX81ZSysEx::EffectGroupSize] = {};
    effectData[0] = 12; effectData[1] = 24; effectData[2] = 1;
    effectData[3] = 80; effectData[4] = 1; effectData[5] = 1;
    effectData[6] = 45;
    for (unsigned i = 7; i < CTX81ZSysEx::EffectGroupSize; ++i) effectData[i] = 24;
    effectData[54] = 49;
    // Candidate factory EFG1 dump documents C3 -> E2/G2/C3/C#5.
    // The raw chord bytes 16/19/24/49 therefore decode to -8/-5/0/+25 semitones.
    effectData[7] = 16; effectData[8] = 19; effectData[9] = 24; effectData[10] = 49;
    CTX81ZSysEx::TEffectMemoryBank chordBank;
    assert(chordBank.Load(0, effectData));
    int8_t chordInterval = 0;
    assert(chordBank.GetChordInterval(0, 0, 0, &chordInterval) && chordInterval == -8);
    assert(chordBank.GetChordInterval(0, 0, 1, &chordInterval) && chordInterval == -5);
    assert(chordBank.GetChordInterval(0, 0, 2, &chordInterval) && chordInterval == 0);
    assert(chordBank.GetChordInterval(0, 0, 3, &chordInterval) && chordInterval == 25);
    uint8_t expandedChord[4] = {};
    unsigned expandedChordCount = 0;
    assert(chordBank.GetChordNotes(0, 48, expandedChord, &expandedChordCount));
    assert(expandedChordCount == 4);
    assert(expandedChord[0] == 40 && expandedChord[1] == 43
        && expandedChord[2] == 48 && expandedChord[3] == 73);
    // The same row is selected for any octave; the intervals are relative
    // to the incoming note, and an unrepresentable MIDI pitch is rejected.
    assert(chordBank.GetChordNotes(0, 60, expandedChord, &expandedChordCount));
    assert(expandedChord[0] == 52 && expandedChord[1] == 55
        && expandedChord[2] == 60 && expandedChord[3] == 85);
    assert(!chordBank.GetChordNotes(0, 0, expandedChord, &expandedChordCount));
    assert(!chordBank.GetChordNotes(1, 48, expandedChord, &expandedChordCount));
    assert(!chordBank.GetChordNotes(0, 48, 0, &expandedChordCount));
    assert(!chordBank.GetChordNotes(0, 48, expandedChord, 0));
    assert(!chordBank.GetChordInterval(1, 0, 0, &chordInterval));
    assert(!chordBank.GetChordInterval(0, 12, 0, &chordInterval));
    assert(!chordBank.GetChordInterval(0, 0, 4, &chordInterval));
    assert(!chordBank.GetChordInterval(0, 0, 0, 0));
    uint8_t effectMessage[73]; size_t effectLength = 0;
    assert(CTX81ZSysEx::BuildEffectGroup(1, effectData, 0, effectMessage,
        sizeof(effectMessage), &effectLength) == CTX81ZSysEx::ResultOK);
    assert(effectLength == sizeof(effectMessage));
    assert(!engine.IsEffectMemoryLoaded(1));
    assert(engine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZSysEx::TEffectMemoryBank::TMemory retainedEffect = {};
    assert(engine.IsEffectMemoryLoaded(1));
    assert(engine.GetEffectMemory(1, &retainedEffect));
    assert(retainedEffect.DelayTime == 12 && retainedEffect.DelayLevel == 80);
    assert(retainedEffect.PanSelect == 1 && retainedEffect.PanDirection == 1);
    assert(engine.SetEffectParameter(1, 3, 77));
    assert(engine.GetEffectMemory(1, &retainedEffect) && retainedEffect.DelayLevel == 77);
    assert(!engine.SetEffectParameter(1, 3, 100));
    assert(engine.GetEffectMemory(1, &retainedEffect) && retainedEffect.DelayLevel == 77);
    assert(retainedEffect.ChordNotes[11][3] == 49);

    // EFSEL resolves independently of whether the selected EFG memory has
    // arrived yet. The selector sequence is off, then Delay/Pan/Chord for
    // memories 1 through 4.
    CTX81ZEngine effectSelectionEngine(&sink);
    assert(effectSelectionEngine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZPerformance::TGlobals effectGlobals;
    assert(effectSelectionEngine.GetGlobals(&effectGlobals));
    CTX81ZEngine::TSelectedEffect selectedEffect = {};
    assert(!effectSelectionEngine.GetSelectedEffect(0));
    for (unsigned selector = 0; selector <= 12; ++selector)
    {
        effectGlobals.EffectSelect = static_cast<uint8_t>(selector);
        assert(effectSelectionEngine.SetGlobals(&effectGlobals));
        assert(effectSelectionEngine.GetSelectedEffect(&selectedEffect));
        if (selector == 0)
        {
            assert(selectedEffect.Type == CTX81ZEngine::PerformanceEffectOff);
            assert(selectedEffect.Memory == 0 && !selectedEffect.MemoryLoaded);
        }
        else
        {
            const unsigned index = selector - 1;
            assert(selectedEffect.Type == static_cast<CTX81ZEngine::EPerformanceEffectType>(
                (index % 3) + 1));
            assert(selectedEffect.Memory == index / 3);
            assert(selectedEffect.MemoryLoaded == (selectedEffect.Memory == 1));
            if (selectedEffect.MemoryLoaded)
                assert(selectedEffect.Parameters.DelayTime == 12);
            else
                assert(selectedEffect.Parameters.DelayTime == 0);
        }
    }

    // The outbound builder correctly refuses malformed payloads. Construct a
    // checksum-valid but semantically invalid inbound message to test the
    // engine's transactional receive path.
    effectData[54] = 49;
    assert(CTX81ZSysEx::BuildEffectGroup(1, effectData, 0, effectMessage,
        sizeof(effectMessage), &effectLength) == CTX81ZSysEx::ResultOK);
    effectMessage[70] = 50;
    effectMessage[71] = CTX81ZSysEx::CalculateChecksum(&effectMessage[6], 65);
    assert(!engine.LoadEffectGroup(1, effectMessage, effectLength));
    assert(engine.GetEffectMemory(1, &retainedEffect));
    assert(retainedEffect.ChordNotes[11][3] == 49);

    // Exercise atomic Yamaha VCED/ACED/ACED2 group updates independently
    // from the MIDI parser's consecutive-message state machine.
    uint8_t compactVoice[CTX81ZVoice::DataSize]; MakeVoice(compactVoice);
    CTX81ZVoice editSource(compactVoice);
    uint8_t editVCED[CTX81ZVoice::VCEDSize];
    assert(editSource.ExportVCED(editVCED));
    const uint8_t editACED[CTX81ZVoice::ACEDSize] = {
        1, 3, 4, 5, 2, 0, 4, 6, 3, 1, 1, 2, 7, 4, 3, 0, 1, 8, 2, 1, 7, 88, 44
    };
    const uint8_t editACED2[CTX81ZVoice::ACED2Size] = {45, 46, 50, 47, 1, 0, 1, 0, 0x0b, 0};
    uint8_t readACED[CTX81ZVoice::ACEDSize], readACED2[CTX81ZVoice::ACED2Size];
    uint8_t operatorEnableMask = 0;
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x0F);
    assert(engine.SetOperatorEnableMask(0x05));
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x05);
    assert(engine.SetOperatorEnabled(1, true));
    assert(engine.SetOperatorEnabled(2, false));
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x03);
    assert(!engine.SetOperatorEnableMask(0x10));
    assert(!engine.SetOperatorEnabled(4, true));
    assert(!engine.GetOperatorEnableMask(0));
    assert(engine.LoadVoiceEdit(editVCED));
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x0F);
    assert(engine.SetOperatorEnableMask(0x06));
    assert(engine.LoadAdditionalVoiceEdit(editACED));
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x06); // ACED does not reload/reset OP_ENABLE.
    assert(engine.LoadVoiceEdit(editVCED));
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x0F); // VCED load resets all operators on.
    assert(engine.LoadAdditionalVoiceEdit(editACED));
    assert(engine.LoadAdditionalVoiceEdit2(editACED2));
    assert(engine.LoadVoiceEditWithReset(editVCED, false, false)); // Combined sequence preserves both.
    assert(engine.ExportAdditionalVoiceEdit(readACED) && memcmp(readACED, editACED, sizeof(readACED)) == 0);
    assert(engine.ExportAdditionalVoiceEdit2(readACED2) && memcmp(readACED2, editACED2, sizeof(readACED2)) == 0);
    assert(engine.LoadVoiceEditWithReset(editVCED, true, false)); // VCED after ACED only resets ACED.
    assert(engine.ExportAdditionalVoiceEdit(readACED));
    for (unsigned i = 0; i < sizeof(readACED); ++i) assert(readACED[i] == 0);
    assert(engine.ExportAdditionalVoiceEdit2(readACED2) && memcmp(readACED2, editACED2, sizeof(readACED2)) == 0);
    assert(engine.SetOperatorEnableMask(0x06));
    assert(engine.LoadAdditionalVoiceEditWithReset(editACED, true)); // ACED alone resets ACED2.
    assert(engine.GetOperatorEnableMask(&operatorEnableMask));
    assert(operatorEnableMask == 0x06); // Supplementary loads do not reset OP_ENABLE.
    assert(engine.ExportAdditionalVoiceEdit(readACED) && memcmp(readACED, editACED, sizeof(readACED)) == 0);
    assert(engine.ExportAdditionalVoiceEdit2(readACED2));
    for (unsigned i = 0; i < sizeof(readACED2); ++i) assert(readACED2[i] == 0);
    assert(engine.LoadAdditionalVoiceEdit2(editACED2));
    assert(engine.LoadVoiceEditWithReset(editVCED, true, true)); // VCED alone resets both.
    assert(engine.ExportAdditionalVoiceEdit(readACED));
    for (unsigned i = 0; i < sizeof(readACED); ++i) assert(readACED[i] == 0);
    assert(engine.ExportAdditionalVoiceEdit2(readACED2));
    for (unsigned i = 0; i < sizeof(readACED2); ++i) assert(readACED2[i] == 0);

    CTX81ZSysEx::TVoiceBank voiceBank = {};
    MakeVoice(voiceBank.Voice[0]);
    voiceBank.Voice[0][67] = 99; // PR1: fastest segment
    voiceBank.Voice[0][68] = 99;
    voiceBank.Voice[0][69] = 99;
    voiceBank.Voice[0][70] = 99; // PL1: maximum positive excursion
    voiceBank.Voice[0][71] = 50;
    voiceBank.Voice[0][72] = 99; // PL3: high pitch reached after key-off.
    assert(engine.LoadVoiceBank(0, voiceBank));

    CTX81ZPerformance performance;
    CTX81ZPerformance::TPart part;
    for (unsigned i = 1; i < 8; ++i)
    {
        assert(performance.GetPart(i, &part));
        part.MaxNotes = 0;
        assert(performance.SetPart(i, &part));
    }
    assert(performance.GetPart(0, &part));
    part.MaxNotes = 2; part.VoiceNumberMSB = 0; part.VoiceNumber = 0;
    part.ReceiveChannel = 0; part.LowNote = 0; part.HighNote = 127;
    part.Detune = 7; part.NoteShift = 24; part.Volume = 99;
    part.OutputAssign = 3; part.LFOSelect = 0; part.MicroTuneEnable = 0;
    assert(performance.SetPart(0, &part));
    uint8_t pced[CTX81ZPerformance::DataSize];
    assert(performance.ExportPCED(pced));
    assert(engine.LoadPerformanceEdit(pced));

    // Native Delay's INST_VOLUME state follows firmware last-writer rules:
    // PCED scaling initializes it, CC7 overwrites it, and a later PCED part
    // volume edit recalculates it from the performance value.
    CTestSink volumeStateSink;
    CTX81ZEngine volumeStateEngine(&volumeStateSink);
    assert(volumeStateEngine.LoadVoiceBank(0, voiceBank));
    CTX81ZPerformance volumeStatePerformance;
    for (unsigned i = 1; i < 8; ++i)
    {
        assert(volumeStatePerformance.GetPart(i, &part));
        part.MaxNotes = 0;
        assert(volumeStatePerformance.SetPart(i, &part));
    }
    assert(volumeStatePerformance.GetPart(0, &part));
    part.MaxNotes = 1;
    part.Volume = 73;
    assert(volumeStatePerformance.SetPart(0, &part));
    uint8_t volumeStatePCED[CTX81ZPerformance::DataSize];
    assert(volumeStatePerformance.ExportPCED(volumeStatePCED));
    assert(volumeStateEngine.LoadPerformanceEdit(volumeStatePCED));
    CTX81ZInstrumentVolumeState expectedInstrumentVolume;
    uint8_t expectedPerformanceVolumes[8];
    for (unsigned i = 0; i < 8; ++i)
    {
        CTX81ZPerformance::TPart expectedPart;
        assert(volumeStatePerformance.GetPart(i, &expectedPart));
        expectedPerformanceVolumes[i] = expectedPart.Volume;
    }
    assert(expectedInstrumentVolume.ApplyF_C7FF(true, expectedPerformanceVolumes));
    uint8_t firmwareInstrumentVolume = 0;
    assert(volumeStateEngine.GetFirmwareInstrumentVolume(0, &firmwareInstrumentVolume));
    uint8_t expectedVolume = 0;
    assert(expectedInstrumentVolume.Get(0, &expectedVolume));
    assert(firmwareInstrumentVolume == expectedVolume);

    // Native Delay consumers need one coherent eight-part snapshot rather
    // than eight independently locked getter calls. Its Volume[] entries
    // must be the firmware effective bytes, not the ordinary audio mix.
    uint8_t firmwareInstrumentVolumes[CTX81ZEngine::PartCount];
    assert(volumeStateEngine.GetFirmwareInstrumentVolumes(firmwareInstrumentVolumes));
    for (unsigned p = 0; p < CTX81ZEngine::PartCount; ++p)
    {
        uint8_t expectedPartVolume = 0;
        assert(expectedInstrumentVolume.Get(p, &expectedPartVolume));
        assert(firmwareInstrumentVolumes[p] == expectedPartVolume);
    }
    uint8_t untouchedFirmwareVolumes[CTX81ZEngine::PartCount];
    memset(untouchedFirmwareVolumes, 0xA5, sizeof(untouchedFirmwareVolumes));
    assert(!volumeStateEngine.GetFirmwareInstrumentVolumes(0));
    for (unsigned p = 0; p < CTX81ZEngine::PartCount; ++p)
        assert(untouchedFirmwareVolumes[p] == 0xA5);

    assert(volumeStateEngine.ControllerChannel(0, 7, 64));
    assert(expectedInstrumentVolume.ApplyMidiCC7(0, 64));
    assert(volumeStateEngine.GetFirmwareInstrumentVolume(0, &firmwareInstrumentVolume));
    assert(expectedInstrumentVolume.Get(0, &expectedVolume));
    assert(firmwareInstrumentVolume == expectedVolume);

    assert(volumeStateEngine.SetController(0, 7, 91));
    assert(expectedInstrumentVolume.ApplyMidiCC7(0, 91));
    assert(volumeStateEngine.GetFirmwareInstrumentVolume(0, &firmwareInstrumentVolume));
    assert(expectedInstrumentVolume.Get(0, &expectedVolume));
    assert(firmwareInstrumentVolume == expectedVolume);

    assert(volumeStateEngine.GetPart(0, &part));
    part.Volume = 37;
    assert(volumeStateEngine.SetPart(0, &part));
    assert(expectedInstrumentVolume.ApplyPerformanceVolume(0, 37));
    assert(volumeStateEngine.GetFirmwareInstrumentVolume(0, &firmwareInstrumentVolume));
    assert(expectedInstrumentVolume.Get(0, &expectedVolume));
    assert(firmwareInstrumentVolume == expectedVolume);

    // Reloading PCED performs the firmware-wide PCED volume recalculation,
    // replacing any earlier CC7 override.
    assert(volumeStateEngine.ControllerChannel(0, 7, 17));
    assert(volumeStateEngine.LoadPerformanceEdit(volumeStatePCED));
    assert(expectedInstrumentVolume.ApplyF_C7FF(true, expectedPerformanceVolumes));
    assert(volumeStateEngine.GetFirmwareInstrumentVolume(0, &firmwareInstrumentVolume));
    assert(expectedInstrumentVolume.Get(0, &expectedVolume));
    assert(firmwareInstrumentVolume == expectedVolume);

    // A failed hardware key-off must not release allocator ownership or let
    // a new note overwrite the still-sounding channel. Retrying after the
    // transient bus failure must then succeed.
    CTestSink failureSink;
    CTX81ZEngine failureEngine(&failureSink);
    assert(failureEngine.LoadVoiceBank(0, voiceBank));
    CTX81ZPerformance failurePerformance;
    for (unsigned i = 1; i < 8; ++i)
    {
        assert(failurePerformance.GetPart(i, &part));
        part.MaxNotes = 0;
        assert(failurePerformance.SetPart(i, &part));
    }
    assert(failurePerformance.GetPart(0, &part));
    part.MaxNotes = 1;
    assert(failurePerformance.SetPart(0, &part));
    uint8_t failurePced[CTX81ZPerformance::DataSize];
    assert(failurePerformance.ExportPCED(failurePced));
    assert(failureEngine.LoadPerformanceEdit(failurePced));
    assert(failureEngine.NoteOn(0, 60, 100));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.NoteOn(0, 61, 100));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.NoteOn(0, 61, 100));
    assert(failureEngine.GetActiveVoiceCount() == 1);

    // Note Off and All Notes Off must also retain the slot when the OPZ
    // rejects key-off, allowing the same operation to be retried.
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.NoteOff(0, 61));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.NoteOff(0, 61));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    assert(failureEngine.NoteOn(0, 62, 100));
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.AllNotesOff(0));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.AllNotesOff(0));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    // Firmware HI_CALL_00 keys off all eight OPZ channels when Effect Select
    // changes. Retire host note/source ownership only after every channel
    // key-off has been acknowledged.
    CTestSink effectChangeSink;
    CTX81ZEngine effectChangeEngine(&effectChangeSink);
    assert(effectChangeEngine.LoadVoiceBank(0, voiceBank));
    assert(effectChangeEngine.LoadPerformanceEdit(failurePced));
    assert(effectChangeEngine.NoteOn(0, 60, 100));
    assert(effectChangeEngine.GetActiveVoiceCount() == 1);
    effectChangeSink.Writes.clear();
    CTX81ZPerformance::TGlobals effectChangeGlobals;
    assert(effectChangeEngine.GetGlobals(&effectChangeGlobals));
    effectChangeGlobals.EffectSelect = 1;
    assert(effectChangeEngine.SetGlobals(&effectChangeGlobals));
    assert(effectChangeEngine.GetActiveVoiceCount() == 0);
    assert(!effectChangeEngine.NoteOff(0, 60));
    assert(effectChangeSink.Writes.size() == 8);

    // Selecting a stored performance whose Effect Select differs must
    // also perform the firmware-matched all-channel key-off.
    CTestSink selectedEffectSink;
    CTX81ZEngine selectedEffectEngine(&selectedEffectSink);
    assert(selectedEffectEngine.LoadVoiceBank(0, voiceBank));
    assert(selectedEffectEngine.LoadPerformanceEdit(failurePced));
    assert(selectedEffectEngine.NoteOn(0, 59, 100));
    CTX81ZPerformance selectedEffectPerformance;
    CTX81ZPerformance::TGlobals selectedEffectGlobals;
    assert(selectedEffectPerformance.GetGlobals(&selectedEffectGlobals));
    selectedEffectGlobals.EffectSelect = 1;
    assert(selectedEffectPerformance.SetGlobals(&selectedEffectGlobals));
    CTX81ZSysEx::TPerformanceBank selectedEffectBank = {};
    uint8_t selectedEffectPMEM[CTX81ZPerformance::PerformanceMemorySize];
    assert(selectedEffectPerformance.ExportPMEM(selectedEffectPMEM));
    for (unsigned i = 0; i < 32; ++i)
        memcpy(selectedEffectBank.Performance[i], selectedEffectPMEM, sizeof(selectedEffectPMEM));
    assert(selectedEffectEngine.LoadPerformanceBank(selectedEffectBank));
    selectedEffectSink.Writes.clear();
    assert(selectedEffectEngine.SetPerformance(0));
    assert(selectedEffectEngine.GetActiveVoiceCount() == 0);
    assert(selectedEffectSink.Writes.size() >= 8);
    for (unsigned channel = 0; channel < 8; ++channel)
    {
        assert(selectedEffectSink.Writes[channel].Address == 0x08);
        assert(selectedEffectSink.Writes[channel].Data == channel);
    }

    // A PCED SysEx load that changes Effect Select must use the same
    // firmware-matched all-channel key-off path as the live UI setter.
    CTestSink effectPcedSink;
    CTX81ZEngine effectPcedEngine(&effectPcedSink);
    assert(effectPcedEngine.LoadVoiceBank(0, voiceBank));
    assert(effectPcedEngine.LoadPerformanceEdit(failurePced));
    assert(effectPcedEngine.NoteOn(0, 62, 100));
    CTX81ZPerformance effectPcedPerformance;
    CTX81ZPerformance::TGlobals effectPcedGlobals;
    assert(effectPcedPerformance.GetGlobals(&effectPcedGlobals));
    effectPcedGlobals.EffectSelect = 1;
    assert(effectPcedPerformance.SetGlobals(&effectPcedGlobals));
    uint8_t effectPcedData[CTX81ZPerformance::DataSize];
    assert(effectPcedPerformance.ExportPCED(effectPcedData));
    effectPcedSink.Writes.clear();
    assert(effectPcedEngine.LoadPerformanceEdit(effectPcedData));
    assert(effectPcedEngine.GetActiveVoiceCount() == 0);
    assert(effectPcedSink.Writes.size() >= 8);
    for (unsigned channel = 0; channel < 8; ++channel)
    {
        assert(effectPcedSink.Writes[channel].Address == 0x08);
        assert(effectPcedSink.Writes[channel].Data == channel);
    }

    // A failed all-channel key-off must leave the old PCED and active note
    // ownership intact so the incoming SysEx edit can be retried.
    CTestSink effectPcedRetrySink;
    CTX81ZEngine effectPcedRetryEngine(&effectPcedRetrySink);
    assert(effectPcedRetryEngine.LoadVoiceBank(0, voiceBank));
    assert(effectPcedRetryEngine.LoadPerformanceEdit(failurePced));
    assert(effectPcedRetryEngine.NoteOn(0, 63, 100));
    effectPcedRetrySink.FailNextKeyOff = true;
    effectPcedRetrySink.KeyOffsBeforeFailure = 3;
    assert(!effectPcedRetryEngine.LoadPerformanceEdit(effectPcedData));
    assert(effectPcedRetryEngine.GetActiveVoiceCount() == 1);
    CTX81ZPerformance::TGlobals effectPcedUnchanged;
    assert(effectPcedRetryEngine.GetGlobals(&effectPcedUnchanged));
    assert(effectPcedUnchanged.EffectSelect == 0);
    assert(effectPcedRetryEngine.LoadPerformanceEdit(effectPcedData));
    assert(effectPcedRetryEngine.GetActiveVoiceCount() == 0);
    for (unsigned channel = 0; channel < 8; ++channel)
    {
        assert(effectChangeSink.Writes[channel].Address == 0x08);
        assert(effectChangeSink.Writes[channel].Data == channel);
    }

    // A failed key-off leaves the selector and host ownership unchanged;
    // retrying the same update completes the all-channel transition.
    CTestSink effectChangeRetrySink;
    CTX81ZEngine effectChangeRetryEngine(&effectChangeRetrySink);
    assert(effectChangeRetryEngine.LoadVoiceBank(0, voiceBank));
    assert(effectChangeRetryEngine.LoadPerformanceEdit(failurePced));
    assert(effectChangeRetryEngine.NoteOn(0, 61, 100));
    CTX81ZPerformance::TGlobals retryGlobals;
    assert(effectChangeRetryEngine.GetGlobals(&retryGlobals));
    retryGlobals.EffectSelect = 1;
    effectChangeRetrySink.FailNextKeyOff = true;
    effectChangeRetrySink.KeyOffsBeforeFailure = 2;
    assert(!effectChangeRetryEngine.SetGlobals(&retryGlobals));
    assert(effectChangeRetryEngine.GetActiveVoiceCount() == 1);
    CTX81ZPerformance::TGlobals unchangedGlobals;
    assert(effectChangeRetryEngine.GetGlobals(&unchangedGlobals));
    assert(unchangedGlobals.EffectSelect == 0);
    assert(effectChangeRetryEngine.SetGlobals(&retryGlobals));
    assert(effectChangeRetryEngine.GetActiveVoiceCount() == 0);

    // The eight-channel key-off sequence applies independently to every
    // installed OPZ chip in the 32-voice host configuration.
    CTestSink effectChipSinks[CTX81ZEngine::ChipCount];
    CTX81ZRegisterSink *effectChipSinkPointers[CTX81ZEngine::ChipCount];
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
        effectChipSinkPointers[chip] = &effectChipSinks[chip];
    CTX81ZEngine effectMultiChipEngine(effectChipSinkPointers);
    CTX81ZPerformance::TGlobals multiChipEffectGlobals;
    assert(effectMultiChipEngine.GetGlobals(&multiChipEffectGlobals));
    multiChipEffectGlobals.EffectSelect = 1;
    assert(effectMultiChipEngine.SetGlobals(&multiChipEffectGlobals));
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
    {
        assert(effectChipSinks[chip].Writes.size() == 8);
        for (unsigned channel = 0; channel < 8; ++channel)
        {
            assert(effectChipSinks[chip].Writes[channel].Address == 0x08);
            assert(effectChipSinks[chip].Writes[channel].Data == channel);
        }
    }

    assert(failureEngine.NoteOn(0, 63, 100));
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.ProgramChangeVoiceTarget(0, 1));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.ProgramChangeVoiceTarget(0, 1));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    // Loading a new performance must not discard slot ownership if a
    // destructive reset cannot key off the currently sounding channel.
    assert(failureEngine.NoteOn(0, 64, 100));
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.LoadPerformanceEdit(failurePced));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.LoadPerformanceEdit(failurePced));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    assert(failureEngine.NoteOn(0, 65, 100));
    assert(failureEngine.GetPart(0, &part));
    part.VoiceNumber = 1;
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.SetPart(0, &part));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.SetPart(0, &part));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    assert(failureEngine.NoteOn(0, 66, 100));
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.ProgramChangeChannel(0, 1, 0));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.ProgramChangeChannel(0, 1, 0));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    // Restore the known sustain-enabled test voice after the program-change
    // transaction above, so this case does not depend on program selection.
    assert(failureEngine.GetPart(0, &part));
    part.VoiceNumberMSB = 0;
    part.VoiceNumber = 0;
    assert(failureEngine.SetPart(0, &part));

    // Releasing sustain must retain a sustained voice when OPZ key-off fails.
    // A second sustain-off command must be able to complete the release.
    assert(failureEngine.NoteOn(0, 67, 100));
    assert(failureEngine.SetSustain(0, true));
    assert(failureEngine.NoteOff(0, 67));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    failureSink.FailNextKeyOff = true;
    assert(!failureEngine.SetSustain(0, false));
    assert(failureEngine.GetActiveVoiceCount() == 1);
    assert(failureEngine.SetSustain(0, false));
    assert(failureEngine.GetActiveVoiceCount() == 0);

    // Dual-LFO performance routing follows the first and second ACTIVE
    // instruments, not fixed part numbers. Leave part 0 inactive, place the
    // first source on part 1, leave part 2 inactive, and use part 3 as source 2.
    // Distinct voice parameters make a swapped or fixed-index implementation
    // visible in the global OPZ register writes.
    CTestSink dualLfoSink;
    CTX81ZEngine dualLfoEngine(&dualLfoSink);
    CTX81ZSysEx::TVoiceBank dualLfoBank = {};
    uint8_t dualFirstRaw[CTX81ZVoice::DataSize];
    uint8_t dualSecondRaw[CTX81ZVoice::DataSize];
    MakeVoice(dualLfoBank.Voice[0]);
    MakeVoice(dualFirstRaw);
    MakeVoice(dualSecondRaw);
    dualFirstRaw[40] = 0x50 | 0x01; // sync + algorithm 1
    dualFirstRaw[41] = 20; dualFirstRaw[42] = 10;
    dualFirstRaw[43] = 40; dualFirstRaw[44] = 30; dualFirstRaw[45] = 0x15;
    dualSecondRaw[40] = 0x02; // no sync, algorithm 2
    dualSecondRaw[41] = 60; dualSecondRaw[42] = 20;
    dualSecondRaw[43] = 80; dualSecondRaw[44] = 70; dualSecondRaw[45] = 0x0a;
    memcpy(dualLfoBank.Voice[1], dualFirstRaw, sizeof(dualFirstRaw));
    memcpy(dualLfoBank.Voice[2], dualSecondRaw, sizeof(dualSecondRaw));
    assert(dualLfoEngine.LoadVoiceBank(0, dualLfoBank));
    CTX81ZPerformance dualLfoPerformance;
    CTX81ZPerformance::TPart dualLfoPart;
    for (unsigned i = 0; i < 8; ++i)
    {
        assert(dualLfoPerformance.GetPart(i, &dualLfoPart));
        dualLfoPart.MaxNotes = 0;
        dualLfoPart.VoiceNumberMSB = 0;
        dualLfoPart.VoiceNumber = 0;
        assert(dualLfoPerformance.SetPart(i, &dualLfoPart));
    }
    assert(dualLfoPerformance.GetPart(1, &dualLfoPart));
    dualLfoPart.MaxNotes = 2;
    dualLfoPart.VoiceNumber = 1;
    assert(dualLfoPerformance.SetPart(1, &dualLfoPart));
    assert(dualLfoPerformance.GetPart(3, &dualLfoPart));
    dualLfoPart.MaxNotes = 2;
    dualLfoPart.VoiceNumber = 2;
    assert(dualLfoPerformance.SetPart(3, &dualLfoPart));
    uint8_t dualLfoPCED[CTX81ZPerformance::DataSize];
    assert(dualLfoPerformance.ExportPCED(dualLfoPCED));
    assert(dualLfoEngine.LoadPerformanceEdit(dualLfoPCED));
    assert(LastRegisterData(dualLfoSink, 0x18) == 181); // first source speed 20
    assert(LastRegisterData(dualLfoSink, 0x19) == (0x80 | 51)); // first source PMD 40
    assert(LastRegisterData(dualLfoSink, 0x16) == 232); // second source speed 60
    assert(LastRegisterData(dualLfoSink, 0x17) == (0x80 | 102)); // second source PMD 80
    assert(LastRegisterData(dualLfoSink, 0x1b) == 0x19); // sync1 + wave1 + wave2

    // Controller modulation is routed once per shared LFO, using the first
    // active instrument as the LFO1 sensitivity owner and the first part
    // selecting LFO1 as the controller-value source. Two parts share MIDI
    // channel 0 and LFO1; they must not overwrite the same global registers.
    CTestSink lfoControllerSink;
    CTX81ZEngine lfoControllerEngine(&lfoControllerSink);
    assert(lfoControllerEngine.LoadVoiceBank(0, dualLfoBank));
    CTX81ZPerformance lfoControllerPerformance;
    for (unsigned i = 0; i < 8; ++i)
    {
        assert(lfoControllerPerformance.GetPart(i, &dualLfoPart));
        dualLfoPart.MaxNotes = 0;
        dualLfoPart.VoiceNumber = 0;
        assert(lfoControllerPerformance.SetPart(i, &dualLfoPart));
    }
    for (unsigned i = 0; i < 2; ++i)
    {
        assert(lfoControllerPerformance.GetPart(i, &dualLfoPart));
        dualLfoPart.MaxNotes = 2;
        dualLfoPart.VoiceNumber = static_cast<uint8_t>(i + 1);
        dualLfoPart.ReceiveChannel = 0;
        dualLfoPart.LFOSelect = 1;
        assert(lfoControllerPerformance.SetPart(i, &dualLfoPart));
    }
    uint8_t lfoControllerPCED[CTX81ZPerformance::DataSize];
    assert(lfoControllerPerformance.ExportPCED(lfoControllerPCED));
    assert(lfoControllerEngine.LoadPerformanceEdit(lfoControllerPCED));
    lfoControllerSink.Writes.clear();
    assert(lfoControllerEngine.NoteOn(0, 60, 100));
    assert(lfoControllerEngine.NoteOn(1, 64, 100));
    for (size_t i = 0; i < lfoControllerSink.Writes.size(); ++i)
    {
        // Note-on programs a voice, not the chip-global LFO depth registers.
        assert(lfoControllerSink.Writes[i].Address != 0x17);
        assert(lfoControllerSink.Writes[i].Address != 0x19);
    }
    lfoControllerSink.Writes.clear();
    assert(lfoControllerEngine.ControllerChannel(0, 1, 127));
    unsigned lfo1DepthWrites = 0;
    unsigned lfo2DepthWrites = 0;
    for (size_t i = 0; i < lfoControllerSink.Writes.size(); ++i)
    {
        if (lfoControllerSink.Writes[i].Address == 0x19) ++lfo1DepthWrites;
        if (lfoControllerSink.Writes[i].Address == 0x17) ++lfo2DepthWrites;
    }
    assert(lfo1DepthWrites == 2); // One AMD and one PMD write for shared LFO1.
    assert(lfo2DepthWrites == 0); // No part selects LFO2.

    lfoControllerSink.Writes.clear();
    assert(lfoControllerEngine.SetController(0, 4, 127));
    lfo1DepthWrites = 0;
    lfo2DepthWrites = 0;
    for (size_t i = 0; i < lfoControllerSink.Writes.size(); ++i)
    {
        if (lfoControllerSink.Writes[i].Address == 0x19) ++lfo1DepthWrites;
        if (lfoControllerSink.Writes[i].Address == 0x17) ++lfo2DepthWrites;
    }
    assert(lfo1DepthWrites == 2); // Direct part-controller API updates shared LFO1.
    assert(lfo2DepthWrites == 0);

    CTX81ZVoice::TGlobal ebsDebugGlobal;
    CTX81ZVoice::TOperator ebsDebugOperator;
    CTX81ZVoice ebsDebugVoice(voiceBank.Voice[0]);
    assert(ebsDebugVoice.GetGlobalParameters(&ebsDebugGlobal));
    assert(ebsDebugVoice.GetOperator(0, &ebsDebugOperator));
    assert(ebsDebugGlobal.BreathEGBias == 99);
    assert(ebsDebugGlobal.FootControllerVolume == 99);
    assert(ebsDebugOperator.EGBiasSensitivity == 7);
    // Native DX11 Chord expands the first performance part into four
    // allocator voices. Repeated identical input notes retain independent
    // groups, so each note-off releases only its matching chord.
    CTX81ZPerformance::TGlobals chordGlobals;
    assert(engine.GetGlobals(&chordGlobals));
    chordGlobals.EffectSelect = 6; // Chord, EFG2 (memory index 1).
    assert(engine.SetGlobals(&chordGlobals));
    CTX81ZPerformance::TPart chordPart;
    assert(engine.GetPart(0, &chordPart));
    chordPart.MaxNotes = 8;
    assert(engine.SetPart(0, &chordPart));
    assert(engine.NoteOn(0, 60, 100));
    assert(engine.GetActiveVoiceCount() == 4);
    assert(engine.NoteOn(0, 60, 90));
    assert(engine.GetActiveVoiceCount() == 8);
    assert(engine.NoteOff(0, 60));
    assert(engine.GetActiveVoiceCount() == 4);
    assert(engine.NoteOff(0, 60));
    assert(engine.GetActiveVoiceCount() == 0);

    // Native DX11 Delay schedules a transposed voice retrigger, not an audio
    // buffer. EFG2 above has 120ms (parameter 12 -> 130ms) and level 80.
    chordGlobals.EffectSelect = 4; // Delay, EFG2.
    assert(engine.SetGlobals(&chordGlobals));
    assert(engine.NoteOn(0, 60, 100));
    assert(engine.GetActiveVoiceCount() == 1);
    engine.AdvancePitchEnvelope(6000, 48000); // 125ms: not due yet.
    assert(engine.GetActiveVoiceCount() == 1);
    engine.AdvancePitchEnvelope(240, 48000); // another 5ms: echo at 130ms.
    assert(engine.GetActiveVoiceCount() == 2);
    assert(engine.NoteOff(0, 60)); // Releases original and generated echo as one group.
    assert(engine.GetActiveVoiceCount() == 0);

    // Releasing the source key before its deadline cancels its pending echo.
    assert(engine.NoteOn(0, 62, 100));
    assert(engine.NoteOff(0, 62));
    engine.AdvancePitchEnvelope(7200, 48000);
    assert(engine.GetActiveVoiceCount() == 0);

    // A sustained source keeps its pending echo; pedal-up cancels it with
    // the sustained voice instead of allowing an orphaned delayed note.
    assert(engine.SetSustain(0, true));
    assert(engine.NoteOn(0, 64, 100));
    assert(engine.NoteOff(0, 64));
    assert(engine.SetSustain(0, false));
    engine.AdvancePitchEnvelope(7200, 48000);
    assert(engine.GetActiveVoiceCount() == 0);

    // MIDI All Notes Off also discards pending delayed retriggers.
    assert(engine.NoteOn(0, 65, 100));
    assert(engine.AllNotesOff(0));
    engine.AdvancePitchEnvelope(7200, 48000);
    assert(engine.GetActiveVoiceCount() == 0);

    // Two same-pitch Delay keys can overlap while the allocator has only
    // one physical voice. The first key's slot is stolen, but its generation
    // token must make the first Note Off cancel only the older pending echo.
    assert(engine.GetPart(0, &chordPart));
    const uint8_t savedDelayMaxNotes = chordPart.MaxNotes;
    chordPart.MaxNotes = 1;
    assert(engine.SetPart(0, &chordPart));
    assert(engine.NoteOn(0, 67, 100)); // owner A
    assert(engine.NoteOn(0, 67, 90));  // steals A's physical slot; owner B
    assert(engine.GetActiveVoiceCount() == 1);
    assert(engine.NoteOff(0, 67));     // consumes A, not B
    assert(engine.GetActiveVoiceCount() == 1);
    sink.Writes.clear();
    engine.AdvancePitchEnvelope(6240, 48000); // B's 130ms echo remains due.
    unsigned echoKeyOns = 0;
    for (size_t i = 0; i < sink.Writes.size(); ++i)
        if (sink.Writes[i].Address == 0x08
            && (sink.Writes[i].Data & 0x78u) == 0x78u)
            ++echoKeyOns;
    assert(echoKeyOns == 1); // Exactly B's echo; A's pending event was cancelled.
    assert(engine.GetActiveVoiceCount() == 1); // Echo reuses the one-voice slot.
    assert(engine.NoteOff(0, 67));     // releases B and its generated echo.
    assert(engine.GetActiveVoiceCount() == 0);
    chordPart.MaxNotes = savedDelayMaxNotes;
    assert(engine.SetPart(0, &chordPart));

    // Restore a valid EFG fixture after the preceding atomic-rejection test.
    effectData[54] = 49;
    assert(CTX81ZSysEx::BuildEffectGroup(1, effectData, 0, effectMessage,
        sizeof(effectMessage), &effectLength) == CTX81ZSysEx::ResultOK);


    // Velocity Pan scales only instruments assigned exclusively to output I
    // or II. A high velocity moves output I to the far side and attenuates it.
    CTestSink panSink;
    CTX81ZEngine panEngine(&panSink);
    uint8_t panEffectMessage[73]; size_t panEffectLength = 0;
    assert(CTX81ZSysEx::BuildEffectGroup(0, effectData, 0,
        panEffectMessage, sizeof(panEffectMessage), &panEffectLength) == CTX81ZSysEx::ResultOK);
    assert(panEngine.LoadVoiceBank(0, voiceBank));
    assert(panEngine.LoadEffectGroup(0, panEffectMessage, panEffectLength));
    panSink.HasLFO = true; panSink.LFOValue = 127;
    assert(panEngine.SetEffectParameter(0, 4, 0)); // LFO Pan source.
    assert(panEngine.SetEffectParameter(0, 5, 0)); // Direction I -> II.
    assert(panEngine.SetEffectParameter(0, 6, 99)); // Full pan range.
    CTX81ZPerformance panPerformance;
    for (unsigned i = 1; i < 8; ++i)
    {
        assert(panPerformance.GetPart(i, &part));
        part.MaxNotes = 0;
        assert(panPerformance.SetPart(i, &part));
    }
    assert(panPerformance.GetPart(0, &part));
    part.MaxNotes = 2; part.VoiceNumber = 0; part.OutputAssign = 1;
    assert(panPerformance.SetPart(0, &part));
    CTX81ZPerformance::TGlobals panGlobals;
    assert(panPerformance.GetGlobals(&panGlobals));
    panGlobals.EffectSelect = 2; // Pan1.
    assert(panPerformance.SetGlobals(&panGlobals));
    uint8_t panPced[CTX81ZPerformance::DataSize];
    assert(panPerformance.ExportPCED(panPced));
    assert(panEngine.LoadPerformanceEdit(panPced));
    assert(panEngine.ControllerChannel(0, 2, 127));
    assert(panEngine.ControllerChannel(0, 4, 0));
    assert(panEngine.NoteOn(0, 60, 1));
    assert(panEngine.GetActiveVoiceCount() == 1);
    assert(panEngine.NoteOff(0, 60));
    assert(panEngine.NoteOn(0, 60, 127));
    assert(panEngine.GetActiveVoiceCount() == 1);
    assert(panEngine.NoteOff(0, 60));
    assert(panEngine.NoteOn(0, 60, 100));
    panEngine.AdvancePitchEnvelope(128, 48000);
    assert(panSink.LFOReads == 1);
    // LFO at its positive extreme pans output-I fully away (carrier TL=127).
    assert((LastRegisterData(panSink, 0x78) & 0x7f) == 127);

    // Returning the LFO to center must restore the unpanned level. This
    // catches accidental compounding of attenuation across audio updates.
    panSink.LFOValue = 64;
    panEngine.AdvancePitchEnvelope(128, 48000);
    assert(panSink.LFOReads == 2);
    assert((LastRegisterData(panSink, 0x78) & 0x7f) < 127);

    // Repeated updates at the same center value must remain stable.
    const uint8_t centeredPanLevel = LastRegisterData(panSink, 0x78) & 0x7f;
    panEngine.AdvancePitchEnvelope(128, 48000);
    assert(panSink.LFOReads == 3);
    assert((LastRegisterData(panSink, 0x78) & 0x7f) == centeredPanLevel);
    assert(panEngine.NoteOff(0, 60));

    // If the register sink cannot expose the chip's primary LFO sample,
    // native LFO Pan remains inactive instead of substituting a guessed
    // oscillator value or silently treating the missing sample as centre.
    CTestSink panNoLfoSink;
    CTX81ZEngine panNoLfoEngine(&panNoLfoSink);
    assert(panNoLfoEngine.LoadVoiceBank(0, voiceBank));
    assert(panNoLfoEngine.LoadEffectGroup(0, panEffectMessage, panEffectLength));
    assert(panNoLfoEngine.SetEffectParameter(0, 4, 0));
    assert(panNoLfoEngine.SetEffectParameter(0, 5, 0));
    assert(panNoLfoEngine.SetEffectParameter(0, 6, 99));
    assert(panNoLfoEngine.LoadPerformanceEdit(panPced));
    assert(panNoLfoEngine.NoteOn(0, 60, 100));
    const uint8_t noLfoInitialLevel = LastRegisterData(panNoLfoSink, 0x78);
    panNoLfoEngine.AdvancePitchEnvelope(128, 48000);
    assert(panNoLfoSink.LFOReads == 1);
    assert(LastRegisterData(panNoLfoSink, 0x78) == noLfoInitialLevel);
    assert(panNoLfoEngine.NoteOff(0, 60));

    // Host-policy regression: the current multi-chip implementation samples
    // chip 0's LFO once and applies that value to active voices on every chip.
    // This verifies routing consistency only; it does not establish DX11
    // hardware LFO phase/topology.
    CTestSink panMultiSinks[CTX81ZEngine::ChipCount];
    CTX81ZRegisterSink *panMultiSinkPointers[CTX81ZEngine::ChipCount] = {
        &panMultiSinks[0], &panMultiSinks[1],
        &panMultiSinks[2], &panMultiSinks[3]
    };
    CTX81ZEngine panMultiEngine(panMultiSinkPointers);
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
        panMultiSinks[chip].LFOValue = 127;
    panMultiSinks[0].HasLFO = true;
    assert(panMultiEngine.LoadVoiceBank(0, voiceBank));
    assert(panMultiEngine.LoadEffectGroup(0, panEffectMessage, panEffectLength));
    assert(panMultiEngine.SetEffectParameter(0, 4, 0));
    assert(panMultiEngine.SetEffectParameter(0, 5, 0));
    assert(panMultiEngine.SetEffectParameter(0, 6, 99));
    CTX81ZPerformance panMultiPerformance = panPerformance;
    assert(panMultiPerformance.GetPart(0, &part));
    part.MaxNotes = 8;
    assert(panMultiPerformance.SetPart(0, &part));
    assert(panMultiPerformance.GetPart(1, &part));
    part.MaxNotes = 1; part.VoiceNumber = 0; part.OutputAssign = 1;
    assert(panMultiPerformance.SetPart(1, &part));
    uint8_t panMultiPced[CTX81ZPerformance::DataSize];
    assert(panMultiPerformance.ExportPCED(panMultiPced));
    assert(panMultiEngine.LoadPerformanceEdit(panMultiPced));
    for (unsigned note = 0; note < 8; ++note)
        assert(panMultiEngine.NoteOn(0, static_cast<uint8_t>(48 + note), 100));
    assert(panMultiEngine.NoteOn(1, 56, 100));
    assert(panMultiEngine.GetActiveVoiceCount() == 9);
    panMultiEngine.AdvancePitchEnvelope(128, 48000);
    assert(panMultiSinks[0].LFOReads == 1);
    assert(panMultiSinks[1].LFOReads == 0);
    assert((LastRegisterData(panMultiSinks[0], 0x78) & 0x7f) == 127);
    assert((LastRegisterData(panMultiSinks[1], 0x78) & 0x7f) == 127);
    for (unsigned note = 0; note < 8; ++note)
        assert(panMultiEngine.NoteOff(0, static_cast<uint8_t>(48 + note)));
    assert(panMultiEngine.NoteOff(1, 56));

    // DX11 can have four delayed notes sounding at once. The single-chip
    // engine has only eight hardware voices, so echo allocation may also
    // steal an older source voice when the pool is full.
    CTestSink delaySink;
    CTX81ZEngine delayEngine(&delaySink);
    assert(delayEngine.LoadVoiceBank(0, voiceBank));
    assert(delayEngine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZPerformance delayPerformance;
    for (unsigned i = 1; i < 8; ++i)
    {
        assert(delayPerformance.GetPart(i, &part));
        part.MaxNotes = 0;
        assert(delayPerformance.SetPart(i, &part));
    }
    assert(delayPerformance.GetPart(0, &part));
    part.MaxNotes = 15; part.VoiceNumber = 0; part.OutputAssign = 3;
    assert(delayPerformance.SetPart(0, &part));
    CTX81ZPerformance::TGlobals delayGlobals;
    assert(delayPerformance.GetGlobals(&delayGlobals));
    delayGlobals.EffectSelect = 4; // Delay2, EFG2.
    assert(delayPerformance.SetGlobals(&delayGlobals));
    uint8_t delayPced[CTX81ZPerformance::DataSize];
    assert(delayPerformance.ExportPCED(delayPced));
    assert(delayEngine.LoadPerformanceEdit(delayPced));
    for (unsigned i = 0; i < 5; ++i)
        assert(delayEngine.NoteOn(0, static_cast<uint8_t>(60 + i), 100));
    assert(delayEngine.GetActiveVoiceCount() == 5);
    delayEngine.AdvancePitchEnvelope(6240, 48000); // All five echoes become due at 130ms.
    assert(delayEngine.GetActiveVoiceCount() == 8); // Bounded by the eight-channel chip.
    // Echo allocation can legitimately steal both a source voice and its
    // delayed voice in this deliberately overcommitted eight-slot test. In
    // that case NoteOff reports no surviving slot for that source note.
    for (unsigned i = 0; i < 5; ++i)
        delayEngine.NoteOff(0, static_cast<uint8_t>(60 + i));
    assert(delayEngine.GetActiveVoiceCount() == 0);

    // With two chips, five delayed voices fit without allocator pressure.
    // If the fifth echo starts but the cap-retirement key-off fails, a later
    // audio block must retry cleanup even when no more echo becomes due.
    CTestSink retryDelaySinks[CTX81ZEngine::ChipCount];
    CTX81ZRegisterSink *retryDelaySinkPointers[CTX81ZEngine::ChipCount];
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
        retryDelaySinkPointers[chip] = &retryDelaySinks[chip];
    CTX81ZEngine retryDelayEngine(retryDelaySinkPointers);
    assert(retryDelayEngine.LoadVoiceBank(0, voiceBank));
    assert(retryDelayEngine.LoadEffectGroup(1, effectMessage, effectLength));
    assert(retryDelayEngine.LoadPerformanceEdit(delayPced));
    for (unsigned i = 0; i < 5; ++i)
        assert(retryDelayEngine.NoteOn(0, static_cast<uint8_t>(60 + i), 100));
    // Three echo voices are prepared on chip 0 before the fifth echo
    // triggers retirement of the oldest one on that chip.
    retryDelaySinks[0].FailNextKeyOff = true;
    retryDelaySinks[0].KeyOffsBeforeFailure = 3;
    retryDelayEngine.AdvancePitchEnvelope(6240, 48000);
    assert(retryDelayEngine.GetActiveVoiceCount() == 10);
    // Only the sink owning the oldest echo should have consumed its failure.
    // Clear unused injections so later Note Off cleanup is not affected.
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
        retryDelaySinks[chip].FailNextKeyOff = false;
    retryDelayEngine.AdvancePitchEnvelope(1, 48000);
    assert(retryDelayEngine.GetActiveVoiceCount() == 9);
    for (unsigned i = 0; i < 5; ++i)
        retryDelayEngine.NoteOff(0, static_cast<uint8_t>(60 + i));
    assert(retryDelayEngine.GetActiveVoiceCount() == 0);

    // The allocator can steal the original source voice before its delayed
    // retrigger is due. A later MIDI Note Off must still cancel that pending
    // retrigger, even though no live source slot remains.
    for (unsigned i = 0; i < 9; ++i)
        assert(delayEngine.NoteOn(0, static_cast<uint8_t>(70 + i), 100));
    assert(delayEngine.GetActiveVoiceCount() == 8);
    for (unsigned i = 1; i < 9; ++i)
        assert(delayEngine.NoteOff(0, static_cast<uint8_t>(70 + i)));
    assert(delayEngine.NoteOff(0, 70)); // Source 70 was already stolen.
    delayEngine.AdvancePitchEnvelope(6240, 48000);
    assert(delayEngine.GetActiveVoiceCount() == 0);

    // If the source slot is stolen after an echo has started, its ledger
    // generation still owns that active echo. Note Off must release the echo
    // and cancel any pending retrigger without touching newer notes.
    CTestSink stolenActiveEchoSink;
    CTX81ZEngine stolenActiveEchoEngine(&stolenActiveEchoSink);
    assert(stolenActiveEchoEngine.LoadVoiceBank(0, voiceBank));
    assert(stolenActiveEchoEngine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZPerformance stolenActiveEchoPerformance = delayPerformance;
    assert(stolenActiveEchoPerformance.GetPart(1, &part));
    part.MaxNotes = 7; // These notes must not schedule additional Delay events.
    assert(stolenActiveEchoPerformance.SetPart(1, &part));
    uint8_t stolenActiveEchoPCED[CTX81ZPerformance::DataSize];
    assert(stolenActiveEchoPerformance.ExportPCED(stolenActiveEchoPCED));
    assert(stolenActiveEchoEngine.LoadPerformanceEdit(stolenActiveEchoPCED));
    assert(stolenActiveEchoEngine.NoteOn(0, 70, 100));
    stolenActiveEchoEngine.AdvancePitchEnvelope(6240, 48000);
    assert(stolenActiveEchoEngine.GetActiveVoiceCount() == 2); // Source + first echo.
    for (unsigned i = 0; i < 7; ++i)
        assert(stolenActiveEchoEngine.NoteOn(1, static_cast<uint8_t>(80 + i), 100));
    assert(stolenActiveEchoEngine.GetActiveVoiceCount() == 8);
    // The seven notes on the non-Delay part displace the original source;
    // its echo remains allocated under source generation 70.
    assert(stolenActiveEchoEngine.NoteOff(0, 70));
    assert(stolenActiveEchoEngine.GetActiveVoiceCount() == 7);
    stolenActiveEchoEngine.AdvancePitchEnvelope(6240, 48000);
    assert(stolenActiveEchoEngine.GetActiveVoiceCount() == 7);
    for (unsigned i = 0; i < 7; ++i)
        assert(stolenActiveEchoEngine.NoteOff(1, static_cast<uint8_t>(80 + i)));
    assert(stolenActiveEchoEngine.GetActiveVoiceCount() == 0);

    // If OPZ rejects the echo key-off after its source was stolen, retain
    // the source token and queued recurrence so a repeated Note Off retries
    // the exact same echo cleanup rather than orphaning the active voice.
    CTestSink stolenEchoRetrySink;
    CTX81ZEngine stolenEchoRetryEngine(&stolenEchoRetrySink);
    assert(stolenEchoRetryEngine.LoadVoiceBank(0, voiceBank));
    assert(stolenEchoRetryEngine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZPerformance stolenEchoRetryPerformance = delayPerformance;
    assert(stolenEchoRetryPerformance.GetPart(1, &part));
    part.MaxNotes = 7;
    assert(stolenEchoRetryPerformance.SetPart(1, &part));
    uint8_t stolenEchoRetryPCED[CTX81ZPerformance::DataSize];
    assert(stolenEchoRetryPerformance.ExportPCED(stolenEchoRetryPCED));
    assert(stolenEchoRetryEngine.LoadPerformanceEdit(stolenEchoRetryPCED));
    assert(stolenEchoRetryEngine.NoteOn(0, 71, 100));
    stolenEchoRetryEngine.AdvancePitchEnvelope(6240, 48000);
    assert(stolenEchoRetryEngine.GetActiveVoiceCount() == 2);
    for (unsigned i = 0; i < 7; ++i)
        assert(stolenEchoRetryEngine.NoteOn(1, static_cast<uint8_t>(90 + i), 100));
    assert(stolenEchoRetryEngine.GetActiveVoiceCount() == 8);
    stolenEchoRetrySink.FailNextKeyOff = true;
    assert(!stolenEchoRetryEngine.NoteOff(0, 71));
    assert(stolenEchoRetryEngine.GetActiveVoiceCount() == 8);
    assert(stolenEchoRetryEngine.NoteOff(0, 71));
    assert(stolenEchoRetryEngine.GetActiveVoiceCount() == 7);
    stolenEchoRetryEngine.AdvancePitchEnvelope(6240, 48000);
    assert(stolenEchoRetryEngine.GetActiveVoiceCount() == 7);
    for (unsigned i = 0; i < 7; ++i)
        assert(stolenEchoRetryEngine.NoteOff(1, static_cast<uint8_t>(90 + i)));
    assert(stolenEchoRetryEngine.GetActiveVoiceCount() == 0);

    // A stolen source key released under sustain keeps its generated echo
    // and recurrence alive until pedal-up, then retires both transactionally.
    CTestSink stolenEchoSustainSink;
    CTX81ZEngine stolenEchoSustainEngine(&stolenEchoSustainSink);
    assert(stolenEchoSustainEngine.LoadVoiceBank(0, voiceBank));
    assert(stolenEchoSustainEngine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZPerformance stolenEchoSustainPerformance = delayPerformance;
    assert(stolenEchoSustainPerformance.GetPart(1, &part));
    part.MaxNotes = 7;
    assert(stolenEchoSustainPerformance.SetPart(1, &part));
    uint8_t stolenEchoSustainPCED[CTX81ZPerformance::DataSize];
    assert(stolenEchoSustainPerformance.ExportPCED(stolenEchoSustainPCED));
    assert(stolenEchoSustainEngine.LoadPerformanceEdit(stolenEchoSustainPCED));
    assert(stolenEchoSustainEngine.NoteOn(0, 72, 100));
    stolenEchoSustainEngine.AdvancePitchEnvelope(6240, 48000);
    assert(stolenEchoSustainEngine.GetActiveVoiceCount() == 2);
    for (unsigned i = 0; i < 7; ++i)
        assert(stolenEchoSustainEngine.NoteOn(1, static_cast<uint8_t>(100 + i), 100));
    assert(stolenEchoSustainEngine.GetActiveVoiceCount() == 8);
    assert(stolenEchoSustainEngine.SetSustain(0, true));
    assert(stolenEchoSustainEngine.NoteOff(0, 72));
    assert(stolenEchoSustainEngine.GetActiveVoiceCount() == 8);
    assert(stolenEchoSustainEngine.SetSustain(0, false));
    assert(stolenEchoSustainEngine.GetActiveVoiceCount() == 7);
    stolenEchoSustainEngine.AdvancePitchEnvelope(6240, 48000);
    assert(stolenEchoSustainEngine.GetActiveVoiceCount() == 7);
    for (unsigned i = 0; i < 7; ++i)
        assert(stolenEchoSustainEngine.NoteOff(1, static_cast<uint8_t>(100 + i)));
    assert(stolenEchoSustainEngine.GetActiveVoiceCount() == 0);

    // M784E is the first enabled performance instrument, not hard-coded
    // part zero. Delay source notes, generated retriggers, Note Off and
    // All Notes Off must all follow part 1 when part 0 has no allocation.
    CTestSink selectedDelaySink;
    CTX81ZEngine selectedDelayEngine(&selectedDelaySink);
    assert(selectedDelayEngine.LoadVoiceBank(0, voiceBank));
    assert(selectedDelayEngine.LoadEffectGroup(1, effectMessage, effectLength));
    CTX81ZPerformance selectedDelayPerformance;
    for (unsigned instrument = 0; instrument < CTX81ZEngine::PartCount; ++instrument)
    {
        CTX81ZPerformance::TPart selectedPart;
        assert(selectedDelayPerformance.GetPart(instrument, &selectedPart));
        selectedPart.MaxNotes = instrument == 1 ? 8 : 0;
        selectedPart.VoiceNumber = 0;
        assert(selectedDelayPerformance.SetPart(instrument, &selectedPart));
    }
    CTX81ZPerformance::TGlobals selectedDelayGlobals;
    assert(selectedDelayPerformance.GetGlobals(&selectedDelayGlobals));
    selectedDelayGlobals.EffectSelect = 4; // Delay, EFG2.
    assert(selectedDelayPerformance.SetGlobals(&selectedDelayGlobals));
    uint8_t selectedDelayPCED[CTX81ZPerformance::DataSize];
    assert(selectedDelayPerformance.ExportPCED(selectedDelayPCED));
    assert(selectedDelayEngine.LoadPerformanceEdit(selectedDelayPCED));
    assert(selectedDelayEngine.NoteOn(1, 60, 100));
    selectedDelayEngine.AdvancePitchEnvelope(6240, 48000);
    assert(selectedDelayEngine.GetActiveVoiceCount() == 2);
    assert(selectedDelayEngine.NoteOff(1, 60));
    assert(selectedDelayEngine.GetActiveVoiceCount() == 0);
    assert(selectedDelayEngine.NoteOn(1, 62, 100));
    assert(selectedDelayEngine.AllNotesOff(1));
    selectedDelayEngine.AdvancePitchEnvelope(6240, 48000);
    assert(selectedDelayEngine.GetActiveVoiceCount() == 0);

    // Changing the first allocated instrument while an echo is pending
    // invalidates that event instead of sending it to the newly selected part.
    assert(selectedDelayEngine.NoteOn(1, 64, 100));
    CTX81ZPerformance::TPart newlyAllocatedPart;
    assert(selectedDelayEngine.GetPart(2, &newlyAllocatedPart));
    newlyAllocatedPart.MaxNotes = 8;
    assert(selectedDelayEngine.SetPart(2, &newlyAllocatedPart));
    CTX81ZPerformance::TPart oldDelayPart;
    assert(selectedDelayEngine.GetPart(1, &oldDelayPart));
    oldDelayPart.MaxNotes = 0;
    assert(selectedDelayEngine.SetPart(1, &oldDelayPart));
    selectedDelayEngine.AdvancePitchEnvelope(6240, 48000);
    assert(selectedDelayEngine.GetActiveVoiceCount() == 1);
    assert(selectedDelayEngine.NoteOff(1, 64));
    assert(selectedDelayEngine.GetActiveVoiceCount() == 0);
    assert(selectedDelayEngine.NoteOn(2, 65, 100));
    selectedDelayEngine.AdvancePitchEnvelope(6240, 48000);
    assert(selectedDelayEngine.GetActiveVoiceCount() == 2);
    assert(selectedDelayEngine.NoteOff(2, 65));
    assert(selectedDelayEngine.GetActiveVoiceCount() == 0);

    // Drain the four PR3 release trajectories before the following PEG
    // register-order assertions, which intentionally inspect the last writes.
    engine.AdvancePitchEnvelope(2400, 48000);
    chordGlobals.EffectSelect = 0;
    assert(engine.SetGlobals(&chordGlobals));
    chordPart.MaxNotes = 2;
    assert(engine.SetPart(0, &chordPart));

    assert(engine.ControllerChannel(0, 2, 127)); // Full breath before the first note.
    // No CC#4 has arrived: the firmware-compatible default foot value is 127.
    assert(engine.NoteOn(0, 60, 100));
    assert(engine.GetActiveVoiceCount() == 1);
    // The engine applies EBS before key-on and refreshes it for live CC#2/CC#4.
    // The test voice uses algorithm 5, where OP1 is a carrier.
    assert(LastRegisterData(sink, 0x78) == 127); // Initial note-on TL write is direct (bit 7 clear).
    assert((LastRegisterData(sink, 0x78) & 0x80) == 0);
    assert(engine.ControllerChannel(0, 4, 0));
    assert((LastRegisterData(sink, 0x78) & 0x7f) == 32); // Live updates select the YM2414 ramp path.
    assert((LastRegisterData(sink, 0x78) & 0x80) != 0);
    assert(engine.ControllerChannel(0, 2, 0));
    assert((LastRegisterData(sink, 0x78) & 0x7f) == 127); // No breath: full BC EGBias attenuation.
    assert(engine.ControllerChannel(0, 2, 127));
    assert((LastRegisterData(sink, 0x78) & 0x7f) == 32);  // Full breath removes BC EGBias.
    assert(engine.ControllerChannel(0, 4, 127));
    assert((LastRegisterData(sink, 0x78) & 0x7f) == 127); // Full foot range attenuates the carrier.
    assert(engine.ControllerChannel(0, 4, 0));
    assert((LastRegisterData(sink, 0x78) & 0x7f) == 32);
    assert(engine.ControllerChannel(0, 2, 0));
    assert((LastRegisterData(sink, 0x78) & 0x7f) == 127);
    const size_t writesBeforePEG = sink.Writes.size();
    engine.AdvancePitchEnvelope(4800, 48000); // 100ms: PR1 segment completes
    assert(sink.Writes.size() >= writesBeforePEG + 2);
    assert(sink.Writes[sink.Writes.size() - 2].Address == 0x28);
    assert(sink.Writes[sink.Writes.size() - 2].Data == 0x50); // 100ms spans PR1 and PR2; PL2 returns to base pitch.
    assert(engine.NoteOn(0, 64, 100));
    assert(engine.GetActiveVoiceCount() == 2);
    engine.AdvancePitchEnvelope(1200, 48000); // Halfway through PR1: interpolated pitch is about +17.27 semitones.
    // The first note has completed its PEG and is held at PL2. Only the
    // second note advances here, so its key-code register is channel 1 (0x29).
    assert(sink.Writes[sink.Writes.size() - 2].Address == 0x29);
    assert(sink.Writes[sink.Writes.size() - 2].Data == 0x6c); // Note 64 + 17 semitones maps to YM2414 key code 0x6c.
    assert(engine.NoteOn(0, 67, 100));
    assert(engine.GetActiveVoiceCount() == 2);
    // MaxNotes=2: the oldest note (60) is replaced on channel 0;
    // the newer note (64) remains on channel 1.
    assert(LastRegisterData(sink, 0x28) == 0x59); // MIDI note 67.
    bool retainedNote64 = false;
    for (size_t i = 0; i < sink.Writes.size(); ++i)
        if (sink.Writes[i].Address == 0x29 && sink.Writes[i].Data == 0x55)
            retainedNote64 = true;
    assert(retainedNote64);

    assert(engine.SetSustain(0, true));
    assert(engine.NoteOff(0, 64));
    assert(engine.GetActiveVoiceCount() == 2);
    assert(engine.SetSustain(0, false));
    assert(engine.GetActiveVoiceCount() == 1);
    engine.AdvancePitchEnvelope(2400, 48000); // PR3 runs after key-off while the amplitude EG releases.
    assert(sink.Writes[sink.Writes.size() - 2].Address == 0x29);
    assert(sink.Writes[sink.Writes.size() - 2].Data == 0x7e); // PL3=99 moves above the YM2414 range; note 95 is the upper key-code limit (0x7e).
    assert(engine.PitchBend(0, 4096));
    assert(engine.AllNotesOff(0));
    assert(engine.GetActiveVoiceCount() == 0);

    // Repeated same-note Note Off events release the oldest matching key-down
    // instance first, then the second instance.
    assert(engine.NoteOn(0, 60, 100));
    assert(engine.NoteOn(0, 60, 100));
    assert(engine.GetActiveVoiceCount() == 2);
    assert(engine.NoteOff(0, 60));
    assert(engine.GetActiveVoiceCount() == 1);
    assert(engine.NoteOff(0, 60));
    assert(engine.GetActiveVoiceCount() == 0);

    // Under the current OldestActive policy, a sustain-latched note still
    // occupies the part budget and can be the oldest victim at MaxNotes.
    assert(engine.SetSustain(0, true));
    assert(engine.NoteOn(0, 60, 100));
    assert(engine.NoteOn(0, 64, 100));
    assert(engine.NoteOff(0, 60));
    assert(engine.GetActiveVoiceCount() == 2); // Sustain keeps note 60 allocated.
    assert(engine.NoteOn(0, 67, 100));
    assert(engine.GetActiveVoiceCount() == 2); // Oldest (latched note 60) was replaced.
    assert(engine.SetSustain(0, false));
    assert(engine.GetActiveVoiceCount() == 2); // The replacement and note 64 are still held.
    assert(engine.AllNotesOff(0));
    assert(engine.GetActiveVoiceCount() == 0);

    // The DX11 PEG spans approximately six octaves around PL=50.
    // Pitch bend is a persistent part controller, so explicitly return it to center.
    assert(engine.PitchBend(0, 0));
    // Clear inactive PEG-release states left by the preceding sustain test so
    // this range assertion observes only the newly started voice.
    assert(engine.LoadVoiceBank(0, voiceBank));
    assert(engine.NoteOn(0, 48, 100));
    engine.AdvancePitchEnvelope(2400, 48000); // PL1=99: about +35 semitones.
    assert(sink.Writes[sink.Writes.size() - 2].Address == 0x28);
    assert(sink.Writes[sink.Writes.size() - 2].Data == 0x6e); // MIDI note 83 maps to YM2414 key code 0x6e.
    assert(engine.AllNotesOff(0));

    voiceBank.Voice[0][70] = 0; // PL1=0: -36 semitones.
    assert(engine.LoadVoiceBank(0, voiceBank));
    assert(engine.NoteOn(0, 48, 100));
    engine.AdvancePitchEnvelope(2400, 48000);
    assert(sink.Writes[sink.Writes.size() - 2].Address == 0x28);
    assert(sink.Writes[sink.Writes.size() - 2].Data == 0x10); // MIDI note 12.
    assert(engine.AllNotesOff(0));
    voiceBank.Voice[0][70] = 99;

    assert(engine.ControllerChannel(0, 32, 1));
    assert(engine.ProgramChangeChannel(0, 3));
    assert(engine.GetPart(0, &part));
    assert(part.VoiceNumberMSB == 0 && part.VoiceNumber == 35);
    assert(engine.ControllerChannel(0, 32, 0));
    assert(engine.ProgramChangeChannel(0, 0));
    assert(engine.NoteOnChannel(0, 72, 96));
    assert(engine.GetActiveVoiceCount() == 1);
    assert(!engine.NoteOnChannel(1, 72, 96));
    assert(engine.ControllerChannel(0, 7, 64));
    assert(engine.ControllerChannel(0, 11, 96));
    assert(engine.PitchBendChannel(0, -2048));
    assert(engine.NoteOffChannel(0, 72));
    assert(engine.GetActiveVoiceCount() == 0);

    CTX81ZSysEx::TPerformanceBank performanceBank = {};
    uint8_t pmem[CTX81ZPerformance::PerformanceMemorySize];
    assert(performance.ExportPMEM(pmem));
    for (unsigned i = 0; i < 32; ++i)
        memcpy(performanceBank.Performance[i], pmem, sizeof(pmem));
    assert(engine.LoadPerformanceBank(performanceBank));
    assert(engine.SetPerformance(0));
    uint8_t selectedPartVced[CTX81ZVoice::VCEDSize];
    assert(engine.ExportVoiceForPart(0, selectedPartVced));
    assert(memcmp(selectedPartVced + 77, "TESTVOICE ", 10) == 0);

    uint8_t parameter = 0;
    assert(engine.GetVoiceOperatorParameter(0, 0, 9, &parameter));
    assert(engine.SetVoiceOperatorParameter(0, 0, 9, parameter));
    assert(!engine.GetVoiceOperatorParameter(0, 4, 9, &parameter));
    assert(!engine.SetVoiceOperatorParameter(0, 4, 9, parameter));
    assert(engine.GetVoiceGlobalParameter(0, 1, &parameter));
    assert(engine.SetVoiceGlobalParameter(0, 1, parameter));
    assert(!engine.GetVoiceGlobalParameter(0, 255, &parameter));
    assert(!engine.SetVoiceGlobalParameter(0, 255, parameter));

    char partVoiceName[11];
    assert(engine.GetVoiceNameForPart(0, partVoiceName));
    assert(strcmp(partVoiceName, "TESTVOICE ") == 0);
    assert(engine.SetVoiceNameForPart(0, "RENAMED   "));
    assert(engine.GetVoiceNameForPart(0, partVoiceName));
    assert(strcmp(partVoiceName, "RENAMED   ") == 0);
    assert(engine.ExportVoiceForPart(0, selectedPartVced));
    assert(memcmp(selectedPartVced + 77, "RENAMED   ", 10) == 0);

    uint8_t vced[CTX81ZVoice::VCEDSize] = {0};
    for (unsigned op = 0; op < 4; ++op)
    {
        uint8_t *p = vced + op * 13;
        p[0] = 10; p[1] = 11; p[2] = 12; p[3] = 13; p[4] = 14;
        p[5] = 50; p[6] = 2; p[7] = 3; p[8] = 1; p[9] = 4;
        p[10] = 88; p[11] = 45; p[12] = 4;
    }
    vced[52] = 5; vced[53] = 5; vced[54] = 44; vced[55] = 55;
    vced[56] = 66; vced[57] = 77; vced[58] = 1; vced[59] = 1;
    vced[60] = 3; vced[61] = 1; vced[62] = 24; vced[63] = 1;
    vced[64] = 2; vced[65] = 1; vced[66] = 33; vced[67] = 34;
    vced[68] = 1; vced[69] = 1; vced[70] = 1;
    vced[71] = 35; vced[72] = 36; vced[73] = 37; vced[74] = 38;
    vced[75] = 39; vced[76] = 40;
    memcpy(vced + 77, "EDITVOICE ", 10);
    assert(engine.LoadVoiceEdit(vced));
    uint8_t exportedVced[CTX81ZVoice::VCEDSize];
    assert(engine.ExportVoiceEdit(exportedVced));
    assert(memcmp(vced, exportedVced, sizeof(vced)) == 0);

    uint8_t aced[CTX81ZVoice::ACEDSize] = {0};
    for (unsigned op = 0; op < 4; ++op)
    {
        aced[op * 5] = 1; aced[op * 5 + 1] = 3; aced[op * 5 + 2] = 4;
        aced[op * 5 + 3] = 5; aced[op * 5 + 4] = 2;
    }
    aced[20] = 7; aced[21] = 88; aced[22] = 44;
    assert(engine.LoadAdditionalVoiceEdit(aced));
    uint8_t exportedAced[CTX81ZVoice::ACEDSize];
    assert(engine.ExportAdditionalVoiceEdit(exportedAced));
    assert(memcmp(aced, exportedAced, sizeof(aced)) == 0);

    const uint8_t aced2[CTX81ZSysEx::AdditionalVoiceEdit2Size] = {40, 41, 50, 42, 1, 0, 1, 0, 9, 0};
    assert(engine.LoadAdditionalVoiceEdit2(aced2));
    uint8_t exportedAced2[CTX81ZSysEx::AdditionalVoiceEdit2Size];
    assert(engine.ExportAdditionalVoiceEdit2(exportedAced2));
    assert(memcmp(aced2, exportedAced2, 9) == 0 && exportedAced2[9] == 0);
    const uint8_t aced3[CTX81ZSysEx::AdditionalVoiceEdit3Size] = {12, 50, 90, 1, 75, 88, 77};
    assert(engine.LoadAdditionalVoiceEdit3(aced3));
    uint8_t exportedAced3[CTX81ZSysEx::AdditionalVoiceEdit3Size];
    assert(engine.ExportAdditionalVoiceEdit3(exportedAced3));
    assert(memcmp(aced3, exportedAced3, 7) == 0);
    assert(engine.StoreEditBufferVoice(0, 1));
    char name[11];
    assert(engine.GetVoiceName(1, name));
    assert(strcmp(name, "EDITVOICE ") == 0);
    // Four-chip shared allocator: all eight parts can use the common 32-note pool.
    CTestSink chipSinks[CTX81ZEngine::ChipCount];
    CTX81ZRegisterSink *chipSinkPtrs[CTX81ZEngine::ChipCount];
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
        chipSinkPtrs[chip] = &chipSinks[chip];
    CTX81ZEngine polyEngine(chipSinkPtrs);
    assert(polyEngine.LoadVoiceBank(0, voiceBank));
    CTX81ZPerformance polyPerformance;
    for (unsigned p = 0; p < CTX81ZPerformance::PartCount; ++p)
    {
        assert(polyPerformance.GetPart(p, &part));
        part.MaxNotes = 4;
        part.VoiceNumberMSB = 0; part.VoiceNumber = 0;
        part.ReceiveChannel = static_cast<uint8_t>(p);
        part.LowNote = 0; part.HighNote = 127;
        part.Detune = 7; part.NoteShift = 24; part.Volume = 99;
        part.OutputAssign = 3; part.LFOSelect = 0; part.MicroTuneEnable = 0;
        assert(polyPerformance.SetPart(p, &part));
    }
    assert(polyPerformance.HasValidVoiceBudget());
    assert(polyPerformance.ExportPCED(pced));
    assert(polyEngine.LoadPerformanceEdit(pced));
    for (unsigned p = 0; p < CTX81ZPerformance::PartCount; ++p)
        for (unsigned n = 0; n < 4; ++n)
            assert(polyEngine.NoteOn(p, static_cast<uint8_t>(24 + p * 12 + n), 100));
    assert(polyEngine.GetActiveVoiceCount() == 32);
    assert(polyEngine.GetActiveChipCount() == CTX81ZEngine::ChipCount);
    for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
    {
        bool sawKeyOn = false;
        for (size_t i = 0; i < chipSinks[chip].Writes.size(); ++i)
            if (chipSinks[chip].Writes[i].Address == 0x08
                && chipSinks[chip].Writes[i].Data >= 0x78
                && chipSinks[chip].Writes[i].Data <= 0x7f)
                sawKeyOn = true;
        assert(sawKeyOn);
    }
    assert(polyEngine.NoteOn(0, 100, 100)); // Part 0 is at MaxNotes=4, so its oldest note is stolen.
    assert(polyEngine.GetActiveVoiceCount() == 32);
    // The first slot on chip 0 now carries note 100 (clamped to YM2414 note 95),
    // while channel 1 still carries the second note assigned to that chip.
    uint8_t chip0Channel0Key = 0, chip0Channel1Key = 0;
    for (size_t i = 0; i < chipSinks[0].Writes.size(); ++i)
    {
        if (chipSinks[0].Writes[i].Address == 0x28) chip0Channel0Key = chipSinks[0].Writes[i].Data;
        if (chipSinks[0].Writes[i].Address == 0x29) chip0Channel1Key = chipSinks[0].Writes[i].Data;
    }
    assert(chip0Channel0Key == 0x7e);
    assert(chip0Channel1Key == 0x21); // MIDI note 25 remains allocated.
    for (unsigned p = 0; p < CTX81ZPerformance::PartCount; ++p)
        assert(polyEngine.AllNotesOff(p));
    assert(polyEngine.GetActiveVoiceCount() == 0);

    // Poly mode uses Full-time portamento between successive notes. At the
    // documented maximum setting, a 12-semitone interval takes about 10 s
    // under the provisional linear-in-log-pitch time model.
    CTestSink portaSink;
    CTX81ZEngine portaEngine(&portaSink);
    CTX81ZSysEx::TVoiceBank portaBank = {};
    MakeVoice(portaBank.Voice[0]);
    portaBank.Voice[0][48] = 0x02; // Poly, portamento enabled.
    portaBank.Voice[0][49] = 99;
    portaBank.Voice[0][67] = 99; portaBank.Voice[0][68] = 99;
    portaBank.Voice[0][69] = 99;
    portaBank.Voice[0][70] = 50; portaBank.Voice[0][71] = 50;
    portaBank.Voice[0][72] = 50;
    assert(portaEngine.LoadVoiceBank(0, portaBank));
    CTX81ZPerformance portaPerformance;
    for (unsigned p = 1; p < 8; ++p)
    {
        assert(portaPerformance.GetPart(p, &part));
        part.MaxNotes = 0;
        assert(portaPerformance.SetPart(p, &part));
    }
    assert(portaPerformance.GetPart(0, &part));
    part.MaxNotes = 2; part.VoiceNumberMSB = 0; part.VoiceNumber = 0;
    part.ReceiveChannel = 0; part.LowNote = 0; part.HighNote = 127;
    part.Detune = 7; part.NoteShift = 24; part.Volume = 99;
    part.OutputAssign = 3; part.LFOSelect = 0; part.MicroTuneEnable = 0;
    assert(portaPerformance.SetPart(0, &part));
    assert(portaPerformance.ExportPCED(pced));
    assert(portaEngine.LoadPerformanceEdit(pced));
    assert(portaEngine.NoteOn(0, 60, 100));
    assert(portaEngine.NoteOn(0, 72, 100));
    assert(LastRegisterData(portaSink, 0x29) == 0x50); // Starts at previous note 60.
    portaEngine.AdvancePitchEnvelope(240000, 48000);
    assert(LastRegisterData(portaSink, 0x29) == 0x58); // Halfway: note 66.
    portaEngine.AdvancePitchEnvelope(240000, 48000);
    assert(LastRegisterData(portaSink, 0x29) == 0x60); // Reaches target note 72.

    // MIDI CC65 overrides the voice's Portamento Enable for subsequent notes,
    // including enabling glide when the voice-level switch is off.
    portaBank.Voice[0][48] = 0x00; // Poly, voice-level portamento disabled.
    assert(portaEngine.LoadVoiceBank(0, portaBank));
    assert(portaEngine.ControllerChannel(0, 65, 0));
    assert(portaEngine.NoteOn(0, 60, 100));
    assert(portaEngine.NoteOn(0, 72, 100));
    assert(LastRegisterData(portaSink, 0x29) == 0x60); // CC65 off: immediate target pitch.
    assert(portaEngine.AllNotesOff(0));
    assert(portaEngine.ControllerChannel(0, 65, 127));
    assert(portaEngine.NoteOn(0, 60, 100));
    assert(portaEngine.NoteOn(0, 72, 100));
    assert(LastRegisterData(portaSink, 0x29) == 0x50); // CC65 on: glide begins at note 60.

    // Mono Fingered mode glides only while a previous physical key remains
    // down. A sustain-only/released note is not considered physically held.
    CTestSink fingeredSink;
    CTX81ZEngine fingeredEngine(&fingeredSink);
    portaBank.Voice[0][48] = 0x02; // Voice bit is Poly; performance AssignMode selects Mono.
    assert(fingeredEngine.LoadVoiceBank(0, portaBank));
    CTX81ZPerformance fingeredPerformance = portaPerformance;
    CTX81ZPerformance::TGlobals fingeredGlobals;
    assert(fingeredPerformance.GetGlobals(&fingeredGlobals));
    fingeredGlobals.AssignMode = 1;
    assert(fingeredPerformance.SetGlobals(&fingeredGlobals));
    assert(fingeredPerformance.ExportPCED(pced));
    assert(fingeredEngine.LoadPerformanceEdit(pced));
    assert(fingeredEngine.NoteOn(0, 60, 100));
    assert(fingeredEngine.NoteOff(0, 60));
    assert(fingeredEngine.NoteOn(0, 72, 100));
    assert(LastRegisterData(fingeredSink, 0x28) == 0x60); // No glide after key release.
    assert(fingeredEngine.NoteOn(0, 60, 100));
    assert(LastRegisterData(fingeredSink, 0x28) == 0x60); // Mono reuses channel 0; Fingered glide starts at 72.

    // SoundingNotes lets a sustain-latched note satisfy Fingered overlap.
    // The default PhysicalKeysOnly policy above deliberately does not.
    CTestSink soundingFingeredSink;
    CTX81ZEngine soundingFingeredEngine(&soundingFingeredSink);
    assert(soundingFingeredEngine.SetFingeredPortamentoUses(CTX81ZEngine::FingeredSoundingNotes));
    // With the default IncludeSustainedNotes priority, the latched C4 remains
    // the sounding mono note and satisfies Fingered overlap.
    portaBank.Voice[0][48] = 0x06; // Enable sustain and portamento; performance selects Mono.
    assert(soundingFingeredEngine.LoadVoiceBank(0, portaBank));
    assert(soundingFingeredEngine.LoadPerformanceEdit(pced));
    assert(soundingFingeredEngine.SetSustain(0, true));
    assert(soundingFingeredEngine.NoteOn(0, 60, 100));
    assert(soundingFingeredEngine.NoteOff(0, 60)); // C4 remains sounding under sustain.
    assert(soundingFingeredEngine.NoteOn(0, 72, 100));
    assert(LastRegisterData(soundingFingeredSink, 0x28) == 0x50); // Glide starts at latched C4.
    assert(soundingFingeredEngine.SetSustain(0, false));
    assert(soundingFingeredEngine.AllNotesOff(0));

    // The policies are distinct: when mono priority excludes sustained notes,
    // the latched C4 is no longer the sounding note and cannot be a glide origin.
    CTestSink fingeredPrioritySink;
    CTX81ZEngine fingeredPriorityEngine(&fingeredPrioritySink);
    assert(fingeredPriorityEngine.SetFingeredPortamentoUses(CTX81ZEngine::FingeredSoundingNotes));
    assert(fingeredPriorityEngine.SetSustainNotePriority(CTX81ZEngine::PhysicalKeysOnly));
    assert(fingeredPriorityEngine.LoadVoiceBank(0, portaBank));
    assert(fingeredPriorityEngine.LoadPerformanceEdit(pced));
    assert(fingeredPriorityEngine.SetSustain(0, true));
    assert(fingeredPriorityEngine.NoteOn(0, 60, 100));
    assert(fingeredPriorityEngine.NoteOff(0, 60));
    assert(fingeredPriorityEngine.NoteOn(0, 72, 100));
    assert(LastRegisterData(fingeredPrioritySink, 0x28) == 0x60); // Immediate target; C4 is not sounding.
    assert(fingeredPriorityEngine.SetSustain(0, false));
    assert(fingeredPriorityEngine.AllNotesOff(0));

    // True mono priority: one chip channel sounds the newest key and
    // restores the previous still-held key as notes are released.
    CTestSink monoSink;
    CTX81ZEngine monoEngine(&monoSink);
    portaBank.Voice[0][48] = 0x0d; // Mono mode + sustain enabled; portamento and chorus disabled.
    assert(monoEngine.LoadVoiceBank(0, portaBank));
    CTX81ZPerformance monoPerformance = portaPerformance;
    CTX81ZPerformance::TGlobals monoGlobals;
    assert(monoPerformance.GetGlobals(&monoGlobals));
    monoGlobals.AssignMode = 1;
    assert(monoPerformance.SetGlobals(&monoGlobals));
    assert(monoPerformance.GetPart(0, &part));
    part.MaxNotes = 5;
    assert(monoPerformance.SetPart(0, &part));
    assert(monoPerformance.ExportPCED(pced));
    assert(monoEngine.LoadPerformanceEdit(pced));
    assert(monoEngine.NoteOn(0, 60, 90));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(monoSink, 0x28) == 0x50);
    assert(monoEngine.NoteOn(0, 64, 100));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(monoSink, 0x28) == 0x55);
    assert(monoEngine.NoteOn(0, 67, 110));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(monoSink, 0x28) == 0x59);
    assert(monoEngine.NoteOff(0, 67));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(monoSink, 0x28) == 0x55); // Restore E4 (MIDI 64 maps to YM2414 key code 0x55).
    assert(monoEngine.NoteOff(0, 64));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(monoSink, 0x28) == 0x50); // Restore C4.
    assert(monoEngine.NoteOff(0, 60));
    assert(monoEngine.GetActiveVoiceCount() == 0);

    // Repeated pitches have independent stack identities: releasing the older
    // instance must not disturb the newer instance that is currently sounding.
    assert(monoEngine.NoteOn(0, 60, 80));
    assert(monoEngine.NoteOn(0, 60, 120));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(monoEngine.NoteOff(0, 60));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(monoEngine.NoteOff(0, 60));
    assert(monoEngine.GetActiveVoiceCount() == 0);
    // Sustain-latched notes remain eligible for restoration until the
    // pedal is lifted; lifting it removes the latched entry and restores a
    // still-physically-held earlier key.
    assert(monoEngine.SetSustain(0, true));
    assert(monoEngine.NoteOn(0, 60, 90));
    assert(monoEngine.NoteOn(0, 64, 100));
    assert(monoEngine.NoteOff(0, 64));
    assert(monoEngine.NoteOn(0, 67, 110));
    assert(monoEngine.NoteOff(0, 67));
    assert(LastRegisterData(monoSink, 0x28) == 0x59); // G4 is also sustain-latched and remains the newest eligible note.
    assert(monoEngine.SetSustain(0, false));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(monoSink, 0x28) == 0x50); // Pedal release clears both latched notes and restores held C4.
    assert(monoEngine.NoteOff(0, 60));
    assert(monoEngine.GetActiveVoiceCount() == 0);

    // PhysicalKeysOnly excludes sustain-latched entries from mono priority.
    // Releasing the newest key immediately restores the previous held key,
    // even though the released note remains latched by the sustain pedal.
    CTestSink physicalPrioritySink;
    CTX81ZEngine physicalPriorityEngine(&physicalPrioritySink);
    assert(physicalPriorityEngine.SetSustainNotePriority(CTX81ZEngine::PhysicalKeysOnly));
    assert(physicalPriorityEngine.LoadVoiceBank(0, portaBank));
    assert(physicalPriorityEngine.LoadPerformanceEdit(pced));
    // Use the mono voice and performance configuration already prepared above.
    assert(physicalPriorityEngine.NoteOn(0, 60, 90));
    assert(physicalPriorityEngine.NoteOn(0, 64, 100));
    assert(physicalPriorityEngine.SetSustain(0, true));
    assert(physicalPriorityEngine.NoteOff(0, 64));
    assert(physicalPriorityEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(physicalPrioritySink, 0x28) == 0x50);
    assert(physicalPriorityEngine.SetSustain(0, false));
    assert(physicalPriorityEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(physicalPrioritySink, 0x28) == 0x50);
    assert(physicalPriorityEngine.NoteOff(0, 60));
    assert(physicalPriorityEngine.GetActiveVoiceCount() == 0);

    // The stack is bounded to five entries; the oldest remembered note is
    // discarded when a sixth key is pressed.
    for (unsigned n = 60; n < 65; ++n) assert(monoEngine.NoteOn(0, static_cast<uint8_t>(n), 100));
    assert(monoEngine.GetActiveVoiceCount() == 1);
    assert(monoEngine.NoteOn(0, 65, 100));
    assert(monoEngine.NoteOff(0, 65));
    assert(LastRegisterData(monoSink, 0x28) == 0x55); // Newest retained note 64.
    assert(monoEngine.NoteOff(0, 64));
    assert(LastRegisterData(monoSink, 0x28) == 0x54);
    assert(monoEngine.AllNotesOff(0));
    assert(monoEngine.GetActiveVoiceCount() == 0);

    // Voice-level Mono Mode must work independently of the performance-wide
    // Assign Mode. This catches regressions where only AssignMode selects the
    // mono note stack.
    CTestSink voiceMonoSink;
    CTX81ZEngine voiceMonoEngine(&voiceMonoSink);
    portaBank.Voice[0][48] = 0x0d; // Voice Mono Mode; performance AssignMode remains Poly.
    assert(voiceMonoEngine.LoadVoiceBank(0, portaBank));
    uint8_t voiceMonoPced[CTX81ZPerformance::DataSize];
    assert(portaPerformance.ExportPCED(voiceMonoPced));
    assert(voiceMonoEngine.LoadPerformanceEdit(voiceMonoPced));
    assert(voiceMonoEngine.NoteOn(0, 60, 90));
    assert(voiceMonoEngine.NoteOn(0, 64, 100));
    assert(voiceMonoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(voiceMonoSink, 0x28) == 0x55);
    assert(voiceMonoEngine.NoteOff(0, 64));
    assert(voiceMonoEngine.GetActiveVoiceCount() == 1);
    assert(LastRegisterData(voiceMonoSink, 0x28) == 0x50); // Restore C4.
    assert(voiceMonoEngine.NoteOff(0, 60));
    assert(voiceMonoEngine.GetActiveVoiceCount() == 0);

    // Changing a part's voice must terminate notes using the old voice.
    // In mono mode it must also discard the old note stack, otherwise a later
    // NoteOff is routed through the new voice mode and can leave the old slot
    // sounding forever.
    CTestSink voiceChangeSink;
    CTX81ZEngine voiceChangeEngine(&voiceChangeSink);
    MakeVoice(portaBank.Voice[1]);
    portaBank.Voice[1][48] = 0x0d; // Keep voice 1 in Mono Mode as well.
    assert(voiceChangeEngine.LoadVoiceBank(0, portaBank));
    assert(portaPerformance.ExportPCED(voiceMonoPced));
    assert(voiceChangeEngine.LoadPerformanceEdit(voiceMonoPced));
    assert(voiceChangeEngine.NoteOn(0, 60, 100));
    assert(voiceChangeEngine.GetActiveVoiceCount() == 1);
    assert(voiceChangeEngine.GetPart(0, &part));
    part.VoiceNumberMSB = 0;
    part.VoiceNumber = 1;
    assert(voiceChangeEngine.SetPart(0, &part));
    assert(voiceChangeEngine.GetActiveVoiceCount() == 0);
    assert(!voiceChangeEngine.NoteOff(0, 60));


    // Renaming a voice changes no synthesis parameter. A name-only edit must
    // leave an already sounding mono note intact and normally releasable.
    CTestSink renameSink;
    CTX81ZEngine renameEngine(&renameSink);
    portaBank.Voice[0][48] = 0x0d; // Mono mode.
    assert(renameEngine.LoadVoiceBank(0, portaBank));
    assert(portaPerformance.ExportPCED(voiceMonoPced));
    assert(renameEngine.LoadPerformanceEdit(voiceMonoPced));
    assert(renameEngine.NoteOn(0, 60, 100));
    assert(renameEngine.GetActiveVoiceCount() == 1);
    assert(renameEngine.SetVoiceNameForPart(0, "RENAMED"));
    assert(renameEngine.GetActiveVoiceCount() == 1);
    assert(renameEngine.NoteOff(0, 60));
    assert(renameEngine.GetActiveVoiceCount() == 0);


    // Editing synthesis parameters ends notes that were started with the old
    // parameter set and clears mono note history. This applies to both
    // operator and global voice edits.
    CTestSink operatorEditSink;
    CTX81ZEngine operatorEditEngine(&operatorEditSink);
    portaBank.Voice[0][48] = 0x0d;
    assert(operatorEditEngine.LoadVoiceBank(0, portaBank));
    assert(operatorEditEngine.LoadPerformanceEdit(voiceMonoPced));
    assert(operatorEditEngine.NoteOn(0, 60, 100));
    assert(operatorEditEngine.GetActiveVoiceCount() == 1);
    assert(operatorEditEngine.SetVoiceOperatorParameter(0, 0, 0, 12));
    assert(operatorEditEngine.GetActiveVoiceCount() == 0);
    assert(!operatorEditEngine.NoteOff(0, 60));

    // OP_ENABLE is a live UI state: toggling an operator immediately updates
    // the corresponding TL register for already-sounding voices and affects
    // subsequent notes without changing the stored voice image.
    CTestSink operatorEnableSink;
    CTX81ZEngine operatorEnableEngine(&operatorEnableSink);
    CTX81ZSysEx::TVoiceBank operatorEnableBank = portaBank;
    for (unsigned op = 0; op < 4; ++op)
    {
        const unsigned rawOperatorOffset = (3 - op) * 10;
        operatorEnableBank.Voice[0][rawOperatorOffset + 6] = 0;
        operatorEnableBank.Voice[0][rawOperatorOffset + 7] = 99;
    }
    assert(operatorEnableEngine.LoadVoiceBank(0, operatorEnableBank));
    assert(operatorEnableEngine.LoadPerformanceEdit(voiceMonoPced));
    assert(operatorEnableEngine.NoteOn(0, 60, 100));
    const int operatorEnableChannel = FindTLChannel(operatorEnableSink);
    assert(operatorEnableChannel >= 0);
    const uint8_t operator1TL = static_cast<uint8_t>(0x60 + operatorEnableChannel);
    assert(LastRegisterData(operatorEnableSink, operator1TL) < 127);
    assert(operatorEnableEngine.SetOperatorEnabled(0, false));
    assert(LastRegisterData(operatorEnableSink, operator1TL) == 127);
    assert(operatorEnableEngine.SetOperatorEnabled(0, true));
    assert(LastRegisterData(operatorEnableSink, operator1TL) < 127);
    assert(operatorEnableEngine.SetOperatorEnableMask(0x0E));
    assert(LastRegisterData(operatorEnableSink, operator1TL) == 127);
    assert(operatorEnableEngine.SetOperatorEnableMask(0x0F));
    assert(LastRegisterData(operatorEnableSink, operator1TL) < 127);
    assert(operatorEnableEngine.NoteOff(0, 60));

    CTestSink globalEditSink;
    CTX81ZEngine globalEditEngine(&globalEditSink);
    assert(globalEditEngine.LoadVoiceBank(0, portaBank));
    assert(globalEditEngine.LoadPerformanceEdit(voiceMonoPced));
    assert(globalEditEngine.NoteOn(0, 60, 100));
    assert(globalEditEngine.GetActiveVoiceCount() == 1);
    assert(globalEditEngine.SetVoiceGlobalParameter(0, 3, 20));
    assert(globalEditEngine.GetActiveVoiceCount() == 0);
    assert(!globalEditEngine.NoteOff(0, 60));

    // Voice-bank edits affect every performance part that references the
    // edited voice, not just the part through which the edit was initiated.
    CTX81ZPerformance sharedVoicePerformance = portaPerformance;
    assert(sharedVoicePerformance.GetPart(1, &part));
    part.MaxNotes = 2;
    part.VoiceNumberMSB = 0; part.VoiceNumber = 0;
    part.ReceiveChannel = 1;
    assert(sharedVoicePerformance.SetPart(1, &part));
    assert(sharedVoicePerformance.ExportPCED(pced));

    CTestSink sharedOperatorSink;
    CTX81ZEngine sharedOperatorEngine(&sharedOperatorSink);
    portaBank.Voice[0][48] = 0x0d; // Mono mode, shared by both parts.
    assert(sharedOperatorEngine.LoadVoiceBank(0, portaBank));
    assert(sharedOperatorEngine.LoadPerformanceEdit(pced));
    assert(sharedOperatorEngine.NoteOn(0, 60, 100));
    assert(sharedOperatorEngine.NoteOn(1, 64, 100));
    assert(sharedOperatorEngine.GetActiveVoiceCount() == 2);
    // Move part 1 into the software PEG release phase. It is no longer an
    // active key, but its pitch state must also be cleared by the shared edit.
    assert(sharedOperatorEngine.NoteOff(1, 64));
    assert(sharedOperatorEngine.GetActiveVoiceCount() == 1);
    assert(sharedOperatorEngine.SetVoiceOperatorParameter(0, 0, 0, 13));
    assert(sharedOperatorEngine.GetActiveVoiceCount() == 0);
    assert(!sharedOperatorEngine.NoteOff(1, 64));
    const size_t writesAfterSharedEdit = sharedOperatorSink.Writes.size();
    sharedOperatorEngine.AdvancePitchEnvelope(2400, 48000);
    assert(sharedOperatorSink.Writes.size() == writesAfterSharedEdit);

    CTestSink sharedGlobalSink;
    CTX81ZEngine sharedGlobalEngine(&sharedGlobalSink);
    assert(sharedGlobalEngine.LoadVoiceBank(0, portaBank));
    assert(sharedGlobalEngine.LoadPerformanceEdit(pced));
    assert(sharedGlobalEngine.NoteOn(0, 60, 100));
    assert(sharedGlobalEngine.NoteOn(1, 64, 100));
    assert(sharedGlobalEngine.GetActiveVoiceCount() == 2);
    assert(sharedGlobalEngine.SetVoiceGlobalParameter(0, 3, 21));
    assert(sharedGlobalEngine.GetActiveVoiceCount() == 0);
    assert(!sharedGlobalEngine.NoteOff(1, 64));

    CTestSink sharedStoreSink;
    CTX81ZEngine sharedStoreEngine(&sharedStoreSink);
    assert(sharedStoreEngine.LoadVoiceBank(0, portaBank));
    assert(sharedStoreEngine.LoadPerformanceEdit(pced));
    assert(sharedStoreEngine.NoteOn(0, 60, 100));
    assert(sharedStoreEngine.NoteOn(1, 64, 100));
    assert(sharedStoreEngine.GetActiveVoiceCount() == 2);
    // Part 1 enters the software PEG release phase before the shared voice
    // is replaced. The store must clear this state as well as active notes.
    assert(sharedStoreEngine.NoteOff(1, 64));
    assert(sharedStoreEngine.GetActiveVoiceCount() == 1);
    assert(sharedStoreEngine.LoadVoiceEdit(vced));
    assert(sharedStoreEngine.StoreEditBufferVoice(0, 0));
    assert(sharedStoreEngine.GetActiveVoiceCount() == 0);
    assert(!sharedStoreEngine.NoteOff(1, 64));
    const size_t writesAfterSharedStore = sharedStoreSink.Writes.size();
    sharedStoreEngine.AdvancePitchEnvelope(2400, 48000);
    assert(sharedStoreSink.Writes.size() == writesAfterSharedStore);

    // CC123 lets a keyed-off pitch envelope finish; CC120 must silence it
    // immediately and prevent subsequent software PEG register writes.
    CTestSink allSoundOffSink;
    CTX81ZEngine allSoundOffEngine(&allSoundOffSink);
    assert(allSoundOffEngine.LoadVoiceBank(0, portaBank));
    assert(allSoundOffEngine.LoadPerformanceEdit(pced));
    assert(allSoundOffEngine.NoteOn(0, 60, 100));
    assert(allSoundOffEngine.NoteOff(0, 60));
    const size_t writesBeforeAllSoundOff = allSoundOffSink.Writes.size();
    assert(allSoundOffEngine.SetController(0, 120, 0));
    const size_t writesAfterAllSoundOff = allSoundOffSink.Writes.size();
    assert(writesAfterAllSoundOff >= writesBeforeAllSoundOff + 5);
    // Four operators are forced to maximum attenuation, then the channel is keyed off.
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 5].Address == 0x78);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 5].Data == 127);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 4].Address == 0x70);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 4].Data == 127);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 3].Address == 0x68);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 3].Data == 127);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 2].Address == 0x60);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 2].Data == 127);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 1].Address == 0x08);
    assert(allSoundOffSink.Writes[writesAfterAllSoundOff - 1].Data == 0);
    allSoundOffEngine.AdvancePitchEnvelope(2400, 48000);
    assert(allSoundOffSink.Writes.size() == writesAfterAllSoundOff);

    // The actual MIDI channel-routing path must give CC120 the same immediate
    // mute semantics as the direct per-part controller API.
    CTestSink channelAllSoundOffSink;
    CTX81ZEngine channelAllSoundOffEngine(&channelAllSoundOffSink);
    assert(channelAllSoundOffEngine.LoadVoiceBank(0, portaBank));
    assert(channelAllSoundOffEngine.LoadPerformanceEdit(pced));
    assert(channelAllSoundOffEngine.NoteOnChannel(0, 60, 100));
    assert(channelAllSoundOffEngine.NoteOffChannel(0, 60));
    const size_t writesBeforeChannelAllSoundOff = channelAllSoundOffSink.Writes.size();
    assert(channelAllSoundOffEngine.ControllerChannel(0, 120, 0));
    const size_t writesAfterChannelAllSoundOff = channelAllSoundOffSink.Writes.size();
    assert(writesAfterChannelAllSoundOff >= writesBeforeChannelAllSoundOff + 5);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 5].Address == 0x78);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 5].Data == 127);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 4].Address == 0x70);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 4].Data == 127);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 3].Address == 0x68);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 3].Data == 127);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 2].Address == 0x60);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 2].Data == 127);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 1].Address == 0x08);
    assert(channelAllSoundOffSink.Writes[writesAfterChannelAllSoundOff - 1].Data == 0);
    channelAllSoundOffEngine.AdvancePitchEnvelope(2400, 48000);
    assert(channelAllSoundOffSink.Writes.size() == writesAfterChannelAllSoundOff);

    // TX81Z system controller routing: G1-G16 broadcasts a selected
    // controller channel to every enabled Performance part. A.Touch->BC
    // substitutes channel pressure for CC#2 and suppresses ordinary CC#2.
    CTestSink routingSink;
    CTX81ZEngine routingEngine(&routingSink);
    assert(routingEngine.LoadVoiceBank(0, voiceBank));
    CTX81ZPerformance routingPerformance = performance;
    CTX81ZPerformance::TPart routingPart;
    assert(routingPerformance.GetPart(1, &routingPart));
    routingPart.MaxNotes = 1;
    routingPart.VoiceNumberMSB = 0;
    routingPart.VoiceNumber = 0;
    routingPart.ReceiveChannel = 1;
    routingPart.LowNote = 0;
    routingPart.HighNote = 127;
    routingPart.OutputAssign = 3;
    assert(routingPerformance.SetPart(1, &routingPart));
    uint8_t routingPced[CTX81ZPerformance::DataSize];
    assert(routingPerformance.ExportPCED(routingPced));
    assert(routingEngine.LoadPerformanceEdit(routingPced));
    assert(routingEngine.SetControllerChangeMode(CTX81ZEngine::ControllerChangeGlobal, 15));
    assert(routingEngine.SetAftertouchToBreath(true));
    assert(routingEngine.ControllerChannel(0, 4, 0));
    assert(routingEngine.ControllerChannel(1, 4, 0));
    assert(routingEngine.NoteOnChannel(0, 60, 100));
    assert(routingEngine.NoteOnChannel(1, 64, 100));
    assert(routingEngine.GetActiveVoiceCount() == 2);
    const uint8_t part0DryLevel = LastRegisterData(routingSink, 0x78);
    const uint8_t part1DryLevel = LastRegisterData(routingSink, 0x79);
    assert(routingEngine.ControllerChannel(15, 2, 127)); // Ignored while A.Touch->BC is on.
    assert(LastRegisterData(routingSink, 0x78) == part0DryLevel);
    assert(LastRegisterData(routingSink, 0x79) == part1DryLevel);
    assert(routingEngine.ControllerChannel(15, 0xd0, 127)); // Global aftertouch becomes global breath.
    assert((LastRegisterData(routingSink, 0x78) & 0x7f) == 32);
    assert((LastRegisterData(routingSink, 0x79) & 0x7f) == 32);
    assert((LastRegisterData(routingSink, 0x78) & 0x80) != 0);
    assert((LastRegisterData(routingSink, 0x79) & 0x80) != 0);

    // Pitch Bend has its own System Setup routing switch, independent of CC routing.
    assert(routingEngine.SetPitchBendMode(CTX81ZEngine::ControllerChangeGlobal, 15));
    assert(routingEngine.PitchBendChannel(15, -1024)); // Global channel reaches both parts.
    assert(!routingEngine.PitchBendChannel(14, -1024));
    assert(routingEngine.SetPitchBendMode(CTX81ZEngine::ControllerChangeNormal));
    assert(routingEngine.PitchBendChannel(0, 1024));
    assert(!routingEngine.PitchBendChannel(15, 1024));
    assert(routingEngine.SetPitchBendMode(CTX81ZEngine::ControllerChangeOff));
    assert(!routingEngine.PitchBendChannel(0, 0));
    assert(routingEngine.SetPitchBendMode(CTX81ZEngine::ControllerChangeNormal));

    // Normal mode routes CCs only to parts whose receive channel matches.
    assert(routingEngine.SetAftertouchToBreath(false));
    assert(routingEngine.SetControllerChangeMode(CTX81ZEngine::ControllerChangeNormal));
    assert(routingEngine.ControllerChannel(0, 2, 0));
    assert((LastRegisterData(routingSink, 0x78) & 0x7f) == 127);
    assert((LastRegisterData(routingSink, 0x79) & 0x7f) == 32);

    // Off mode suppresses ordinary controllers but retains sustain reception.
    assert(routingEngine.SetControllerChangeMode(CTX81ZEngine::ControllerChangeOff));
    assert(!routingEngine.ControllerChannel(0, 2, 127));
    assert((LastRegisterData(routingSink, 0x78) & 0x7f) == 127);
    assert(routingEngine.ControllerChannel(0, 64, 127));
    assert(routingEngine.NoteOffChannel(0, 60));
    assert(routingEngine.GetActiveVoiceCount() == 2); // Sustain keeps part 0 allocated.
    assert(routingEngine.ControllerChannel(0, 64, 0));
    assert(routingEngine.GetActiveVoiceCount() == 1);
    // Firmware also accepts All Notes Off and Mono/Poly mode messages when
    // Cont. Change is off; CC#120 (All Sound Off) remains suppressed.
    assert(!routingEngine.ControllerChannel(1, 120, 0));
    assert(routingEngine.ControllerChannel(1, 123, 0));
    assert(routingEngine.GetActiveVoiceCount() == 0);
    assert(routingEngine.ControllerChannel(1, 126, 0));
    assert(routingEngine.ControllerChannel(1, 127, 0));

    // Reject invalid runtime system-setting values without changing the mode.
    assert(!routingEngine.SetControllerChangeMode(
        static_cast<CTX81ZEngine::EControllerChangeMode>(3), 0));
    assert(!routingEngine.SetControllerChangeMode(CTX81ZEngine::ControllerChangeGlobal, 16));
    assert(!routingEngine.SetPitchBendMode(
        static_cast<CTX81ZEngine::EControllerChangeMode>(3), 0));
    assert(!routingEngine.SetPitchBendMode(CTX81ZEngine::ControllerChangeGlobal, 16));
    assert(routingEngine.SetControllerChangeMode(CTX81ZEngine::ControllerChangeNormal));

    // Apply the three runtime fields directly from the typed SYS bulk record.
    CTX81ZSysEx::TSystemSetup runtimeSetup = {};
    runtimeSetup.ControllerChangeSwitch = 17; // G16
    runtimeSetup.PitchBendSwitch = 17; // G16
    runtimeSetup.AftertouchEnable = 1;
    runtimeSetup.NoteSwitch = 1; // Odd notes only.
    assert(routingEngine.ApplySystemSetup(runtimeSetup));
    assert(routingEngine.ControllerChannel(15, 2, 127)); // CC#2 is substituted.
    assert(routingEngine.ControllerChannel(15, 0xd0, 64)); // AT -> BC on G16.
    assert(routingEngine.PitchBendChannel(15, -512));
    assert(!routingEngine.ControllerChannel(14, 7, 64));
    assert(!routingEngine.PitchBendChannel(14, -512));
    assert(!routingEngine.NoteOnChannel(0, 60, 100));
    assert(routingEngine.NoteOnChannel(0, 61, 100));
    assert(routingEngine.NoteOffChannel(0, 61));

    runtimeSetup.NoteSwitch = 2; // Even notes only.
    assert(routingEngine.ApplySystemSetup(runtimeSetup));
    assert(!routingEngine.NoteOnChannel(0, 61, 100));
    assert(routingEngine.NoteOnChannel(0, 60, 100));
    assert(routingEngine.NoteOffChannel(0, 60));
    runtimeSetup.NoteSwitch = 3;
    assert(!routingEngine.ApplySystemSetup(runtimeSetup));
    runtimeSetup.NoteSwitch = 0;
    runtimeSetup.ControllerChangeSwitch = 18;
    assert(!routingEngine.ApplySystemSetup(runtimeSetup));

    assert(routingEngine.AllNotesOff(1));

    // Absolute TX81Z Program Change targets are not bank offsets. They map
    // directly to the 160-entry flat user/ROM voice address space.
    assert(engine.ProgramChangeVoiceTarget(0, 128));
    assert(engine.GetPart(0, &part));
    assert(part.VoiceNumberMSB == 1 && part.VoiceNumber == 0);
    assert(engine.ProgramChangeVoiceTarget(0, 159));
    assert(engine.GetPart(0, &part));
    assert(part.VoiceNumberMSB == 1 && part.VoiceNumber == 31);
    assert(engine.ProgramChangeVoiceTarget(0, 127));
    assert(engine.GetPart(0, &part));
    assert(part.VoiceNumberMSB == 0 && part.VoiceNumber == 127);
    assert(!engine.ProgramChangeVoiceTarget(0, 160));
    assert(!engine.ProgramChangeVoiceTarget(CTX81ZEngine::PartCount, 0));

    // Individual mode follows the firmware's active-part channel mask.
    CTX81ZEngine individualEngine(&sink);
    CTX81ZPerformance::TPart individualPart;
    assert(individualEngine.GetPart(1, &individualPart));
    individualPart.ReceiveChannel = 0;
    assert(individualEngine.SetPart(1, &individualPart));
    assert(individualEngine.ProgramChangeIndividualChannel(0, 128));
    assert(individualEngine.GetPart(0, &individualPart));
    assert(individualPart.VoiceNumberMSB == 1 && individualPart.VoiceNumber == 0);
    assert(individualEngine.GetPart(1, &individualPart));
    assert(individualPart.VoiceNumberMSB == 1 && individualPart.VoiceNumber == 0);

    // Omni parts participate in every channel's mask; inactive parts do not.
    assert(individualEngine.GetPart(2, &individualPart));
    individualPart.ReceiveChannel = 16;
    assert(individualEngine.SetPart(2, &individualPart));
    assert(individualEngine.GetPart(3, &individualPart));
    individualPart.MaxNotes = 0;
    individualPart.ReceiveChannel = 15;
    assert(individualEngine.SetPart(3, &individualPart));
    assert(individualEngine.ProgramChangeIndividualChannel(15, 127));
    assert(individualEngine.GetPart(2, &individualPart));
    assert(individualPart.VoiceNumberMSB == 0 && individualPart.VoiceNumber == 127);
    assert(individualEngine.GetPart(3, &individualPart));
    assert(individualPart.VoiceNumberMSB == 0 && individualPart.VoiceNumber == 0);

    // PFM_EDIT_ASSIGN stops F_995A's scan after part 0, even if later parts
    // also match the channel; those parts must not receive the PC target.
    CTX81ZPerformance::TGlobals individualGlobals;
    assert(individualEngine.GetGlobals(&individualGlobals));
    individualGlobals.AssignMode = 1;
    assert(individualEngine.SetGlobals(&individualGlobals));
    assert(individualEngine.ProgramChangeIndividualChannel(0, 159));
    assert(individualEngine.GetPart(0, &individualPart));
    assert(individualPart.VoiceNumberMSB == 1 && individualPart.VoiceNumber == 31);
    assert(individualEngine.GetPart(1, &individualPart));
    assert(individualPart.VoiceNumberMSB == 1 && individualPart.VoiceNumber == 0);
    assert(!individualEngine.ProgramChangeIndividualChannel(0, 160));
    assert(!individualEngine.ProgramChangeIndividualChannel(16, 0));

    // Performance Assign mode's PFM_EDIT_ASSIGN flag also constrains the
    // firmware-generated M00DA note mask to the first part. This applies to
    // both Note On and Note Off, not just Individual Program Change.
    CTestSink assignNoteSink;
    CTX81ZEngine assignNoteEngine(&assignNoteSink);
    assert(assignNoteEngine.LoadVoiceBank(0, voiceBank));
    CTX81ZPerformance assignNotePerformance = performance;
    assert(assignNotePerformance.GetPart(1, &part));
    part.MaxNotes = 2;
    part.ReceiveChannel = 0;
    assert(assignNotePerformance.SetPart(1, &part));
    CTX81ZPerformance::TGlobals assignNoteGlobals;
    assert(assignNotePerformance.GetGlobals(&assignNoteGlobals));
    assignNoteGlobals.AssignMode = 1;
    assert(assignNotePerformance.SetGlobals(&assignNoteGlobals));
    uint8_t assignNotePced[CTX81ZPerformance::DataSize];
    assert(assignNotePerformance.ExportPCED(assignNotePced));
    assert(assignNoteEngine.LoadPerformanceEdit(assignNotePced));
    assert(assignNoteEngine.NoteOnChannel(0, 60, 100));
    assert(assignNoteEngine.GetActiveVoiceCount() == 1); // Part 1 is excluded by the mask.
    assert(assignNoteEngine.NoteOffChannel(0, 60));
    assert(assignNoteEngine.GetActiveVoiceCount() == 0);

    // The scan stops after part 0 even when it does not match the incoming
    // channel; a matching later part must not receive the note.
    assert(assignNotePerformance.GetPart(0, &part));
    part.ReceiveChannel = 1;
    assert(assignNotePerformance.SetPart(0, &part));
    assert(assignNotePerformance.ExportPCED(assignNotePced));
    assert(assignNoteEngine.LoadPerformanceEdit(assignNotePced));
    assert(!assignNoteEngine.NoteOnChannel(0, 60, 100));
    assert(assignNoteEngine.GetActiveVoiceCount() == 0);
    assert(assignNoteEngine.NoteOnChannel(1, 60, 100));
    assert(assignNoteEngine.NoteOffChannel(1, 60));

    // Common-mode voice selection updates the global VCED edit buffer only;
    // the performance part assignments remain untouched.
    CTestSink commonSink;
    CTX81ZEngine commonEngine(&commonSink);
    assert(commonEngine.LoadVoiceBank(0, voiceBank));
    CTX81ZPerformance::TPart beforeCommonPart, afterCommonPart;
    assert(commonEngine.GetPart(0, &beforeCommonPart));
    CTX81ZVoice storedVoice(voiceBank.Voice[0]);
    uint8_t expectedCommonVCED[CTX81ZVoice::VCEDSize];
    uint8_t actualCommonVCED[CTX81ZVoice::VCEDSize];
    assert(storedVoice.ExportVCED(expectedCommonVCED));
    assert(commonEngine.ProgramChangeCommonVoiceTarget(0));
    assert(commonEngine.ExportVoiceEdit(actualCommonVCED));
    assert(memcmp(expectedCommonVCED, actualCommonVCED, sizeof(actualCommonVCED)) == 0);
    assert(commonEngine.GetPart(0, &afterCommonPart));
    assert(beforeCommonPart.VoiceNumberMSB == afterCommonPart.VoiceNumberMSB);
    assert(beforeCommonPart.VoiceNumber == afterCommonPart.VoiceNumber);
    assert(!commonEngine.ProgramChangeCommonVoiceTarget(160));

    // The firmware sustain-path selector combines operating context,
    // Performance Assign and the selected live voice's Mono Mode parameter.
    CTestSink pathSink;
    CTX81ZEngine pathEngine(&pathSink);
    uint8_t monoVoiceData[CTX81ZVoice::DataSize];
    MakeVoice(monoVoiceData);
    monoVoiceData[48] |= 0x08; // VCED Mono Mode (parameter byte $30).
    CTX81ZVoice monoLiveVoice(monoVoiceData);
    assert(pathEngine.SetLiveInstrumentVoice(0, monoLiveVoice));
    CTX81ZAllocatorContext::EPath sustainPath =
        CTX81ZAllocatorContext::OrdinaryNoteSlots;
    // Outside Performance context, a Mono voice selects M7F39 regardless
    // of the Assign flag. In Performance context, Assign forces M7CE3.
    assert(pathEngine.GetLiveInstrumentSustainPath(0, false, false, &sustainPath));
    assert(sustainPath == CTX81ZAllocatorContext::MonoNoteHistory);
    assert(pathEngine.GetLiveInstrumentSustainPath(0, false, true, &sustainPath));
    assert(sustainPath == CTX81ZAllocatorContext::MonoNoteHistory);
    // In Performance context, Assign forces M7CE3; with Assign off, VCED Mono
    // selects M7F39 and Poly selects M7CE3.
    assert(pathEngine.GetLiveInstrumentSustainPath(0, true, true, &sustainPath));
    assert(sustainPath == CTX81ZAllocatorContext::OrdinaryNoteSlots);
    assert(pathEngine.GetLiveInstrumentSustainPath(0, true, false, &sustainPath));
    assert(sustainPath == CTX81ZAllocatorContext::MonoNoteHistory);
    uint8_t polyVoiceData[CTX81ZVoice::DataSize];
    MakeVoice(polyVoiceData);
    CTX81ZVoice polyLiveVoice(polyVoiceData);
    assert(pathEngine.SetLiveInstrumentVoice(1, polyLiveVoice));
    assert(pathEngine.GetLiveInstrumentSustainPath(1, true, false, &sustainPath));
    assert(sustainPath == CTX81ZAllocatorContext::OrdinaryNoteSlots);
    assert(!pathEngine.GetLiveInstrumentSustainPath(CTX81ZEngine::LiveInstrumentCount, true, false, &sustainPath));
    assert(!pathEngine.GetLiveInstrumentSustainPath(0, true, false, 0));

    // The eight firmware live-instrument voice records are distinct from both
    // the single edit buffer and the eight Performance part assignments.
    CTX81ZEngine liveVoiceEngine(&sink);
    assert(liveVoiceEngine.LoadVoiceEdit(editVCED));
    CTX81ZVoice missingLiveVoice;
    assert(!liveVoiceEngine.GetLiveInstrumentVoice(0, &missingLiveVoice));
    uint8_t liveEditBefore[CTX81ZVoice::VCEDSize];
    assert(liveVoiceEngine.ExportVoiceEdit(liveEditBefore));
    CTX81ZPerformance::TPart livePartBefore, livePartAfter;
    assert(liveVoiceEngine.GetPart(0, &livePartBefore));
    for (unsigned instrument = 0; instrument < CTX81ZEngine::LiveInstrumentCount; ++instrument)
    {
        uint8_t liveData[CTX81ZVoice::DataSize];
        MakeVoice(liveData);
        CTX81ZVoice liveVoice(liveData);
        char liveName[CTX81ZVoice::NameLength + 1] = {};
        liveName[0] = 'L'; liveName[1] = 'I'; liveName[2] = 'V';
        liveName[3] = static_cast<char>('0' + instrument);
        liveVoice.SetName(liveName);
        assert(liveVoiceEngine.SetLiveInstrumentVoice(instrument, liveVoice));
    }
    assert(!liveVoiceEngine.SetLiveInstrumentVoice(CTX81ZEngine::LiveInstrumentCount, editSource));
    assert(!liveVoiceEngine.GetLiveInstrumentVoice(0, 0));
    assert(liveVoiceEngine.GetLiveInstrumentVoice(0, &missingLiveVoice));
    uint8_t liveEditAfter[CTX81ZVoice::VCEDSize];
    assert(liveVoiceEngine.ExportVoiceEdit(liveEditAfter));
    assert(memcmp(liveEditBefore, liveEditAfter, sizeof(liveEditBefore)) == 0);
    assert(liveVoiceEngine.GetPart(0, &livePartAfter));
    assert(livePartBefore.VoiceNumberMSB == livePartAfter.VoiceNumberMSB);
    assert(livePartBefore.VoiceNumber == livePartAfter.VoiceNumber);
    for (unsigned instrument = 0; instrument < CTX81ZEngine::PartCount; ++instrument)
    {
        CTX81ZVoice liveVoice;
        assert(liveVoiceEngine.GetLiveInstrumentVoice(instrument, &liveVoice));
        char liveName[CTX81ZVoice::NameLength + 1];
        liveVoice.GetName(liveName);
        assert(liveName[0] == 'L' && liveName[1] == 'I' && liveName[2] == 'V');
        assert(liveName[3] == static_cast<char>('0' + instrument));
    }

    // The firmware's second-instrument editor entry clones live VCED record
    // zero into record one. Mirror the decoded voice-object copy without
    // claiming that the application models the raw 110-byte firmware record.
    CTX81ZVoice clonedLiveVoice;
    assert(liveVoiceEngine.CloneLiveInstrumentVoice(0, 1));
    assert(liveVoiceEngine.GetLiveInstrumentVoice(1, &clonedLiveVoice));
    char clonedLiveName[CTX81ZVoice::NameLength + 1];
    clonedLiveVoice.GetName(clonedLiveName);
    assert(clonedLiveName[0] == 'L' && clonedLiveName[1] == 'I'
           && clonedLiveName[2] == 'V' && clonedLiveName[3] == '0');
    assert(!liveVoiceEngine.CloneLiveInstrumentVoice(0, 0));
    assert(!liveVoiceEngine.CloneLiveInstrumentVoice(0, CTX81ZEngine::LiveInstrumentCount));
    assert(!liveVoiceEngine.CloneLiveInstrumentVoice(CTX81ZEngine::LiveInstrumentCount, 0));
    assert(!liveVoiceEngine.CloneLiveInstrumentVoice(0, 1 + CTX81ZEngine::LiveInstrumentCount));
    CTestSink emptyLiveSink;
    CTX81ZEngine emptyLiveEngine(&emptyLiveSink);
    assert(!emptyLiveEngine.CloneLiveInstrumentVoice(0, 1));

    CTestSink liveSinks[CTX81ZEngine::ChipCount];
    CTX81ZRegisterSink *liveSinkPointers[CTX81ZEngine::ChipCount] = {
        &liveSinks[0], &liveSinks[1], &liveSinks[2], &liveSinks[3]
    };
    CTX81ZEngine multiChipLiveEngine(liveSinkPointers);
    CTX81ZVoice multiChipUninitialized;
    assert(!multiChipLiveEngine.GetLiveInstrumentVoice(0, &multiChipUninitialized));

    // LOAD_INSTRUMENTS copies all eight PCED voice targets into the firmware's
    // live VCED array. The software mirror refresh is all-or-nothing.
    CTestSink performanceLiveSink;
    CTX81ZEngine performanceLiveEngine(&performanceLiveSink);
    CTX81ZSysEx::TVoiceBank performanceLiveBank = {};
    for (unsigned instrument = 0; instrument < CTX81ZEngine::LiveInstrumentCount; ++instrument)
    {
        MakeVoice(performanceLiveBank.Voice[instrument]);
        CTX81ZVoice bankVoice(performanceLiveBank.Voice[instrument]);
        char bankName[CTX81ZVoice::NameLength + 1] = {};
        bankName[0] = 'B'; bankName[1] = 'A'; bankName[2] = 'N';
        bankName[3] = static_cast<char>('0' + instrument);
        bankVoice.SetName(bankName);
        memcpy(performanceLiveBank.Voice[instrument], bankVoice.GetRawData(), CTX81ZVoice::DataSize);
    }
    assert(performanceLiveEngine.LoadVoiceBank(0, performanceLiveBank));
    for (unsigned instrument = 0; instrument < CTX81ZEngine::LiveInstrumentCount; ++instrument)
    {
        CTX81ZPerformance::TPart part;
        assert(performanceLiveEngine.GetPart(instrument, &part));
        part.VoiceNumberMSB = 0;
        part.VoiceNumber = static_cast<uint8_t>(instrument);
        // Allocate all eight OPZ slots across three parts to exercise the
        // firmware's MaxNotes-based slot map and Output Assign flags.
        part.MaxNotes = instrument == 0 ? 2 : instrument == 2 ? 3
            : instrument == 4 ? 3 : 0;
        part.OutputAssign = instrument == 2 ? 2 : instrument == 4 ? 3 : 0;
        assert(performanceLiveEngine.SetPart(instrument, &part));
    }
    assert(performanceLiveEngine.RefreshLiveInstrumentVoicesFromPerformance());

    // The engine-level adapter captures PCED ownership and all selected voices
    // under one lock, then builds only the firmware's eight physical slots.
    CTX81ZDelayVoiceSnapshot::TState delayVoiceSnapshot;
    CTX81ZDelayVoiceSnapshot::TState previousDelayVoiceSnapshot;
    assert(performanceLiveEngine.SetOperatorEnableMask(0x05));
    memset(&previousDelayVoiceSnapshot, 0xA5,
           sizeof(previousDelayVoiceSnapshot));
    memset(&delayVoiceSnapshot, 0x5A, sizeof(delayVoiceSnapshot));
    assert(performanceLiveEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &previousDelayVoiceSnapshot, &delayVoiceSnapshot));
    assert(delayVoiceSnapshot.ValidMask == 0xFF);
    assert(delayVoiceSnapshot.OperatorEnableMask == 0x05);
    const uint8_t expectedDelayOwners[8] = {0,0,2,2,2,4,4,4};
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(delayVoiceSnapshot.M793B[slot] == expectedDelayOwners[slot]);
    CTX81ZDelayVoiceSnapshot::TState unchangedDelaySnapshot =
        delayVoiceSnapshot;
    assert(!performanceLiveEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &previousDelayVoiceSnapshot, 0));
    assert(memcmp(&delayVoiceSnapshot, &unchangedDelaySnapshot,
                  sizeof(delayVoiceSnapshot)) == 0);

    assert(performanceLiveEngine.SetOperatorEnableMask(0x0F));

    // The coordinated firmware refresh resolves all eight live voices and
    // derives M793B/M7933/M7913 from one locked PCED snapshot.
    uint8_t firmwareRegisterValues[8] = {0};
    uint8_t firmwareValidMask = 0;
    assert(performanceLiveEngine.RefreshPerformanceOPZRegisterData(
        firmwareRegisterValues, &firmwareValidMask));
    assert(firmwareValidMask == 0xff);

    // The engine has a 32-channel audio pool, but this firmware snapshot is
    // exactly eight physical OPZ slots. Guard bytes detect accidental use of
    // CTX81ZEngine::SlotCount when copying the eight-byte firmware result.
    struct TGuardedOPZValues { uint8_t Values[8]; uint8_t Guard[4]; } guardedOPZ;
    memset(&guardedOPZ, 0, sizeof(guardedOPZ));
    for (unsigned i = 0; i < sizeof(guardedOPZ.Guard); ++i)
        guardedOPZ.Guard[i] = 0xa5;
    uint8_t guardedMask = 0;
    assert(performanceLiveEngine.RefreshPerformanceOPZRegisterData(
        guardedOPZ.Values, &guardedMask));
    assert(guardedMask == 0xff);
    for (unsigned i = 0; i < sizeof(guardedOPZ.Guard); ++i)
        assert(guardedOPZ.Guard[i] == 0xa5);

    CTX81ZVoice expectedFirmwareVoice(performanceLiveBank.Voice[0]);
    const uint8_t expectedBase = static_cast<uint8_t>(
        (expectedFirmwareVoice.GetFeedback() << 3)
        | expectedFirmwareVoice.GetAlgorithm());
    const uint8_t expectedFirmwareValues[8] = {
        expectedBase, expectedBase,
        static_cast<uint8_t>(expectedBase | 0x80),
        static_cast<uint8_t>(expectedBase | 0x80),
        static_cast<uint8_t>(expectedBase | 0x80),
        static_cast<uint8_t>(expectedBase | 0x80),
        static_cast<uint8_t>(expectedBase | 0x80),
        static_cast<uint8_t>(expectedBase | 0x80)
    };
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(firmwareRegisterValues[slot] == expectedFirmwareValues[slot]);

    // Single-mode firmware allocation comes directly from HI_CALL_0F:
    // 8 slots for instrument 0, or 4+4 for instruments 0 and 1. It uses
    // live instrument records and must not depend on PCED MaxNotes/targets.
    uint8_t singleVoiceRaw[CTX81ZVoice::DataSize];
    memcpy(singleVoiceRaw, performanceLiveBank.Voice[1], sizeof(singleVoiceRaw));
    singleVoiceRaw[40] = static_cast<uint8_t>((2u << 3) | 3u); // Feedback 2, Algorithm 3.
    CTX81ZVoice singleVoice0(performanceLiveBank.Voice[0]);
    CTX81ZVoice singleVoice1(singleVoiceRaw);
    assert(performanceLiveEngine.SetLiveInstrumentVoice(0, singleVoice0));
    assert(performanceLiveEngine.SetLiveInstrumentVoice(1, singleVoice1));
    const uint8_t singleBase0 = static_cast<uint8_t>(
        (singleVoice0.GetFeedback() << 3) | singleVoice0.GetAlgorithm());
    const uint8_t singleBase1 = static_cast<uint8_t>(
        (singleVoice1.GetFeedback() << 3) | singleVoice1.GetAlgorithm());

    assert(performanceLiveEngine.RefreshSingleModeOPZRegisterData(
        true, firmwareRegisterValues, &firmwareValidMask));
    assert(firmwareValidMask == 0xff);
    for (unsigned slot = 0; slot < 4; ++slot)
        assert(firmwareRegisterValues[slot] == singleBase0);
    for (unsigned slot = 4; slot < 8; ++slot)
        assert(firmwareRegisterValues[slot] == static_cast<uint8_t>(singleBase1 | 0x80));
    assert(performanceLiveEngine.RefreshSingleModeOPZRegisterData(
        false, firmwareRegisterValues, &firmwareValidMask));
    assert(firmwareValidMask == 0xff);
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(firmwareRegisterValues[slot] == static_cast<uint8_t>(singleBase0 | 0x80));
    // F_9B02 is a preparation-time operation. Once the single-mode live
    // instruments have been loaded, the explicit engine entry point writes
    // the resolved shared LFO1 value to every configured OPZ chip.
    uint8_t f9b02VoiceRaw[CTX81ZVoice::DataSize];
    memcpy(f9b02VoiceRaw, singleVoice0.GetRawData(), sizeof(f9b02VoiceRaw));
    f9b02VoiceRaw[0x36] = 22;
    f9b02VoiceRaw[0x3B] = 0;
    CTX81ZVoice f9b02Voice(f9b02VoiceRaw);
    assert(performanceLiveEngine.SetLiveInstrumentVoice(0, f9b02Voice));
    CTX81ZDelayOPZRegister::TResult expectedSingleF9B02;
    assert(CTX81ZDelayOPZRegister::Calculate(
        1, 22, 0, &expectedSingleF9B02));
    performanceLiveSink.Writes.clear();
    assert(performanceLiveEngine.ProgramSingleModeFirmwareLFOOverrides(false));
    assert(performanceLiveSink.Writes.size() == 1);
    assert(performanceLiveSink.Writes[0].Address == 0x18);
    assert(performanceLiveSink.Writes[0].Data == expectedSingleF9B02.Value);

    // The two-instrument editor still sources all F_9B02 writes from live
    // instrument zero; instrument one's different VCED data is not selected.
    uint8_t secondF9b02Raw[CTX81ZVoice::DataSize];
    memcpy(secondF9b02Raw, singleVoice1.GetRawData(), sizeof(secondF9b02Raw));
    secondF9b02Raw[0x36] = 99;
    secondF9b02Raw[0x3B] = 3;
    CTX81ZVoice secondF9b02Voice(secondF9b02Raw);
    assert(performanceLiveEngine.SetLiveInstrumentVoice(1, secondF9b02Voice));
    performanceLiveSink.Writes.clear();
    assert(performanceLiveEngine.ProgramSingleModeFirmwareLFOOverrides(true));
    assert(performanceLiveSink.Writes.size() == 1);
    assert(performanceLiveSink.Writes[0].Address == 0x18);
    assert(performanceLiveSink.Writes[0].Data == expectedSingleF9B02.Value);

    // Missing live instrument zero must fail without any OPZ bus writes.
    CTestSink missingSingleSink;
    CTX81ZEngine missingSingleEngine(&missingSingleSink);
    assert(!missingSingleEngine.ProgramSingleModeFirmwareLFOOverrides(false));
    assert(missingSingleSink.Writes.empty());

    // Restore the bank-derived live instruments for the subsequent
    // LOAD_INSTRUMENTS mirror-consistency checks in this test.
    assert(performanceLiveEngine.RefreshLiveInstrumentVoicesFromPerformance());

    assert(!performanceLiveEngine.RefreshSingleModeOPZRegisterData(
        true, 0, &firmwareValidMask));
    assert(!performanceLiveEngine.RefreshSingleModeOPZRegisterData(
        true, firmwareRegisterValues, 0));

    for (unsigned instrument = 0; instrument < CTX81ZEngine::LiveInstrumentCount; ++instrument)
    {
        CTX81ZVoice liveVoice;
        assert(performanceLiveEngine.GetLiveInstrumentVoice(instrument, &liveVoice));
        char liveName[CTX81ZVoice::NameLength + 1];
        liveVoice.GetName(liveName);
        assert(liveName[0] == 'B' && liveName[1] == 'A' && liveName[2] == 'N');
        assert(liveName[3] == static_cast<char>('0' + instrument));
    }

    // If a later PCED target cannot be resolved, no earlier live slot may be
    // replaced: the firmware loads the complete set under its protected path.
    CTX81ZPerformance::TPart firstLivePart, secondLivePart;
    assert(performanceLiveEngine.GetPart(0, &firstLivePart));
    assert(performanceLiveEngine.GetPart(2, &secondLivePart));
    firstLivePart.VoiceNumber = 1;
    secondLivePart.VoiceNumberMSB = 1;
    secondLivePart.VoiceNumber = 0;
    assert(performanceLiveEngine.SetPart(0, &firstLivePart));
    assert(performanceLiveEngine.SetPart(2, &secondLivePart));
    assert(!performanceLiveEngine.RefreshLiveInstrumentVoicesFromPerformance());
    CTX81ZDelayVoiceSnapshot::TState failedDelaySnapshot;
    CTX81ZDelayVoiceSnapshot::TState failedDelaySnapshotBefore;
    memset(&failedDelaySnapshot, 0x6D, sizeof(failedDelaySnapshot));
    failedDelaySnapshotBefore = failedDelaySnapshot;
    assert(!performanceLiveEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &previousDelayVoiceSnapshot, &failedDelaySnapshot));
    assert(memcmp(&failedDelaySnapshot, &failedDelaySnapshotBefore,
                  sizeof(failedDelaySnapshot)) == 0);
    // The combined coordinator must leave both outputs and live voices
    // untouched if any of the eight firmware voice targets is unresolved.
    for (unsigned slot = 0; slot < 8; ++slot) firmwareRegisterValues[slot] = 0xaa;
    firmwareValidMask = 0x55;
    assert(!performanceLiveEngine.RefreshPerformanceOPZRegisterData(
        firmwareRegisterValues, &firmwareValidMask));
    for (unsigned slot = 0; slot < 8; ++slot)
        assert(firmwareRegisterValues[slot] == 0xaa);
    assert(firmwareValidMask == 0x55);
    // Single mode consumes already-loaded live instrument records and its
    // M00F6 editor allocation, so unrelated invalid PCED targets do not block it.
    assert(performanceLiveEngine.RefreshSingleModeOPZRegisterData(
        true, firmwareRegisterValues, &firmwareValidMask));
    assert(firmwareValidMask == 0xff);
    CTX81ZVoice preservedLiveVoice;
    assert(performanceLiveEngine.GetLiveInstrumentVoice(0, &preservedLiveVoice));
    char preservedLiveName[CTX81ZVoice::NameLength + 1];
    preservedLiveVoice.GetName(preservedLiveName);
    assert(preservedLiveName[0] == 'B' && preservedLiveName[1] == 'A'
           && preservedLiveName[2] == 'N' && preservedLiveName[3] == '0');

    // Live-instrument CC64 state is separate from Performance part sustain.
    uint8_t livePedalUpMask = 0xff;
    assert(performanceLiveEngine.ApplyLiveInstrumentSustain(0x05, 127, &livePedalUpMask));
    assert(livePedalUpMask == 0);
    bool sustainRequested = false, sustainApplied = false;
    assert(performanceLiveEngine.GetLiveInstrumentSustain(0, &sustainRequested, &sustainApplied));
    assert(sustainRequested && sustainApplied);
    assert(performanceLiveEngine.GetLiveInstrumentSustain(2, &sustainRequested, &sustainApplied));
    assert(sustainRequested && sustainApplied);
    assert(performanceLiveEngine.GetLiveInstrumentSustain(1, &sustainRequested, &sustainApplied));
    assert(!sustainRequested && !sustainApplied);
    assert(performanceLiveEngine.ApplyLiveInstrumentSustain(0x04, 63, &livePedalUpMask));
    assert(livePedalUpMask == 0x04);
    assert(performanceLiveEngine.GetLiveInstrumentSustain(0, &sustainRequested, &sustainApplied));
    assert(sustainRequested && sustainApplied); // unselected instrument remains down
    assert(performanceLiveEngine.GetLiveInstrumentSustain(2, &sustainRequested, &sustainApplied));
    assert(!sustainRequested && !sustainApplied);
    assert(performanceLiveEngine.ApplyLiveInstrumentSustain(0x01, 63, &livePedalUpMask));
    assert(livePedalUpMask == 0x01);
    assert(!performanceLiveEngine.ApplyLiveInstrumentSustain(0x01, 128, &livePedalUpMask));
    assert(performanceLiveEngine.GetLiveInstrumentSustain(0, &sustainRequested, &sustainApplied));
    assert(!sustainRequested && !sustainApplied);
    assert(!performanceLiveEngine.GetLiveInstrumentSustain(8, &sustainRequested, &sustainApplied));
    assert(!performanceLiveEngine.GetLiveInstrumentSustain(0, 0, &sustainApplied));
    assert(!performanceLiveEngine.ApplyLiveInstrumentSustain(0x01, 64, 0));


    // M780E's source is the selected stored voice's VCED byte $37
    // (Breath Pitch Bias). Shared parts must observe the same stored voice;
    // the edit buffer must not leak into the performance source.
    CTestSink m780eSink;
    CTX81ZEngine m780eEngine(&m780eSink);
    CTX81ZSysEx::TVoiceBank m780eBank = {};
    for (unsigned voice = 0; voice < CTX81ZEngine::VoicesPerBank; ++voice)
    {
        MakeVoice(m780eBank.Voice[voice]);
        m780eBank.Voice[voice][55] = voice == 0 ? 10
            : voice == 1 ? 30 : 20;
        m780eBank.Voice[voice][54] = voice == 0 ? 1
            : voice == 1 ? 2 : 3;
    }
    assert(m780eEngine.LoadVoiceBank(0, m780eBank));
    for (unsigned partNumber = 0; partNumber < CTX81ZEngine::PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart part;
        assert(m780eEngine.GetPart(partNumber, &part));
        part.MaxNotes = partNumber < 2 ? 2 : partNumber == 2 ? 4 : 0;
        part.VoiceNumberMSB = 0;
        part.VoiceNumber = partNumber == 0 || partNumber == 1
            ? 0 : partNumber == 2 ? 2 : static_cast<uint8_t>(partNumber);
        assert(m780eEngine.SetPart(partNumber, &part));
    }
    CTX81ZDelayVoiceSnapshot::TState m780eSnapshot;
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, 0, &m780eSnapshot));
    assert(m780eSnapshot.M780ESourceValidMask == 0xFF);
    for (unsigned slot = 0; slot < 4; ++slot)
    {
        assert(m780eSnapshot.M780ESourceVoiceTarget[slot] == 0);
        assert(m780eSnapshot.M780ESourceBreathPitchBias[slot] == 10);
        assert(m780eSnapshot.M781ESourceBreathControllerAmplitude[slot] == 1);
        assert(m780eSnapshot.M781EIncrement[slot] == 0x0002);
    }
    for (unsigned slot = 4; slot < 8; ++slot)
    {
        assert(m780eSnapshot.M780ESourceVoiceTarget[slot] == 2);
        assert(m780eSnapshot.M780ESourceBreathPitchBias[slot] == 20);
        assert(m780eSnapshot.M781ESourceBreathControllerAmplitude[slot] == 3);
        assert(m780eSnapshot.M781EIncrement[slot] == 0x001B);
    }

    // VCED parameter 22 edits byte $36 (Breath Controller Amplitude),
    // the independent source of M781E. A shared stored voice refreshes every
    // slot that resolves to it on the next snapshot build.
    assert(m780eEngine.SetVoiceGlobalParameter(0, 22, 5));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    for (unsigned slot = 0; slot < 4; ++slot)
    {
        assert(m780eSnapshot.M781ESourceBreathControllerAmplitude[slot] == 5);
        assert(m780eSnapshot.M781EIncrement[slot] == 0x0052);
    }
    for (unsigned slot = 4; slot < 8; ++slot)
        assert(m780eSnapshot.M781EIncrement[slot] == 0x001B);

    // Editing byte $37 through either part updates the shared bank voice,
    // and every slot currently routed to that voice sees the new value.
    assert(m780eEngine.SetVoiceGlobalParameter(0, 23, 30));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    for (unsigned slot = 0; slot < 4; ++slot)
        assert(m780eSnapshot.M780ESourceBreathPitchBias[slot] == 30);

    // Retarget part 0 to a different voice with the same byte-$37 value.
    // Identity changes independently of the numerical M780E producer input.
    assert(m780eEngine.ProgramChangeVoiceTarget(0, 1));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    assert(m780eSnapshot.M780ESourceVoiceTarget[0] == 1);
    assert(m780eSnapshot.M780ESourceBreathPitchBias[0] == 30);
    assert(m780eSnapshot.M780ESourceVoiceTarget[2] == 0);
    assert(m780eSnapshot.M780ESourceBreathPitchBias[2] == 30);

    // Common-mode program selection only changes the edit buffer. It must
    // not change the voice currently selected by a performance part.
    assert(m780eEngine.ProgramChangeCommonVoiceTarget(2));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    assert(m780eSnapshot.M780ESourceVoiceTarget[0] == 1);
    assert(m780eSnapshot.M780ESourceBreathPitchBias[0] == 30);

    // Replacing the stored bank refreshes the source on the next coherent
    // snapshot. The active PCED targets remain unchanged.
    m780eBank.Voice[0][55] = 77;
    m780eBank.Voice[1][55] = 66;
    assert(m780eEngine.LoadVoiceBank(0, m780eBank));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    assert(m780eSnapshot.M780ESourceVoiceTarget[0] == 1);
    assert(m780eSnapshot.M780ESourceBreathPitchBias[0] == 66);
    assert(m780eSnapshot.M780ESourceVoiceTarget[2] == 0);
    assert(m780eSnapshot.M780ESourceBreathPitchBias[2] == 77);

    // Loading and editing the Common VCED buffer does not mutate the stored
    // performance voice until StoreEditBufferVoice explicitly commits it.
    assert(m780eEngine.SetOperatorEnableMask(0x03));
    assert(m780eEngine.ProgramChangeCommonVoiceTarget(0));
    uint8_t commonVoiceOperatorMask = 0;
    assert(m780eEngine.GetOperatorEnableMask(&commonVoiceOperatorMask));
    assert(commonVoiceOperatorMask == 0x0F);
    CTX81ZVoice editedM780EVoice(m780eBank.Voice[0]);
    assert(editedM780EVoice.SetGlobalParameter(23, 99));
    uint8_t editedM780EVCED[CTX81ZVoice::VCEDSize];
    assert(editedM780EVoice.ExportVCED(editedM780EVCED));
    assert(m780eEngine.LoadVoiceEdit(editedM780EVCED));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    assert(m780eSnapshot.M780ESourceBreathPitchBias[2] == 77);
    assert(m780eEngine.StoreEditBufferVoice(0, 0));
    assert(m780eEngine.BuildPerformanceDelayVoiceSnapshot(
        false, &m780eSnapshot, &m780eSnapshot));
    assert(m780eSnapshot.M780ESourceBreathPitchBias[2] == 99);


    // A chip-local Delay snapshot keeps the runtime channel-owner map for
    // per-channel tables, but M784E/M784F and M7846 source voices follow the
    // stable PCED instrument allocation, independent of note start order.
    CTestSink allocatorSinks[CTX81ZEngine::ChipCount];
    CTX81ZRegisterSink *allocatorSinkPointers[CTX81ZEngine::ChipCount] = {
        &allocatorSinks[0], &allocatorSinks[1],
        &allocatorSinks[2], &allocatorSinks[3]
    };
    CTX81ZEngine allocatorEngine(allocatorSinkPointers);
    CTX81ZSysEx::TVoiceBank allocatorBank = {};
    for (unsigned voice = 0; voice < CTX81ZEngine::VoicesPerBank; ++voice)
    {
        MakeVoice(allocatorBank.Voice[voice]);
        allocatorBank.Voice[voice][54] = voice == 0 ? 11
            : voice == 1 ? 22 : 33;
        allocatorBank.Voice[voice][55] = voice == 0 ? 12
            : voice == 1 ? 68 : 24;
        allocatorBank.Voice[voice][0x3B] = 0;
    }
    assert(allocatorEngine.LoadVoiceBank(0, allocatorBank));
    CTX81ZPerformance allocatorPerformance;
    for (unsigned partNumber = 0; partNumber < CTX81ZEngine::PartCount; ++partNumber)
    {
        CTX81ZPerformance::TPart allocatorPart;
        assert(allocatorPerformance.GetPart(partNumber, &allocatorPart));
        allocatorPart.MaxNotes = partNumber < 2 ? 2 : 0;
        allocatorPart.VoiceNumberMSB = 0;
        allocatorPart.VoiceNumber = partNumber == 0 ? 0 : 1;
        allocatorPart.LFOSelect = partNumber == 0 ? 1 : 0;
        assert(allocatorPerformance.SetPart(partNumber, &allocatorPart));
    }
    uint8_t allocatorPCED[CTX81ZPerformance::DataSize];
    assert(allocatorPerformance.ExportPCED(allocatorPCED));
    assert(allocatorEngine.LoadPerformanceEdit(allocatorPCED));
    assert(allocatorEngine.NoteOn(1, 61, 100)); // chip 0, channel 0
    assert(allocatorEngine.NoteOn(0, 60, 100)); // chip 0, channel 1
    assert(allocatorEngine.SetOperatorEnableMask(0x0A));
    CTX81ZDelayVoiceSnapshot::TState allocatorSnapshot;
    memset(&allocatorSnapshot, 0xA5, sizeof(allocatorSnapshot));
    assert(allocatorEngine.BuildChipDelayVoiceSnapshot(
        0, false, 0, &allocatorSnapshot));
    assert(allocatorSnapshot.ValidMask == 0x03);
    assert(allocatorSnapshot.OperatorEnableMask == 0x0A);
    assert(allocatorSnapshot.M780ESourceVoiceTarget[0] == 1);
    assert(allocatorSnapshot.M780ESourceBreathPitchBias[0] == 68);
    assert(allocatorSnapshot.M781ESourceBreathControllerAmplitude[0] == 22);
    assert(allocatorSnapshot.M781EIncrement[0] == 0x071C);
    assert(allocatorSnapshot.M780ESourceVoiceTarget[1] == 0);
    assert(allocatorSnapshot.M780ESourceBreathPitchBias[1] == 12);
    assert(allocatorSnapshot.M781ESourceBreathControllerAmplitude[1] == 11);
    assert(allocatorSnapshot.M781EIncrement[1] == 0x01C9);
    // Part 0 selects LFO1 through M784E (instrument 0), so the source voice
    // is the PCED-selected voice 0 even though part 1 owns physical channel 0.
    assert(allocatorSnapshot.M7846[1] == 1);
    assert((allocatorSnapshot.M781EOPZValidMask & 0x02u) != 0);
    assert(allocatorSnapshot.M781EOPZRegister[1] == 0x18);
    assert(allocatorSnapshot.M781EOPZSourceInstrument[1] == 0);
    assert(allocatorSnapshot.M781EOPZSourceVoiceTarget[1] == 0);
    CTX81ZDelayOPZRegister::TResult allocatorLFOExpected;
    assert(CTX81ZDelayOPZRegister::Calculate(
        allocatorSnapshot.M7846[1], allocatorBank.Voice[0][0x36],
        allocatorBank.Voice[0][0x3B], &allocatorLFOExpected));
    assert(allocatorSnapshot.M781EOPZValue[1] == allocatorLFOExpected.Value);
    assert(allocatorSnapshot.M780ESourceValidMask == 0x03);

    // The stable instrument selectors survive when every sounding channel
    // is released; they come from PCED/M00F6 allocation, not TSlot activity.
    assert(allocatorEngine.AllNotesOff(0));
    assert(allocatorEngine.AllNotesOff(1));
    CTX81ZDelayVoiceSnapshot::TState idleAllocatorSnapshot;
    memset(&idleAllocatorSnapshot, 0xA5, sizeof(idleAllocatorSnapshot));
    assert(allocatorEngine.BuildChipDelayVoiceSnapshot(
        0, false, 0, &idleAllocatorSnapshot));
    assert(idleAllocatorSnapshot.ValidMask == 0);
    assert(idleAllocatorSnapshot.M784E == 0);
    assert(idleAllocatorSnapshot.M784F == 1);

    // Other chips have independent eight-channel state and remain empty.
    CTX81ZDelayVoiceSnapshot::TState emptyChipSnapshot;
    memset(&emptyChipSnapshot, 0x5A, sizeof(emptyChipSnapshot));
    assert(allocatorEngine.BuildChipDelayVoiceSnapshot(
        1, false, 0, &emptyChipSnapshot));
    assert(emptyChipSnapshot.ValidMask == 0);
    assert(emptyChipSnapshot.M780ESourceValidMask == 0);
    assert(!allocatorEngine.BuildChipDelayVoiceSnapshot(
        CTX81ZEngine::ChipCount, false, 0, &emptyChipSnapshot));


    // The runtime allocator is a flat 32-voice pool, but OPZ register
    // addresses are chip-local. The first eight allocations map to chip 0
    // channels 0..7; allocation eight maps to chip 1 channel 0. Verify the
    // actual note programming reaches the corresponding independent sinks.
    {
        CTestSink chipSinks[CTX81ZEngine::ChipCount];
        CTX81ZRegisterSink *sinkPointers[CTX81ZEngine::ChipCount];
        for (unsigned chip = 0; chip < CTX81ZEngine::ChipCount; ++chip)
            sinkPointers[chip] = &chipSinks[chip];
        CTX81ZEngine multiChipEngine(sinkPointers);
        CTX81ZSysEx::TVoiceBank multiChipBank = {};
        for (unsigned voice = 0; voice < CTX81ZEngine::VoicesPerBank; ++voice)
            MakeVoice(multiChipBank.Voice[voice]);
        assert(multiChipEngine.LoadVoiceBank(0, multiChipBank));

        CTX81ZPerformance multiChipPerformance;
        for (unsigned partNumber = 0; partNumber < CTX81ZEngine::PartCount;
             ++partNumber)
        {
            CTX81ZPerformance::TPart part;
            assert(multiChipPerformance.GetPart(partNumber, &part));
            part.MaxNotes = partNumber < 2 ? 8 : 0;
            part.VoiceNumberMSB = 0;
            part.VoiceNumber = 0;
            part.LowNote = 0;
            part.HighNote = 127;
            assert(multiChipPerformance.SetPart(partNumber, &part));
        }
        uint8_t multiChipPCED[CTX81ZPerformance::DataSize];
        assert(multiChipPerformance.ExportPCED(multiChipPCED));
        assert(multiChipEngine.LoadPerformanceEdit(multiChipPCED));

        for (unsigned note = 0; note < CTX81ZEngine::ChannelsPerChip; ++note)
            assert(multiChipEngine.NoteOn(0, static_cast<uint8_t>(40 + note), 100));
        assert(multiChipEngine.NoteOn(1, 60, 100));
        assert(multiChipEngine.GetActiveVoiceCount() == 9);

        bool chipZeroHasAllEightKeyOns = true;
        for (unsigned channel = 0; channel < CTX81ZEngine::ChannelsPerChip; ++channel)
        {
            bool found = false;
            for (size_t write = 0; write < chipSinks[0].Writes.size(); ++write)
                if (chipSinks[0].Writes[write].Address == 0x08
                    && chipSinks[0].Writes[write].Data == static_cast<uint8_t>(0x78u | channel))
                    found = true;
            chipZeroHasAllEightKeyOns = chipZeroHasAllEightKeyOns && found;
        }
        assert(chipZeroHasAllEightKeyOns);
        bool chipOneChannelZeroKeyOn = false;
        for (size_t write = 0; write < chipSinks[1].Writes.size(); ++write)
            if (chipSinks[1].Writes[write].Address == 0x08
                && chipSinks[1].Writes[write].Data == 0x78)
                chipOneChannelZeroKeyOn = true;
        assert(chipOneChannelZeroKeyOn);
        for (unsigned chip = 2; chip < CTX81ZEngine::ChipCount; ++chip)
            for (size_t write = 0; write < chipSinks[chip].Writes.size(); ++write)
                assert(chipSinks[chip].Writes[write].Address != 0x08
                    || (chipSinks[chip].Writes[write].Data & 0x78u) != 0x78u);

        CTX81ZDelayVoiceSnapshot::TState chipOneSnapshot;
        memset(&chipOneSnapshot, 0xA5, sizeof(chipOneSnapshot));
        assert(multiChipEngine.BuildChipDelayVoiceSnapshot(
            1, false, 0, &chipOneSnapshot));
        assert(chipOneSnapshot.ValidMask == 0x01);
        assert(chipOneSnapshot.M780ESourceVoiceTarget[0] == 0);
    }

    // Firmware F_9B02 overrides are applied after the base global-LFO
    // programming, using the eight configured PCED slots rather than the
    // runtime 32-channel allocator. The later physical slot wins per LFO,
    // and the two final writes retain their relative slot order.
    {
        CTestSink firmwareLFOSink;
        CTX81ZEngine firmwareLFOEngine(&firmwareLFOSink);
        CTX81ZSysEx::TVoiceBank firmwareLFOBank = {};
        for (unsigned voice = 0; voice < CTX81ZEngine::VoicesPerBank; ++voice)
            MakeVoice(firmwareLFOBank.Voice[voice]);
        firmwareLFOBank.Voice[0][0x36] = 20;
        firmwareLFOBank.Voice[0][0x3B] = 0;
        firmwareLFOBank.Voice[1][0x36] = 70;
        firmwareLFOBank.Voice[1][0x3B] = 3;
        assert(firmwareLFOEngine.LoadVoiceBank(0, firmwareLFOBank));

        CTX81ZPerformance firmwareLFOPerformance;
        for (unsigned partNumber = 0; partNumber < CTX81ZEngine::PartCount;
             ++partNumber)
        {
            CTX81ZPerformance::TPart part;
            assert(firmwareLFOPerformance.GetPart(partNumber, &part));
            part.MaxNotes = partNumber < 2 ? 1 : 0;
            part.VoiceNumberMSB = 0;
            part.VoiceNumber = static_cast<uint8_t>(partNumber);
            part.LFOSelect = partNumber == 0 ? 1 : 2;
            assert(firmwareLFOPerformance.SetPart(partNumber, &part));
        }
        uint8_t firmwareLFOPCED[CTX81ZPerformance::DataSize];
        assert(firmwareLFOPerformance.ExportPCED(firmwareLFOPCED));
        assert(firmwareLFOEngine.LoadPerformanceEdit(firmwareLFOPCED));

        CTX81ZDelayOPZRegister::TResult expectedLFO1;
        CTX81ZDelayOPZRegister::TResult expectedLFO2;
        assert(CTX81ZDelayOPZRegister::Calculate(1, 20, 0, &expectedLFO1));
        assert(CTX81ZDelayOPZRegister::Calculate(2, 70, 3, &expectedLFO2));
        assert(expectedLFO1.Register == 0x18);
        assert(expectedLFO2.Register == 0x16);
        assert(LastRegisterData(firmwareLFOSink, 0x18) == expectedLFO1.Value);
        assert(LastRegisterData(firmwareLFOSink, 0x16) == expectedLFO2.Value);

        size_t lastLFO1Write = 0;
        size_t lastLFO2Write = 0;
        for (size_t i = 0; i < firmwareLFOSink.Writes.size(); ++i)
        {
            if (firmwareLFOSink.Writes[i].Address == 0x18) lastLFO1Write = i;
            if (firmwareLFOSink.Writes[i].Address == 0x16) lastLFO2Write = i;
        }
        assert(lastLFO1Write < lastLFO2Write);
    }

    return 0;
}

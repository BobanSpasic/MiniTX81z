#include "../src/tx81zopzdriver.h"
#include "../src/tx81zlfo.h"
#include "../src/tx81zdelayvoicesnapshot.h"
#include <assert.h>
#include <vector>
#include <string.h>

class CTestSink : public CTX81ZRegisterSink
{
public:
    struct TWrite { uint8_t Address; uint8_t Data; };
    std::vector<TWrite> Writes;
    bool WriteRegister(uint8_t address, uint8_t data) override
    {
        TWrite w = { address, data }; Writes.push_back(w); return true;
    }
};

static uint8_t FindWrite(const CTestSink &sink, uint8_t address, unsigned occurrence = 0)
{
    for (unsigned i = 0; i < sink.Writes.size(); ++i)
        if (sink.Writes[i].Address == address)
        {
            if (occurrence == 0) return sink.Writes[i].Data;
            --occurrence;
        }
    return 0xff;
}

int main()
{
    // F_9B02 runs after base global-LFO programming and overrides the
    // corresponding shared LFO registers with the final per-slot values.
    {
        CTestSink overrideSink;
        CTX81ZOPZDriver overrideDriver(&overrideSink);
        assert(overrideDriver.ProgramFirmwareLFOOverrides(0x03, 0x18, 1, 0x16, 5));
        assert(overrideSink.Writes.size() == 2);
        assert(overrideSink.Writes[0].Address == 0x18
               && overrideSink.Writes[0].Data == 0x18);
        assert(overrideSink.Writes[1].Address == 0x16
               && overrideSink.Writes[1].Data == 0x16);
        overrideSink.Writes.clear();
        assert(overrideDriver.ProgramFirmwareLFOOverrides(0x03, 0x28, 6, 0x26, 2));
        assert(overrideSink.Writes.size() == 2);
        assert(overrideSink.Writes[0].Address == 0x16
               && overrideSink.Writes[0].Data == 0x26);
        assert(overrideSink.Writes[1].Address == 0x18
               && overrideSink.Writes[1].Data == 0x28);
        overrideSink.Writes.clear();
        assert(overrideDriver.ProgramFirmwareLFOOverrides(0, 0xAA, 0, 0xBB, 0));
        assert(overrideSink.Writes.empty());
        assert(!overrideDriver.ProgramFirmwareLFOOverrides(0x80, 0, 0, 0, 0));
        assert(!overrideDriver.ProgramFirmwareLFOOverrides(0x03, 0, 8, 0, 0));
        assert(overrideSink.Writes.empty());
    }


    // Measured TX81Z LFO delay completion times (1/48 s ticks) and the
    // documented zero-then-linear pitch-depth ramp.
    uint16_t vibratoIncrement = 0;
    assert(CTX81ZLFO::GetSoftwareVibratoPhaseIncrement(0, &vibratoIncrement));
    assert(vibratoIncrement == 1);
    assert(CTX81ZLFO::GetSoftwareVibratoPhaseIncrement(1, &vibratoIncrement));
    assert(vibratoIncrement == 2);
    assert(CTX81ZLFO::GetSoftwareVibratoPhaseIncrement(2, &vibratoIncrement));
    assert(vibratoIncrement == 14);
    assert(CTX81ZLFO::GetSoftwareVibratoPhaseIncrement(99, &vibratoIncrement));
    assert(vibratoIncrement == 0x8cde);
    assert(!CTX81ZLFO::GetSoftwareVibratoPhaseIncrement(100, &vibratoIncrement));
    assert(!CTX81ZLFO::GetSoftwareVibratoPhaseIncrement(1, 0));
    assert(CTX81ZLFO::AdvanceSoftwareVibratoPhase(0xffff, 2) == 1);
    // F_9CF5 maps the voice's LFO Delay parameter to the initial M780E
    // fixed-point counter; this is distinct from measured wall-clock delay.
    uint16_t firmwareDelayCounter = 0;
    assert(CTX81ZLFO::GetFirmwareVibratoDelayInitialCounter(
        0, &firmwareDelayCounter));
    assert(firmwareDelayCounter == 0x1300);
    assert(CTX81ZLFO::GetFirmwareVibratoDelayInitialCounter(
        99, &firmwareDelayCounter));
    assert(firmwareDelayCounter == 0x0040);
    assert(CTX81ZLFO::GetFirmwareVibratoDelayInitialCounter(
        50, &firmwareDelayCounter));
    assert(firmwareDelayCounter == 0x0220);
    assert(!CTX81ZLFO::GetFirmwareVibratoDelayInitialCounter(
        100, &firmwareDelayCounter));
    assert(!CTX81ZLFO::GetFirmwareVibratoDelayInitialCounter(0, 0));

    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0x0000) == -128);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0x2000) == -64);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0x4000) == 0);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0x6000) == 64);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0x8000) == 127);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0xa000) == 63);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0xc000) == -1);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0xe000) == -65);
    assert(CTX81ZLFO::GetSoftwareVibratoTriangleSample(0xffff) == -128);
    // F_AAF7 saturates the two depth bytes, multiplies by the high byte
    // of M77A6, keeps the high scale byte, then uses the signed high byte
    // of the sample product and doubles it.
    assert(CTX81ZLFO::GetSoftwareVibratoPitchOffset(
        0x0000, 0, 0, 255) == 0);
    assert(CTX81ZLFO::GetSoftwareVibratoPitchOffset(
        0x0000, 255, 0, 255) == -254);
    assert(CTX81ZLFO::GetSoftwareVibratoPitchOffset(
        0x8000, 255, 0, 255) == 252);
    assert(CTX81ZLFO::GetSoftwareVibratoPitchOffset(
        0x0000, 200, 100, 255) == -254); // depth sum saturates at 255.
    assert(CTX81ZLFO::GetSoftwareVibratoPitchOffset(
        0x4000, 255, 0, 255) == 0);


    uint32_t delayFrames = 0;
    assert(CTX81ZLFO::GetDelayCompletionFrames(0, 48000, &delayFrames));
    assert(delayFrames == 0);
    assert(CTX81ZLFO::GetDelayCompletionFrames(1, 48000, &delayFrames));
    assert(delayFrames == 15000);
    assert(CTX81ZLFO::GetDelayCompletionFrames(99, 48000, &delayFrames));
    assert(delayFrames == 1022000);
    assert(CTX81ZLFO::GetDelayCompletionFrames(1, 96000, &delayFrames));
    assert(delayFrames == 30000);
    uint8_t delayScale = 0xff;
    assert(CTX81ZLFO::GetPitchDelayScale(1, 0, 48000, &delayScale));
    assert(delayScale == 0);
    assert(CTX81ZLFO::GetPitchDelayScale(1, 7500, 48000, &delayScale));
    assert(delayScale == 0);
    assert(CTX81ZLFO::GetPitchDelayScale(1, 12000, 48000, &delayScale));
    assert(delayScale == 76);
    assert(CTX81ZLFO::GetPitchDelayScale(1, 15000, 48000, &delayScale));
    assert(delayScale == 127);
    assert(CTX81ZLFO::GetPitchDelayScale(0, 0, 48000, &delayScale));
    assert(delayScale == 127);
    assert(!CTX81ZLFO::GetDelayCompletionFrames(100, 48000, &delayFrames));
    assert(!CTX81ZLFO::GetDelayCompletionFrames(1, 0, &delayFrames));
    assert(!CTX81ZLFO::GetPitchDelayScale(1, 0, 48000, 0));

    uint8_t raw[CTX81ZVoice::DataSize] = {0};
    raw[40] = 0x6d;
    raw[41] = 44; raw[42] = 55; raw[43] = 66; raw[44] = 77;
    raw[45] = 0x35; raw[46] = 24; raw[47] = 2; raw[48] = 0x1b; raw[49] = 33;
    for (unsigned i = 0; i < 6; ++i) raw[67 + i] = i + 1;
    raw[81] = 7;
    raw[30] = 10; raw[31] = 11; raw[32] = 12; raw[33] = 13; raw[34] = 14;
    raw[35] = 0; raw[36] = 0x40; raw[37] = 99; raw[38] = 0x2d; raw[39] = 0x13; // Detune 3 (centre), rate scaling 2.
    raw[79] = 0x2b; raw[80] = 0x73;
    raw[0] = raw[10] = raw[20] = 10;
    raw[73] = raw[75] = raw[77] = 0x20;
    raw[74] = raw[76] = raw[78] = 0x10;

    CTX81ZVoice voice(raw);
    CTX81ZPerformance::TPart part = {1, 0, 0, 0, 0, 127, 7, 24, 99, 3, 1, 0};
    CTestSink sink;
    CTX81ZOPZDriver driver(&sink);
    assert(driver.ProgramVoice(3, voice, part, 60, 127, 0));
    assert(sink.Writes.size() == 37);
    assert(sink.Writes[0].Address == 0x08 && sink.Writes[0].Data == 3);
    assert(FindWrite(sink, 0x23) == 0xad); // SY, right output, feedback and algorithm.
    assert(FindWrite(sink, 0x3b) == 0x31); // PMS=3, AMS=1.
    assert(FindWrite(sink, 0x5b) == 0x3b); // CRS=45 uses upper four bits in fixed mode.
    assert(FindWrite(sink, 0x7b) == 13); // Algorithm 6 adds 13 TL steps to OP1.
    assert(FindWrite(sink, 0x9b) == 0xaa);
    assert(FindWrite(sink, 0xbb) == 0x8b);
    assert(FindWrite(sink, 0xdb) == 0x0c); // Corrected CRS=45 decodes to DT2=0.
    assert(FindWrite(sink, 0xfb) == 0xed);
    assert(FindWrite(sink, 0x5b, 1) == 0xf3);
    assert(FindWrite(sink, 0xdb, 1) == 0xa7);
    assert(FindWrite(sink, 0x2b) == 0x50);
    assert(FindWrite(sink, 0x33) == 0x01);

    // PCED LFO Select routes PM and AM to shared LFO1/LFO2; off and
    // software VIB do not enable either shared hardware LFO.
    CTX81ZPerformance::TPart lfoPart = part;
    lfoPart.LFOSelect = 0;
    CTestSink lfoOffSink;
    CTX81ZOPZDriver lfoOffDriver(&lfoOffSink);
    assert(lfoOffDriver.ProgramVoice(0, voice, lfoPart, 60, 100));
    assert(FindWrite(lfoOffSink, 0x38) == 0x00);
    lfoPart.LFOSelect = 2;
    CTestSink lfo2Sink;
    CTX81ZOPZDriver lfo2Driver(&lfo2Sink);
    assert(lfo2Driver.ProgramVoice(0, voice, lfoPart, 60, 100));
    assert(FindWrite(lfo2Sink, 0x38) == 0xb9);
    lfoPart.LFOSelect = 3;
    CTestSink vibSink;
    CTX81ZOPZDriver vibDriver(&vibSink);
    assert(vibDriver.ProgramVoice(0, voice, lfoPart, 60, 100));
    assert(FindWrite(vibSink, 0x38) == 0x00);




    // Yamaha DET=0..6 maps to the chip's DT1 encoding with 3 as neutral.
    static const uint8_t expectedDT1[7] = {7, 6, 5, 0, 1, 2, 3};
    for (unsigned detune = 0; detune < 7; ++detune)
    {
        uint8_t detuneRaw[CTX81ZVoice::DataSize] = {0};
        detuneRaw[39] = static_cast<uint8_t>(detune);
        CTX81ZVoice detuneVoice(detuneRaw);
        CTestSink detuneSink;
        CTX81ZOPZDriver detuneDriver(&detuneSink);
        assert(detuneDriver.ProgramVoice(0, detuneVoice, part, 60, 127));
        assert(FindWrite(detuneSink, 0x58) == static_cast<uint8_t>(expectedDT1[detune] << 4));
    }



    uint8_t ratioRegisterRaw[CTX81ZVoice::DataSize] = {0};
    ratioRegisterRaw[38] = 45; // OP1 ratio 15.00
    ratioRegisterRaw[39] = 3;  // DET=3 (neutral)
    CTX81ZVoice ratioRegisterVoice(ratioRegisterRaw);
    CTestSink ratioRegisterSink;
    CTX81ZOPZDriver ratioRegisterDriver(&ratioRegisterSink);
    assert(ratioRegisterDriver.ProgramVoice(0, ratioRegisterVoice, part, 60, 127));
    assert(FindWrite(ratioRegisterSink, 0x58) == 0x0f);

    // ACED FIN (RATIO) is an additional four-bit ratio component layered
    // over the base VCED CRS value. Verify both operator-frequency writes
    // for every coarse VCED code and every ACED fine value.
    for (unsigned coarseRatio = 0; coarseRatio < 64; ++coarseRatio)
    {
        for (unsigned fineRatio = 0; fineRatio < 16; ++fineRatio)
        {
            uint8_t ratioFineRaw[CTX81ZVoice::DataSize] = {0};
            ratioFineRaw[38] = static_cast<uint8_t>(coarseRatio); // OP1 VCED CRS
            ratioFineRaw[39] = 3; // Neutral operator DET
            ratioFineRaw[80] = static_cast<uint8_t>(fineRatio); // OP1 ACED FIN
            CTX81ZVoice ratioFineVoice(ratioFineRaw);
            CTX81ZVoice::TOperator ratioOperator;
            assert(ratioFineVoice.GetOperator(0, &ratioOperator));
            CTestSink ratioFineSink;
            CTX81ZOPZDriver ratioFineDriver(&ratioFineSink);
            assert(ratioFineDriver.ProgramVoice(0, ratioFineVoice, part, 60, 127));
            assert(FindWrite(ratioFineSink, 0x58, 0) == ratioOperator.Multiple);
            assert(FindWrite(ratioFineSink, 0x58, 1)
                == static_cast<uint8_t>(0x80 | fineRatio));
        }
    }

    // In fixed-frequency mode CRS uses the upper four bits of the 0..63
    // parameter; the bottom two bits are ignored by the TX81Z.
    for (unsigned frequency = 0; frequency < 64; ++frequency)
    {
        uint8_t fixedRaw[CTX81ZVoice::DataSize] = {0};
        fixedRaw[38] = static_cast<uint8_t>(frequency); // OP1 CRS(FIX)
        fixedRaw[79] = 0x2b; // OP1 fixed mode, range 3 (2 kHz range)
        CTX81ZVoice fixedVoice(fixedRaw);
        CTestSink fixedSink;
        CTX81ZOPZDriver fixedDriver(&fixedSink);
        assert(fixedDriver.ProgramVoice(0, fixedVoice, part, 60, 127));
        assert(FindWrite(fixedSink, 0x58) == static_cast<uint8_t>(0x30 | (frequency >> 2)));
    }

    // Fixed-frequency operator pitch is selected by its own operator
    // frequency/range registers. The YM2414-LLE reference backend's
    // frequency generator uses its fixed-mode path (FNUM=1200 and the
    // operator range field) rather than the channel key-code block.
    // Channel key-code registers are still programmed for the channel, but
    // changing the MIDI note must not rewrite the fixed operator frequency.
    uint8_t fixedNoteRaw[CTX81ZVoice::DataSize] = {0};
    fixedNoteRaw[38] = 36; // OP1 CRS(FIX)
    fixedNoteRaw[79] = 0x2b; // OP1 fixed mode, range 3
    CTX81ZVoice fixedNoteVoice(fixedNoteRaw);
    CTestSink fixedLowNoteSink;
    CTX81ZOPZDriver fixedLowNoteDriver(&fixedLowNoteSink);
    assert(fixedLowNoteDriver.ProgramVoice(0, fixedNoteVoice, part, 24, 127));
    CTestSink fixedHighNoteSink;
    CTX81ZOPZDriver fixedHighNoteDriver(&fixedHighNoteSink);
    assert(fixedHighNoteDriver.ProgramVoice(0, fixedNoteVoice, part, 84, 127));
    assert(FindWrite(fixedLowNoteSink, 0x58) == FindWrite(fixedHighNoteSink, 0x58));
    assert(FindWrite(fixedLowNoteSink, 0x58, 1) == FindWrite(fixedHighNoteSink, 0x58, 1));
    assert(FindWrite(fixedLowNoteSink, 0x28) != FindWrite(fixedHighNoteSink, 0x28));

    // Pitch bend also changes the channel key-code/fraction registers, but
    // must not alter the fixed-frequency operator's own coarse/range or
    // fixed-mode enable bit. Exercise both asymmetric MIDI endpoints and
    // intermediate bends with the maximum documented voice bend range.
    fixedNoteRaw[47] = 12;
    CTX81ZVoice fixedBendVoice(fixedNoteRaw);
    CTX81ZPerformance::TPart fixedBendPart = part;
    fixedBendPart.NoteShift = 24;
    fixedBendPart.Detune = 7;
    fixedBendPart.OutputAssign = 3;
    static const int16_t fixedBends[] = {-8192, -4096, 0, 4096, 8191};
    uint8_t fixedCoarse = 0;
    uint8_t fixedAR = 0;
    uint8_t fixedWaveFine = 0;
    for (unsigned bendIndex = 0;
         bendIndex < sizeof(fixedBends) / sizeof(fixedBends[0]);
         ++bendIndex)
    {
        CTestSink fixedBendSink;
        CTX81ZOPZDriver fixedBendDriver(&fixedBendSink);
        assert(fixedBendDriver.ProgramVoice(0, fixedBendVoice, fixedBendPart,
                                            60, 127, fixedBends[bendIndex]));
        const uint8_t coarse = FindWrite(fixedBendSink, 0x58, 0);
        const uint8_t ar = FindWrite(fixedBendSink, 0x98);
        const uint8_t waveFine = FindWrite(fixedBendSink, 0x58, 1);
        assert((ar & 0x20) != 0); // Operator remains in fixed-frequency mode.
        if (bendIndex == 0)
        {
            fixedCoarse = coarse;
            fixedAR = ar;
            fixedWaveFine = waveFine;
        }
        else
        {
            assert(coarse == fixedCoarse);
            assert(ar == fixedAR);
            assert(waveFine == fixedWaveFine);
        }
    }

    // The TX81Z OUT-to-TL curve is linear above OUT=20 and becomes
    // progressively steeper below that point.
    uint8_t curveRaw[CTX81ZVoice::DataSize] = {0};
    curveRaw[7] = 99;  // OP4
    curveRaw[17] = 20; // OP2
    curveRaw[27] = 19; // OP3
    curveRaw[37] = 0;  // OP1
    CTX81ZVoice curveVoice(curveRaw);
    CTestSink curveSink;
    CTX81ZOPZDriver curveDriver(&curveSink);
    assert(curveDriver.ProgramVoice(0, curveVoice, part, 60, 127));
    assert(FindWrite(curveSink, 0x78) == 127);
    // YM2414 operator slots are OP4, OP1, OP3, OP2 in ascending register order.
    assert(FindWrite(curveSink, 0x68) == 79);
    assert(FindWrite(curveSink, 0x70) == 81);
    assert(FindWrite(curveSink, 0x60) == 0);

    // Algorithm-dependent TL offsets and carrier-only part-volume scaling.
    static const uint8_t expectedOffsets[8][4] = {
        {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},
        {8, 0, 8, 0}, {13, 13, 13, 0}, {13, 13, 13, 0}, {16, 16, 16, 16}
    };
    for (unsigned algorithm = 0; algorithm < 8; ++algorithm)
    {
        uint8_t algorithmRaw[CTX81ZVoice::DataSize] = {0};
        algorithmRaw[7] = algorithmRaw[17] = algorithmRaw[27] = algorithmRaw[37] = 99;
        algorithmRaw[40] = static_cast<uint8_t>(algorithm);
        CTX81ZVoice algorithmVoice(algorithmRaw);
        CTestSink algorithmSink;
        CTX81ZOPZDriver algorithmDriver(&algorithmSink);
        assert(algorithmDriver.ProgramVoice(0, algorithmVoice, part, 60, 127));
        assert(FindWrite(algorithmSink, 0x78) == expectedOffsets[algorithm][0]);
        assert(FindWrite(algorithmSink, 0x70) == expectedOffsets[algorithm][2]);
        assert(FindWrite(algorithmSink, 0x68) == expectedOffsets[algorithm][1]);
        assert(FindWrite(algorithmSink, 0x60) == expectedOffsets[algorithm][3]);
    }

    uint8_t volumeRaw[CTX81ZVoice::DataSize] = {0};
    volumeRaw[7] = volumeRaw[17] = volumeRaw[27] = volumeRaw[37] = 99;
    CTX81ZVoice volumeVoice(volumeRaw);
    CTX81ZPerformance::TPart mutedPart = part;
    mutedPart.Volume = 0;
    CTestSink volumeSink;
    CTX81ZOPZDriver volumeDriver(&volumeSink);
    assert(volumeDriver.ProgramVoice(0, volumeVoice, mutedPart, 60, 127));
    assert(FindWrite(volumeSink, 0x78) == 127); // OP1 is the only carrier in algorithm 1.
    assert(FindWrite(volumeSink, 0x70) == 0);
    assert(FindWrite(volumeSink, 0x68) == 0);
    assert(FindWrite(volumeSink, 0x60) == 0);


    // TX81Z measured KVS attenuation (interpolated between published anchors).
    uint8_t kvsRaw[CTX81ZVoice::DataSize] = {0};
    kvsRaw[36] = 7;  // OP1 KVS=7
    kvsRaw[37] = 99; // OUT=99
    CTX81ZVoice kvsVoice(kvsRaw);
    CTestSink kvsLowSink;
    CTX81ZOPZDriver kvsLowDriver(&kvsLowSink);
    assert(kvsLowDriver.ProgramVoice(0, kvsVoice, part, 60, 1));
    assert(FindWrite(kvsLowSink, 0x78) == 84);
    CTestSink kvsMidSink;
    CTX81ZOPZDriver kvsMidDriver(&kvsMidSink);
    assert(kvsMidDriver.ProgramVoice(0, kvsVoice, part, 60, 49));
    assert(FindWrite(kvsMidSink, 0x78) == 28);
    CTestSink kvsHighSink;
    CTX81ZOPZDriver kvsHighDriver(&kvsHighSink);
    assert(kvsHighDriver.ProgramVoice(0, kvsVoice, part, 60, 127));
    assert(FindWrite(kvsHighSink, 0x78) == 0);

    kvsRaw[36] = 1; // KVS=1
    CTX81ZVoice kvsOneVoice(kvsRaw);
    CTestSink kvsOneSink;
    CTX81ZOPZDriver kvsOneDriver(&kvsOneSink);
    assert(kvsOneDriver.ProgramVoice(0, kvsOneVoice, part, 60, 1));
    assert(FindWrite(kvsOneSink, 0x78) == 18);


    // Regression-check every published TX81Z KVS measurement anchor, for
    // all seven sensitivity settings. These are measured hardware values;
    // interpolation is tested separately by the production helper's use.
    static const uint8_t kvsVelocities[17] = {
        1, 9, 17, 25, 33, 41, 49, 57, 65,
        73, 81, 89, 97, 105, 113, 121, 127
    };
    static const uint8_t kvsAnchors[17][7] = {
        {18,29,40,51,62,73,84},
        {15,23,31,39,47,55,63},
        {13,20,26,33,39,46,52},
        {12,18,23,28,34,39,44},
        {11,16,20,25,29,33,38},
        {11,14,18,22,25,29,33},
        {10,13,16,19,22,25,28},
        {10,12,15,17,20,22,25},
        {9,11,13,15,17,19,21},
        {8,10,11,13,14,16,17},
        {8,9,10,11,11,12,13},
        {8,8,9,9,10,10,11},
        {7,7,7,8,8,8,8},
        {7,7,6,6,6,6,5},
        {6,6,5,5,4,4,3},
        {6,5,5,4,3,2,1},
        {6,5,4,3,2,1,0}
    };
    for (unsigned sensitivity = 1; sensitivity <= 7; ++sensitivity)
    {
        kvsRaw[36] = static_cast<uint8_t>(sensitivity);
        CTX81ZVoice anchorVoice(kvsRaw);
        for (unsigned row = 0; row < 17; ++row)
        {
            CTestSink anchorSink;
            CTX81ZOPZDriver anchorDriver(&anchorSink);
            assert(anchorDriver.ProgramVoice(0, anchorVoice, part, 60,
                                             kvsVelocities[row]));
            assert(FindWrite(anchorSink, 0x78) == kvsAnchors[row][sensitivity - 1]);
        }
    }

    // Verify all 27 measured note-group anchors in each of the five measured
    // key-level-scaling rows (LS 0, 25, 50, 75, 99).
    static const uint8_t lsSettings[5] = {0, 25, 50, 75, 99};
    static const uint8_t lsAnchors[5][27] = {
        {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,1,1,1,1,2,2,2,3,4,4,5,7,8,10,11,14,16,20,23,28,31},
        {0,0,1,1,1,1,2,2,2,3,4,4,5,7,8,9,11,14,16,20,23,28,33,40,47,56,63},
        {0,1,1,1,2,2,3,3,4,5,6,7,8,10,12,14,17,21,25,30,35,42,50,60,71,84,96},
        {0,1,1,2,2,3,3,4,5,6,7,9,11,13,16,19,23,28,33,39,47,56,66,79,94,111,127}
    };
    uint8_t lsAnchorRaw[CTX81ZVoice::DataSize] = {0};
    lsAnchorRaw[37] = 99;
    for (unsigned row = 0; row < 5; ++row)
    {
        lsAnchorRaw[35] = lsSettings[row];
        CTX81ZVoice anchorVoice(lsAnchorRaw);
        for (unsigned column = 0; column < 27; ++column)
        {
            CTestSink anchorSink;
            CTX81ZOPZDriver anchorDriver(&anchorSink);
            const uint8_t note = static_cast<uint8_t>(30 + 3 * column);
            assert(anchorDriver.ProgramVoice(0, anchorVoice, part, note, 127));
            assert(FindWrite(anchorSink, 0x78) == lsAnchors[row][column]);
        }
    }

    // High VMEM byte-9 bits are reserved in DX11/TX81Z and must not be
    // interpreted as negative KVS/LS flags (those belong to another profile).
    kvsRaw[36] = 7;
    kvsRaw[37] = 0;
    kvsRaw[39] = 0x20;
    CTX81ZVoice negativeKvsVoice(kvsRaw);
    CTX81ZVoice::TOperator invalidSignedOperator;
    assert(!negativeKvsVoice.GetOperator(0, &invalidSignedOperator));


    // TX81Z measured key-level scaling is asymmetric: its reference point
    // is around MIDI note 30, not note 60.
    uint8_t klsRaw[CTX81ZVoice::DataSize] = {0};
    klsRaw[35] = 99; // OP1 LS=99
    klsRaw[37] = 99; // OUT=99
    CTX81ZVoice klsVoice(klsRaw);
    CTestSink klsLowSink;
    CTX81ZOPZDriver klsLowDriver(&klsLowSink);
    assert(klsLowDriver.ProgramVoice(0, klsVoice, part, 30, 127));
    assert(FindWrite(klsLowSink, 0x78) == 0);
    CTestSink klsMiddleSink;
    CTX81ZOPZDriver klsMiddleDriver(&klsMiddleSink);
    assert(klsMiddleDriver.ProgramVoice(0, klsVoice, part, 60, 127));
    assert(FindWrite(klsMiddleSink, 0x78) == 7);
    CTestSink klsHighSink;
    CTX81ZOPZDriver klsHighDriver(&klsHighSink);
    assert(klsHighDriver.ProgramVoice(0, klsVoice, part, 108, 127));
    assert(FindWrite(klsHighSink, 0x78) == 127);

    klsRaw[35] = 75;
    CTX81ZVoice kls75Voice(klsRaw);
    CTestSink kls75Sink;
    CTX81ZOPZDriver kls75Driver(&kls75Sink);
    assert(kls75Driver.ProgramVoice(0, kls75Voice, part, 60, 127));
    assert(FindWrite(kls75Sink, 0x78) == 6);
    assert(kls75Driver.ProgramVoice(0, kls75Voice, part, 108, 127));
    assert(FindWrite(kls75Sink, 0x78, 1) == 96);

    klsRaw[35] = 50;
    CTX81ZVoice kls50Voice(klsRaw);
    CTestSink kls50Sink;
    CTX81ZOPZDriver kls50Driver(&kls50Sink);
    assert(kls50Driver.ProgramVoice(0, kls50Voice, part, 60, 127));
    assert(FindWrite(kls50Sink, 0x78) == 4);

    klsRaw[35] = 25;
    CTX81ZVoice kls25Voice(klsRaw);
    CTestSink kls25Sink;
    CTX81ZOPZDriver kls25Driver(&kls25Sink);
    assert(kls25Driver.ProgramVoice(0, kls25Voice, part, 60, 127));
    assert(FindWrite(kls25Sink, 0x78) == 2);

    klsRaw[35] = 0;
    CTX81ZVoice klsZeroVoice(klsRaw);
    CTestSink klsZeroSink;
    CTX81ZOPZDriver klsZeroDriver(&klsZeroSink);
    assert(klsZeroDriver.ProgramVoice(0, klsZeroVoice, part, 108, 127));
    assert(FindWrite(klsZeroSink, 0x78) == 0);

    // DX11/TX81Z does not define negative key-level or key-velocity flags.
    klsRaw[35] = 99;
    klsRaw[37] = 0;
    klsRaw[39] = 0x40;
    CTX81ZVoice negativeKlsVoice(klsRaw);
    assert(!negativeKlsVoice.GetOperator(0, &invalidSignedOperator));

    uint8_t signedRaw[CTX81ZVoice::DataSize] = {0};
    signedRaw[35] = 99; // OP1 level scaling
    signedRaw[36] = 7;  // OP1 KVS
    signedRaw[37] = 99; // OP1 output level
    CTX81ZVoice positiveVoice(signedRaw);
    CTestSink positiveSink;
    CTX81ZOPZDriver positiveDriver(&positiveSink);
    assert(positiveDriver.ProgramVoice(3, positiveVoice, part, 72, 0));
    assert(FindWrite(positiveSink, 0x7b) == 100); // KVS=7 (84) + KLS=99 at note 72 (16).

    signedRaw[39] = 0x60; // reserved DX11/TX81Z VMEM bits
    CTX81ZVoice negativeVoice(signedRaw);
    assert(!negativeVoice.GetOperator(0, &invalidSignedOperator));


    // OPZ key-code conversion: cover every supported semitone rather than
    // checking only the middle-C example above. Voice transpose and part
    // note shift are both at their neutral value (24).
    static const uint8_t expectedKeyNibble[12] =
        {0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14};
    uint8_t pitchRaw[CTX81ZVoice::DataSize] = {0};
    pitchRaw[46] = 24; // Neutral voice transpose.
    pitchRaw[47] = 0;  // No pitch-bend range for the semitone sweep.
    CTX81ZVoice pitchVoice(pitchRaw);
    for (unsigned outputAssign = 0; outputAssign < 4; ++outputAssign)
    {
        CTX81ZPerformance::TPart pitchPart = part;
        pitchPart.NoteShift = 24; // Neutral part note shift.
        pitchPart.Detune = 7;     // Neutral part detune.
        pitchPart.OutputAssign = static_cast<uint8_t>(outputAssign);
        const uint8_t fractionFlag =
            (((outputAssign >> 1) & 1) == (outputAssign & 1)) ? 1 : 0;
        for (unsigned note = 0; note <= 95; ++note)
        {
            CTestSink pitchSink;
            CTX81ZOPZDriver pitchDriver(&pitchSink);
            assert(pitchDriver.ProgramVoice(2, pitchVoice, pitchPart,
                                            static_cast<uint8_t>(note), 127));
            const uint8_t expectedCode = static_cast<uint8_t>(
                ((note / 12) << 4) | expectedKeyNibble[note % 12]);
            assert(FindWrite(pitchSink, 0x2a) == expectedCode);
            // TX81Z output assignment is split across the OPZ channel's
            // right-output select bit and the key-fraction register's
            // stereo/mono routing bit. Check all four PCED values.
            assert((FindWrite(pitchSink, 0x22) & 0x80)
                   == ((outputAssign & 1) ? 0x80 : 0x00));
            assert(FindWrite(pitchSink, 0x32) == fractionFlag);
        }
    }

    // Notes outside the YM2414's 0..95 key-code range clamp at both ends.
    for (unsigned noteIndex = 0; noteIndex < 2; ++noteIndex)
    {
        CTestSink clampSink;
        CTX81ZOPZDriver clampDriver(&clampSink);
        const uint8_t note = noteIndex == 0 ? 0 : 127;
        CTX81ZPerformance::TPart clampPart = part;
        clampPart.NoteShift = 24;
        clampPart.Detune = 7;
        assert(clampDriver.ProgramVoice(1, pitchVoice, clampPart, note, 127));
        assert(FindWrite(clampSink, 0x29) ==
               static_cast<uint8_t>(noteIndex == 0 ? 0x00 : 0x7e));
    }

    // The fractional register carries pitch-bend fractions, and bend limits
    // are asymmetric in MIDI (-8192..8191). A one-semitone bend range makes
    // the half-range values an exact half semitone.
    pitchRaw[47] = 1;
    CTX81ZVoice bendVoice(pitchRaw);
    CTX81ZPerformance::TPart bendPart = part;
    bendPart.NoteShift = 24;
    bendPart.Detune = 7;
    bendPart.OutputAssign = 3;
    CTestSink bendUpSink;
    CTX81ZOPZDriver bendUpDriver(&bendUpSink);
    assert(bendUpDriver.ProgramVoice(0, bendVoice, bendPart, 60, 127, 4096));
    assert(FindWrite(bendUpSink, 0x28) == 0x50);
    assert(FindWrite(bendUpSink, 0x30) == 0x81); // +1/2 semitone.
    CTestSink bendDownSink;
    CTX81ZOPZDriver bendDownDriver(&bendDownSink);
    assert(bendDownDriver.ProgramVoice(0, bendVoice, bendPart, 60, 127, -4096));
    assert(FindWrite(bendDownSink, 0x28) == 0x4e);
    assert(FindWrite(bendDownSink, 0x30) == 0x81); // -1/2 semitone.
    CTestSink bendMaxSink;
    CTX81ZOPZDriver bendMaxDriver(&bendMaxSink);
    assert(bendMaxDriver.ProgramVoice(0, bendVoice, bendPart, 60, 127, 32767));
    assert(FindWrite(bendMaxSink, 0x28) == 0x50);
    assert(FindWrite(bendMaxSink, 0x30) == 0xfd); // Input clamps to +8191.
    CTestSink bendMinSink;
    CTX81ZOPZDriver bendMinDriver(&bendMinSink);
    assert(bendMinDriver.ProgramVoice(0, bendVoice, bendPart, 60, 127, -32768));
    assert(FindWrite(bendMinSink, 0x28) == 0x4e);
    assert(FindWrite(bendMinSink, 0x30) == 0x01); // Input clamps to -8192.

    // Yamaha documents the voice pitch-bend range as 0..12 semitones.
    // Exercise both asymmetric MIDI endpoints for every documented setting.
    for (unsigned range = 0; range <= 12; ++range)
    {
        uint8_t rangeRaw[CTX81ZVoice::DataSize] = {0};
        rangeRaw[46] = 24;
        rangeRaw[47] = static_cast<uint8_t>(range);
        CTX81ZVoice rangeVoice(rangeRaw);
        CTX81ZPerformance::TPart rangePart = part;
        rangePart.NoteShift = 24;
        rangePart.Detune = 7;
        rangePart.OutputAssign = 3;

        CTestSink upSink;
        CTX81ZOPZDriver upDriver(&upSink);
        assert(upDriver.ProgramVoice(0, rangeVoice, rangePart, 60, 127, 8191));
        const unsigned upNote = range == 0 ? 60 : 60 + range - 1;
        const uint8_t upCode = static_cast<uint8_t>(
            ((upNote / 12) << 4) | expectedKeyNibble[upNote % 12]);
        assert(FindWrite(upSink, 0x28) == upCode);
        assert(FindWrite(upSink, 0x30) == static_cast<uint8_t>(range == 0 ? 0x01 : 0xfd));

        CTestSink downSink;
        CTX81ZOPZDriver downDriver(&downSink);
        assert(downDriver.ProgramVoice(0, rangeVoice, rangePart, 60, 127, -8192));
        const unsigned downNote = 60 - range;
        const uint8_t downCode = static_cast<uint8_t>(
            ((downNote / 12) << 4) | expectedKeyNibble[downNote % 12]);
        assert(FindWrite(downSink, 0x28) == downCode);
        assert(FindWrite(downSink, 0x30) == 0x01);
    }

    // The documented voice transpose and performance note-shift ranges are
    // each 0..48 with centre 24. Sweep them independently around MIDI note 60.
    for (unsigned transpose = 0; transpose <= 48; ++transpose)
    {
        uint8_t transposeRaw[CTX81ZVoice::DataSize] = {0};
        transposeRaw[46] = static_cast<uint8_t>(transpose);
        CTX81ZVoice transposeVoice(transposeRaw);
        CTX81ZPerformance::TPart transposePart = part;
        transposePart.NoteShift = 24;
        transposePart.Detune = 7;
        transposePart.OutputAssign = 3;
        CTestSink transposeSink;
        CTX81ZOPZDriver transposeDriver(&transposeSink);
        assert(transposeDriver.ProgramVoice(0, transposeVoice, transposePart, 60, 127));
        const unsigned expectedNote = 60 + transpose - 24;
        const uint8_t expectedCode = static_cast<uint8_t>(
            ((expectedNote / 12) << 4) | expectedKeyNibble[expectedNote % 12]);
        assert(FindWrite(transposeSink, 0x28) == expectedCode);
        assert(FindWrite(transposeSink, 0x30) == 0x01);
    }
    for (unsigned noteShift = 0; noteShift <= 48; ++noteShift)
    {
        CTX81ZPerformance::TPart shiftPart = part;
        shiftPart.NoteShift = static_cast<uint8_t>(noteShift);
        shiftPart.Detune = 7;
        shiftPart.OutputAssign = 3;
        CTestSink shiftSink;
        CTX81ZOPZDriver shiftDriver(&shiftSink);
        assert(shiftDriver.ProgramVoice(0, pitchVoice, shiftPart, 60, 127));
        const unsigned expectedNote = 60 + noteShift - 24;
        const uint8_t expectedCode = static_cast<uint8_t>(
            ((expectedNote / 12) << 4) | expectedKeyNibble[expectedNote % 12]);
        assert(FindWrite(shiftSink, 0x28) == expectedCode);
        assert(FindWrite(shiftSink, 0x30) == 0x01);
    }

    // Combined minimum/maximum transposition must clamp before encoding.
    uint8_t extremeRaw[CTX81ZVoice::DataSize] = {0};
    extremeRaw[46] = 0;
    CTX81ZVoice lowExtremeVoice(extremeRaw);
    CTX81ZPerformance::TPart lowExtremePart = part;
    lowExtremePart.NoteShift = 0;
    lowExtremePart.Detune = 7;
    lowExtremePart.OutputAssign = 3;
    CTestSink lowExtremeSink;
    CTX81ZOPZDriver lowExtremeDriver(&lowExtremeSink);
    assert(lowExtremeDriver.ProgramVoice(0, lowExtremeVoice, lowExtremePart, 0, 127));
    assert(FindWrite(lowExtremeSink, 0x28) == 0x00);
    assert(FindWrite(lowExtremeSink, 0x30) == 0x01);

    extremeRaw[46] = 48;
    CTX81ZVoice highExtremeVoice(extremeRaw);
    CTX81ZPerformance::TPart highExtremePart = part;
    highExtremePart.NoteShift = 48;
    highExtremePart.Detune = 7;
    highExtremePart.OutputAssign = 3;
    CTestSink highExtremeSink;
    CTX81ZOPZDriver highExtremeDriver(&highExtremeSink);
    assert(highExtremeDriver.ProgramVoice(0, highExtremeVoice, highExtremePart, 127, 127));
    assert(FindWrite(highExtremeSink, 0x28) == 0x7e);
    assert(FindWrite(highExtremeSink, 0x30) == 0xfd);

    // Part detune spans the full decoded 0..14 range around centre 7.
    for (unsigned detune = 0; detune <= 14; ++detune)
    {
        CTestSink detunePitchSink;
        CTX81ZOPZDriver detunePitchDriver(&detunePitchSink);
        CTX81ZPerformance::TPart detunePart = part;
        detunePart.NoteShift = 24;
        detunePart.Detune = static_cast<uint8_t>(detune);
        detunePart.OutputAssign = 3;
        assert(detunePitchDriver.ProgramVoice(0, pitchVoice, detunePart, 60, 127));
        const int frequency = 60 * 128 + (static_cast<int>(detune) - 7) * 8;
        const uint8_t expectedCode = static_cast<uint8_t>(
            (((static_cast<unsigned>(frequency) >> 7) / 12) << 4)
            | expectedKeyNibble[(static_cast<unsigned>(frequency) >> 7) % 12]);
        const uint8_t expectedFraction = static_cast<uint8_t>(
            ((frequency << 1) & 0xfc) | 1);
        assert(FindWrite(detunePitchSink, 0x28) == expectedCode);
        assert(FindWrite(detunePitchSink, 0x30) == expectedFraction);
    }

    // Voice transpose and part note shift are independent additive offsets.
    for (unsigned transpose = 0; transpose <= 48; transpose += 24)
    {
        for (unsigned noteShift = 0; noteShift <= 48; noteShift += 24)
        {
            uint8_t transposeRaw[CTX81ZVoice::DataSize] = {0};
            transposeRaw[46] = static_cast<uint8_t>(transpose);
            CTX81ZVoice transposeVoice(transposeRaw);
            CTX81ZPerformance::TPart transposePart = part;
            transposePart.NoteShift = static_cast<uint8_t>(noteShift);
            transposePart.Detune = 7;
            transposePart.OutputAssign = 3;
            CTestSink transposeSink;
            CTX81ZOPZDriver transposeDriver(&transposeSink);
            assert(transposeDriver.ProgramVoice(0, transposeVoice, transposePart,
                                                60, 127));
            unsigned expectedNote = static_cast<unsigned>(
                60 + static_cast<int>(transpose) - 24
                   + static_cast<int>(noteShift) - 24);
            if (expectedNote > 95) expectedNote = 95;
            const uint8_t expectedCode = static_cast<uint8_t>(
                ((expectedNote / 12) << 4) | expectedKeyNibble[expectedNote % 12]);
            assert(FindWrite(transposeSink, 0x28) == expectedCode);
            const uint8_t expectedFraction = static_cast<uint8_t>(expectedNote == 95 ? 0xfd : 0x01);
            assert(FindWrite(transposeSink, 0x30) == expectedFraction);
        }
    }

    assert(driver.KeyOn(3));
    assert(sink.Writes.back().Address == 0x08 && sink.Writes.back().Data == 0x7b);
    assert(driver.KeyOff(3));
    assert(sink.Writes.back().Address == 0x08 && sink.Writes.back().Data == 0x03);

    sink.Writes.clear();
    assert(driver.SetLevel(3, voice, part, 60, 100));
    assert(FindWrite(sink, 0x7b) != 0xff);
    assert(driver.SetController(3, voice, part, 127, 0, 0, 0));
    assert(FindWrite(sink, 0x19) != 0xff);
    CTX81ZPerformance::TPart lfo2ControllerPart = part;
    lfo2ControllerPart.LFOSelect = 2;
    CTestSink lfo2ControllerSink;
    CTX81ZOPZDriver lfo2ControllerDriver(&lfo2ControllerSink);
    assert(lfo2ControllerDriver.SetController(3, voice, lfo2ControllerPart, 127, 0, 0, 0));
    assert(FindWrite(lfo2ControllerSink, 0x17) != 0xff);
    assert(FindWrite(lfo2ControllerSink, 0x19) == 0xff);
    CTX81ZPerformance::TPart lfoOffControllerPart = part;
    lfoOffControllerPart.LFOSelect = 0;
    CTestSink lfoOffControllerSink;
    CTX81ZOPZDriver lfoOffControllerDriver(&lfoOffControllerSink);
    assert(lfoOffControllerDriver.SetController(3, voice, lfoOffControllerPart, 127, 0, 0, 0));

    assert(lfoOffControllerSink.Writes.empty());

    // Controller contributions are additive (MW + BC + FC), not a max of
    // the three sources. These expected register values follow the TX81Z
    // expo(), PMD accumulation and nonlinear AMD lookup-table equations.
    uint8_t controllerRaw[CTX81ZVoice::DataSize];
    for (unsigned i = 0; i < CTX81ZVoice::DataSize; ++i)
        controllerRaw[i] = raw[i];
    controllerRaw[43] = 66; // Basic PMD.
    controllerRaw[44] = 77; // Basic AMD.
    controllerRaw[51] = 10; controllerRaw[52] = 11; // MW pitch / amplitude.
    controllerRaw[53] = 12; controllerRaw[54] = 13; // BC pitch / amplitude.
    controllerRaw[82] = 14; controllerRaw[83] = 15; // FC pitch / amplitude.
    CTX81ZVoice controllerVoice(controllerRaw);
    CTestSink additiveControllerSink;
    CTX81ZOPZDriver additiveControllerDriver(&additiveControllerSink);
    assert(additiveControllerDriver.SetController(3, controllerVoice, part,
        127, 64, 32, 0));
    assert(FindWrite(additiveControllerSink, 0x19, 0) == 86); // AMD.
    assert(FindWrite(additiveControllerSink, 0x19, 1) == 0xec); // PMD = 108.


    // The OPZ level writer accepts independent per-operator attenuation
    // without misusing MIDI velocity. This is the destination for the
    // firmware-derived Delay operator-level calculation.
    {
        uint8_t delayAttenuation[4] = { 5, 9, 13, 17 };
        uint8_t invalidDelayAttenuation[4] = { 0, 0, 128, 0 };
        uint8_t delayRaw[CTX81ZVoice::DataSize] = {0};
        delayRaw[40] = 0;
        for (unsigned op = 0; op < 4; ++op)
        {
            const unsigned rawOffset = (3 - op) * 10;
            delayRaw[rawOffset + 7] = 80;
        }
        CTX81ZVoice delayVoice(delayRaw);
        CTX81ZPerformance::TPart delayPart = part;
        delayPart.Volume = 99;
        CTestSink delaySink;
        CTX81ZOPZDriver delayDriver(&delaySink);
        assert(delayDriver.SetLevel(0, delayVoice, delayPart, 60, 127,
                                    0, 0, false, delayAttenuation));
        assert(FindWrite(delaySink, 0x78) == 24);
        assert(FindWrite(delaySink, 0x70) == 28);
        assert(FindWrite(delaySink, 0x68) == 32);
        assert(FindWrite(delaySink, 0x60) == 36);
        uint8_t saturatingAttenuation[4] = { 127, 127, 127, 127 };
        delaySink.Writes.clear();
        assert(delayDriver.SetLevel(0, delayVoice, delayPart, 60, 127,
                                    0, 0, true, saturatingAttenuation));
        assert(FindWrite(delaySink, 0x78) == 0xff);
        assert(FindWrite(delaySink, 0x70) == 0xff);
        assert(FindWrite(delaySink, 0x68) == 0xff);
        assert(FindWrite(delaySink, 0x60) == 0xff);
        delaySink.Writes.clear();
        assert(!delayDriver.SetLevel(0, delayVoice, delayPart, 60, 127,
                                     0, 0, false, invalidDelayAttenuation));
        assert(delaySink.Writes.empty());

        // A malformed fourth operator is rejected before any of the first
        // three operator registers are modified.
        uint8_t malformedRaw[CTX81ZVoice::DataSize] = {0};
        for (unsigned op = 0; op < 4; ++op)
        {
            const unsigned rawOffset = (3 - op) * 10;
            malformedRaw[rawOffset + 7] = 80;
        }
        malformedRaw[73] = 0x40; // Reserved ACED bits for OP1.
        CTX81ZVoice malformedVoice(malformedRaw);
        assert(!delayDriver.SetLevel(0, malformedVoice, delayPart, 60, 127));
        assert(delaySink.Writes.empty());
    }

    // TX81Z EBS is a live total-level contribution driven by Breath EG Bias
    // and EBS sensitivity. Foot Controller Volume adds attenuation to carriers.
    uint8_t ebsRaw[CTX81ZVoice::DataSize] = {0};
    ebsRaw[40] = 0;   // Algorithm 0: OP1 is the only carrier.
    ebsRaw[50] = 99;  // Maximum Foot Controller Volume range.
    ebsRaw[56] = 99;  // Maximum Breath Controller EG Bias range.
    for (unsigned op = 0; op < 4; ++op)
    {
        const unsigned rawOperatorOffset = (3 - op) * 10;
        ebsRaw[rawOperatorOffset + 6] = 0x38; // EBS sensitivity 7, KVS 0.
        ebsRaw[rawOperatorOffset + 7] = 80;   // Output level.
    }
    CTX81ZVoice ebsVoice(ebsRaw);
    CTX81ZPerformance::TPart ebsPart = part;
    ebsPart.Volume = 99;
    ebsPart.OutputAssign = 3;

    CTestSink noBreathSink;
    CTX81ZOPZDriver noBreathDriver(&noBreathSink);
    assert(noBreathDriver.SetLevel(0, ebsVoice, ebsPart, 60, 127, 0, 0));
    assert(FindWrite(noBreathSink, 0x78) == 127); // Full EBS attenuation.

    CTestSink fullBreathSink;
    CTX81ZOPZDriver fullBreathDriver(&fullBreathSink);
    assert(fullBreathDriver.SetLevel(0, ebsVoice, ebsPart, 60, 127, 127, 0));
    assert(FindWrite(fullBreathSink, 0x78) == 19); // Direct write: bit 7 clear.
    assert(fullBreathDriver.SetLevel(0, ebsVoice, ebsPart, 60, 127, 127, 0, true));
    assert(FindWrite(fullBreathSink, 0x78, 1) == 0x93); // Ramp write: same TL target, bit 7 set.

    CTestSink halfBreathSink;
    CTX81ZOPZDriver halfBreathDriver(&halfBreathSink);
    assert(halfBreathDriver.SetLevel(0, ebsVoice, ebsPart, 60, 127, 50, 0));
    assert(FindWrite(halfBreathSink, 0x78) == 40); // Odd half-TL contribution is floored, not rounded up.

    CTestSink footSink;
    CTX81ZOPZDriver footDriver(&footSink);
    assert(footDriver.SetLevel(0, ebsVoice, ebsPart, 60, 127, 127, 127));
    assert(FindWrite(footSink, 0x78) == 127); // Foot attenuation applies to OP1.
    assert(FindWrite(footSink, 0x70) == 19);  // Not applied to non-carrier OP2.

    ebsRaw[40] = 4; // Algorithm 4: OP1 and OP3 are carriers.
    CTX81ZVoice ebsAlgorithm4(ebsRaw);
    CTestSink algorithm4Sink;
    CTX81ZOPZDriver algorithm4Driver(&algorithm4Sink);
    assert(algorithm4Driver.SetLevel(0, ebsAlgorithm4, ebsPart, 60, 127, 127, 127));
    assert(FindWrite(algorithm4Sink, 0x78) == 127); // OP1 carrier.
    assert(FindWrite(algorithm4Sink, 0x68) == 127); // OP3 carrier.
    assert(FindWrite(algorithm4Sink, 0x70) == 19);  // OP2 is not a carrier.

    // EBS sensitivity zero disables the BC EG Bias component, but the
    // independent Foot Controller Volume contribution still affects carriers.
    ebsRaw[36] = 0;
    CTX81ZVoice noEBSOp1(ebsRaw);
    CTestSink noEBSFootSink;
    CTX81ZOPZDriver noEBSFootDriver(&noEBSFootSink);
    assert(noEBSFootDriver.SetLevel(0, noEBSOp1, ebsPart, 60, 127, 127, 127));
    assert(FindWrite(noEBSFootSink, 0x78) == 127);
    assert(FindWrite(noEBSFootSink, 0x70) == 19);

    sink.Writes.clear();
    assert(driver.ProgramGlobalLFO(voice));
    assert(sink.Writes.size() == 4);
    assert(sink.Writes[0].Address == 0x18 && sink.Writes[0].Data == 218);
    assert(sink.Writes[1].Address == 0x19 && sink.Writes[1].Data == 34);
    assert(sink.Writes[2].Address == 0x19 && sink.Writes[2].Data == 0xd4);
    assert(sink.Writes[3].Address == 0x1b && sink.Writes[3].Data == 0x11);

    uint8_t secondRaw[CTX81ZVoice::DataSize];
    memcpy(secondRaw, raw, sizeof(secondRaw));
    secondRaw[41] = 22; secondRaw[43] = 33; secondRaw[44] = 44;
    secondRaw[45] = 0x02; // Triangle waveform; sync is set in raw[40].
    CTX81ZVoice secondVoice(secondRaw);
    CTX81ZVoice::TGlobal secondGlobal;
    assert(secondVoice.GetGlobalParameters(&secondGlobal));
    assert(secondGlobal.LFOSpeed == 22);
    sink.Writes.clear();
    assert(driver.ProgramGlobalLFO(voice, &secondVoice));
    assert(sink.Writes.size() == 7);
    // Check by register rather than relying on the order of independent
    // register writes; the shared 0x17 register is written once per depth.
    assert(FindWrite(sink, 0x16) == 185);
    assert(FindWrite(sink, 0x17, 0) == 13);
    assert(FindWrite(sink, 0x17, 1) == 0xaa);
    assert(FindWrite(sink, 0x1b) == 0x39);

    // Firmware F_A155 writes the calculated operator total levels directly;
    // this must bypass the ordinary velocity/part-volume/EBS calculation.
    {
        CTestSink overrideSink;
        CTX81ZOPZDriver overrideDriver(&overrideSink);
        const uint8_t directLevels[4] = { 7, 19, 83, 127 };
        assert(overrideDriver.SetOperatorLevelOverrides(2, directLevels));
        assert(overrideSink.Writes.size() == 4);
        // Input values are logical OP1..OP4; firmware register order
        // places OP1 at the highest offset and OP4 at the base offset.
        assert(overrideSink.Writes[0].Address == 0x7a
            && overrideSink.Writes[0].Data == 7);
        assert(overrideSink.Writes[1].Address == 0x72
            && overrideSink.Writes[1].Data == 19);
        assert(overrideSink.Writes[2].Address == 0x6a
            && overrideSink.Writes[2].Data == 83);
        assert(overrideSink.Writes[3].Address == 0x62
            && overrideSink.Writes[3].Data == 127);

        // Exercise the complete firmware-loop -> logical-operator ->
        // OPZ-register path. A physical firmware slot of 2 produces loop
        // addresses 0x62,0x6A,0x72,0x7A; the driver must write the mapped
        // logical values at its OP1..OP4 offsets.
        CTX81ZDelayVoiceSnapshot::TNoteResult noteResult = {};
        noteResult.OutputAddress[0] = 0x62;
        noteResult.OutputAddress[1] = 0x6A;
        noteResult.OutputAddress[2] = 0x72;
        noteResult.OutputAddress[3] = 0x7A;
        noteResult.OutputValue[0] = 11;
        noteResult.OutputValue[1] = 22;
        noteResult.OutputValue[2] = 33;
        noteResult.OutputValue[3] = 44;
        uint8_t mappedLevels[4] = {};
        assert(CTX81ZDelayVoiceSnapshot::BuildLogicalOperatorLevels(
            noteResult, mappedLevels));
        assert(mappedLevels[0] == 44 && mappedLevels[1] == 22
            && mappedLevels[2] == 33 && mappedLevels[3] == 11);
        overrideSink.Writes.clear();
        assert(overrideDriver.SetOperatorLevelOverrides(2, mappedLevels));
        assert(overrideSink.Writes.size() == 4);
        assert(overrideSink.Writes[0].Address == 0x7A
            && overrideSink.Writes[0].Data == 44);
        assert(overrideSink.Writes[1].Address == 0x72
            && overrideSink.Writes[1].Data == 22);
        assert(overrideSink.Writes[2].Address == 0x6A
            && overrideSink.Writes[2].Data == 33);
        assert(overrideSink.Writes[3].Address == 0x62
            && overrideSink.Writes[3].Data == 11);

        overrideSink.Writes.clear();
        const uint8_t invalidLevels[4] = { 1, 2, 128, 4 };
        assert(!overrideDriver.SetOperatorLevelOverrides(2, invalidLevels));
        assert(overrideSink.Writes.empty());
        assert(!overrideDriver.SetOperatorLevelOverrides(8, directLevels));
        assert(overrideSink.Writes.empty());
        assert(!overrideDriver.SetOperatorLevelOverrides(2, 0));
        assert(overrideSink.Writes.empty());
    }

    return 0;
}

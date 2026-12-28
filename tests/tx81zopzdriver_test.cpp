#include "../src/tx81zopzdriver.h"
#include <assert.h>
#include <vector>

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
    CTX81ZPerformance::TPart part = {1, 0, 0, 0, 0, 127, 7, 24, 99, 3, 0, 0};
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
    assert(FindWrite(curveSink, 0x70) == 79);
    assert(FindWrite(curveSink, 0x68) == 81);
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
        assert(FindWrite(algorithmSink, 0x70) == expectedOffsets[algorithm][1]);
        assert(FindWrite(algorithmSink, 0x68) == expectedOffsets[algorithm][2]);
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

    // The VMEM sign bit reverses the measured velocity attenuation.
    kvsRaw[36] = 7;
    kvsRaw[37] = 0;   // OUT=0 gives enough headroom to observe subtraction.
    kvsRaw[39] = 0x20;
    CTX81ZVoice negativeKvsVoice(kvsRaw);
    CTestSink negativeKvsLowSink;
    CTX81ZOPZDriver negativeKvsLowDriver(&negativeKvsLowSink);
    assert(negativeKvsLowDriver.ProgramVoice(0, negativeKvsVoice, part, 60, 1));
    assert(FindWrite(negativeKvsLowSink, 0x78) == 43);
    CTestSink negativeKvsHighSink;
    CTX81ZOPZDriver negativeKvsHighDriver(&negativeKvsHighSink);
    assert(negativeKvsHighDriver.ProgramVoice(0, negativeKvsVoice, part, 60, 127));
    assert(FindWrite(negativeKvsHighSink, 0x78) == 127);

    // ACED2 sign flags reverse the direction of keyboard level scaling,
    // while the VMEM KVS sign bit reverses velocity attenuation.
    uint8_t signedRaw[CTX81ZVoice::DataSize] = {0};
    signedRaw[35] = 99; // OP1 level scaling
    signedRaw[36] = 7;  // OP1 positive KVS magnitude
    signedRaw[37] = 99; // OP1 output level
    CTX81ZVoice positiveVoice(signedRaw);
    CTestSink positiveSink;
    CTX81ZOPZDriver positiveDriver(&positiveSink);
    assert(positiveDriver.ProgramVoice(3, positiveVoice, part, 72, 0));
    assert(FindWrite(positiveSink, 0x7b) == 127);

    signedRaw[39] = 0x60; // negative KVS and negative level-scaling flags
    CTX81ZVoice negativeVoice(signedRaw);
    CTestSink negativeSink;
    CTX81ZOPZDriver negativeDriver(&negativeSink);
    assert(negativeDriver.ProgramVoice(3, negativeVoice, part, 72, 0));
    assert(FindWrite(negativeSink, 0x7b) == 0);

    assert(driver.KeyOn(3));
    assert(sink.Writes.back().Address == 0x08 && sink.Writes.back().Data == 0x7b);
    assert(driver.KeyOff(3));
    assert(sink.Writes.back().Address == 0x08 && sink.Writes.back().Data == 0x03);

    sink.Writes.clear();
    assert(driver.SetLevel(3, voice, part, 60, 100));
    assert(FindWrite(sink, 0x7b) != 0xff);
    assert(driver.SetController(3, voice, 127, 0, 0, 0));
    assert(FindWrite(sink, 0x19) != 0xff);

    sink.Writes.clear();
    assert(driver.ProgramGlobalLFO(voice));
    assert(sink.Writes.size() == 4);
    assert(sink.Writes[0].Address == 0x18 && sink.Writes[0].Data == 113);
    assert(sink.Writes[1].Address == 0x19 && sink.Writes[1].Data == 99);
    assert(sink.Writes[2].Address == 0x19 && sink.Writes[2].Data == 0xd5);
    assert(sink.Writes[3].Address == 0x1b && sink.Writes[3].Data == 0x11);
    return 0;
}

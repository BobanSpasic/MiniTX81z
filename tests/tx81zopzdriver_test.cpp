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
    assert(FindWrite(sink, 0x5b) == 0x3d); // OP1 fixed range/frequency.
    assert(FindWrite(sink, 0x7b) == 0x00);
    assert(FindWrite(sink, 0x9b) == 0xaa);
    assert(FindWrite(sink, 0xbb) == 0x8b);
    assert(FindWrite(sink, 0xdb) == 0x8c);
    assert(FindWrite(sink, 0xfb) == 0xed);
    assert(FindWrite(sink, 0x5b, 1) == 0xf3);
    assert(FindWrite(sink, 0xdb, 1) == 0xa7);
    assert(FindWrite(sink, 0x2b) == 0x50);
    assert(FindWrite(sink, 0x33) == 0x01);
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

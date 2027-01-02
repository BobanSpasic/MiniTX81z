#include "../src/tx81zperformance.h"
#include <assert.h>
#include <string.h>

int main()
{
    CTX81ZPerformance p;
    assert(p.GetTotalMaxNotes() == 8 && p.HasValidVoiceBudget());
    CTX81ZPerformance::TPart part;
    assert(p.GetPart(0, &part));
    assert(part.MaxNotes == 1 && part.HighNote == 127 && part.Detune == 7);
    part.MaxNotes = 2;
    assert(p.SetPart(0, &part));
    assert(p.GetTotalMaxNotes() == 9 && p.HasValidVoiceBudget());
    part.VoiceNumberMSB = 1; part.VoiceNumber = 32;
    assert(!p.SetPart(0, &part));

    uint8_t raw[CTX81ZPerformance::DataSize];
    memcpy(raw, p.GetRawData(), sizeof(raw));
    raw[0] = 1;
    raw[96] = 12; raw[97] = 1; raw[98] = 12; raw[99] = 11;
    memcpy(raw + 100, "TEST PERF ", 10);
    CTX81ZPerformance loaded;
    assert(loaded.LoadPCED(raw));
    assert(loaded.GetTotalMaxNotes() == 8);
    CTX81ZPerformance::TGlobals globals;
    assert(loaded.GetGlobals(&globals));
    assert(strcmp(globals.Name, "TEST PERF ") == 0);
    assert(globals.EffectSelect == 12);
    raw[0] = 15; raw[12] = 15; raw[24] = 15;
    assert(!loaded.LoadPCED(raw));
    raw[0] = 1; raw[12] = 1; raw[24] = 1;
    raw[99] = 12;
    assert(!loaded.LoadPCED(raw));
    assert(loaded.GetGlobals(&globals) && globals.Key == 11);

    CTX81ZPerformance::TPart pmPart;
    assert(loaded.GetPart(0, &pmPart));
    pmPart.VoiceNumberMSB = 1; pmPart.VoiceNumber = 20;
    pmPart.ReceiveChannel = 16; pmPart.LowNote = 12; pmPart.HighNote = 100;
    pmPart.Detune = 14; pmPart.NoteShift = 48; pmPart.Volume = 77;
    pmPart.OutputAssign = 3; pmPart.LFOSelect = 2; pmPart.MicroTuneEnable = 1;
    assert(loaded.SetPart(0, &pmPart));

    // The raw PCED buffer stores the complete 0..159 target in byte +2;
    // byte +1 is zero. PMEM splits that target across its byte 0 bit 4
    // and byte 1 low seven bits.
    uint8_t rawPCED[CTX81ZPerformance::DataSize];
    assert(loaded.ExportPCED(rawPCED));
    assert(rawPCED[1] == 0 && rawPCED[2] == 148);
    CTX81ZPerformance pcedRoundTrip;
    assert(pcedRoundTrip.LoadPCED(rawPCED));
    assert(pcedRoundTrip.GetPart(0, &pmPart));
    assert(pmPart.VoiceNumberMSB == 1 && pmPart.VoiceNumber == 20);

    assert(loaded.GetPart(1, &pmPart));
    pmPart.VoiceNumberMSB = 1; pmPart.VoiceNumber = 31;
    assert(loaded.SetPart(1, &pmPart));
    assert(loaded.ExportPCED(rawPCED));
    assert(rawPCED[13] == 0 && rawPCED[14] == 159);
    assert(pcedRoundTrip.LoadPCED(rawPCED));
    assert(pcedRoundTrip.GetPart(1, &pmPart));
    assert(pmPart.VoiceNumberMSB == 1 && pmPart.VoiceNumber == 31);

    assert(loaded.GetGlobals(&globals));
    globals.MicroTuneTable = 8; globals.AssignMode = 1;
    globals.EffectSelect = 2; globals.Key = 9;
    memcpy(globals.Name, "ROUND TRIP", 10);
    assert(loaded.SetGlobals(&globals));
    for (unsigned i = 0; i < CTX81ZPerformance::PartCount; ++i)
    { assert(loaded.GetPart(i, &pmPart)); pmPart.MaxNotes = 4; assert(loaded.SetPart(i, &pmPart)); }
    assert(loaded.GetTotalMaxNotes() == 32 && loaded.HasValidVoiceBudget());
    uint8_t pmem[CTX81ZPerformance::PerformanceMemorySize];
    assert(loaded.ExportPMEM(pmem));
    assert((pmem[0] & 0x10) != 0 && pmem[1] == 20);
    assert((pmem[8] & 0x10) != 0 && pmem[9] == 31);
    CTX81ZPerformance roundTrip;
    assert(roundTrip.LoadPMEM(pmem));
    assert(roundTrip.GetPart(0, &pmPart));
    assert(pmPart.VoiceNumberMSB == 1 && pmPart.VoiceNumber == 20);
    assert(pmPart.ReceiveChannel == 16 && pmPart.OutputAssign == 3);
    assert(pmPart.LFOSelect == 2 && pmPart.MicroTuneEnable == 1);
    assert(roundTrip.GetGlobals(&globals));
    assert(globals.MicroTuneTable == 8 && globals.AssignMode == 1);
    assert(globals.EffectSelect == 2 && globals.Key == 9);
    assert(strcmp(globals.Name, "ROUND TRIP") == 0);
    pmem[0] |= 0x80;
    assert(!roundTrip.LoadPMEM(pmem));

    // Verify all twelve DX11 effect selections survive PMEM conversion.
    // Values 3, 6, 9 and 12 are the four Chord memories.
    for (unsigned effect = 0; effect <= 12; ++effect)
    {
        CTX81ZPerformance source;
        CTX81ZPerformance::TGlobals g;
        assert(source.GetGlobals(&g));
        g.MicroTuneTable = 11;
        g.EffectSelect = static_cast<uint8_t>(effect);
        g.Key = 5;
        assert(source.SetGlobals(&g));
        uint8_t bytes[CTX81ZPerformance::PerformanceMemorySize];
        assert(source.ExportPMEM(bytes));
        CTX81ZPerformance decoded;
        assert(decoded.LoadPMEM(bytes));
        assert(decoded.GetGlobals(&g));
        assert(g.MicroTuneTable == 11 && g.EffectSelect == effect && g.Key == 5);
        if (effect == 3 || effect == 6 || effect == 9 || effect == 12)
        {
            const unsigned memory = (effect - 1) / 3;
            assert(((bytes[64] >> 4) & 3) == memory);
            assert(((bytes[65] >> 1) & 3) == 3);
        }
    }

    // Yamaha service-manual note 1: a nonzero EFSEL2 combined with
    // EFSEL1=0 is normalized to Off, not rejected.
    {
        for (unsigned inactiveGroup = 1; inactiveGroup <= 3; ++inactiveGroup)
        {
            CTX81ZPerformance source;
            CTX81ZPerformance::TGlobals g;
            assert(source.GetGlobals(&g));
            g.MicroTuneTable = 7;
            g.EffectSelect = 0;
            assert(source.SetGlobals(&g));
            uint8_t bytes[CTX81ZPerformance::PerformanceMemorySize];
            assert(source.ExportPMEM(bytes));
            bytes[64] = static_cast<uint8_t>((inactiveGroup << 4) | (bytes[64] & 0x0f));
            CTX81ZPerformance decoded;
            assert(decoded.LoadPMEM(bytes));
            assert(decoded.GetGlobals(&g));
            assert(g.EffectSelect == 0 && g.MicroTuneTable == 7);
        }
    }

    // Real PMEM pattern from the supplied DX11 performance bank:
    // four groups of three performances select Chord memories 1..4.
    const unsigned chordMemories[4] = {0, 1, 2, 3};
    for (unsigned i = 0; i < 4; ++i)
    {
        uint8_t bytes[CTX81ZPerformance::PerformanceMemorySize] = {0};
        for (unsigned partIndex = 0; partIndex < CTX81ZPerformance::PartCount; ++partIndex)
        {
            bytes[partIndex * 8] = 1;
            bytes[partIndex * 8 + 3] = 0;
            bytes[partIndex * 8 + 4] = 127;
            bytes[partIndex * 8 + 5] = 7;
            bytes[partIndex * 8 + 6] = 24;
            bytes[partIndex * 8 + 7] = 99;
        }
        bytes[64] = static_cast<uint8_t>((chordMemories[i] << 4) | 2); // microtuning table 2
        bytes[65] = static_cast<uint8_t>((3 << 1) | (i * 2 << 3)); // Chord, key varies for valid range
        memcpy(bytes + 66, "CHORD TEST", 10);
        CTX81ZPerformance decoded;
        assert(decoded.LoadPMEM(bytes));
        assert(decoded.GetGlobals(&globals));
        assert(globals.MicroTuneTable == 2);
        assert(globals.EffectSelect == (chordMemories[i] * 3 + 3));
    }
    return 0;
}

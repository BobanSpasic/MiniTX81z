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
    raw[96] = 12; raw[97] = 1; raw[98] = 3; raw[99] = 11;
    memcpy(raw + 100, "TEST PERF ", 10);
    CTX81ZPerformance loaded;
    assert(loaded.LoadPCED(raw));
    assert(loaded.GetTotalMaxNotes() == 8);
    CTX81ZPerformance::TGlobals globals;
    assert(loaded.GetGlobals(&globals));
    assert(strcmp(globals.Name, "TEST PERF ") == 0);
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
    return 0;
}

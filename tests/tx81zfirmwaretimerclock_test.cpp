#include "../src/tx81zfirmwaretimerclock.h"
#include <assert.h>

static void TestRationalFrameConversion()
{
    CTX81ZFirmwareTimerClock oneBlock, manyBlocks;
    assert(oneBlock.Initialize(48000, 9216));
    assert(manyBlocks.Initialize(48000, 9216));
    assert(oneBlock.AdvanceFrames(48000));
    for (unsigned i = 0; i < 480; ++i)
        assert(manyBlocks.AdvanceFrames(100));
    assert(oneBlock.GetEClock() == 1789772);
    assert(manyBlocks.GetEClock() == oneBlock.GetEClock());
}

static void TestCMIAndOCIChronology()
{
    CTX81ZFirmwareTimerClock clock;
    assert(clock.Initialize(48000, 100));
    assert(clock.ArmOCI(150));
    assert(clock.AdvanceFrames(1000)); // Cross several deadlines; pop must preserve order.
    CTX81ZFirmwareTimerClock::TEvent event;
    assert(clock.PopDueEvent(&event));
    assert(event.EClock == 100 && event.Sources == CTX81ZFirmwareTimerClock::EventCMI);
    assert(clock.PopDueEvent(&event));
    assert(event.EClock == 150 && event.Sources == CTX81ZFirmwareTimerClock::EventOCI);
    assert(clock.PopDueEvent(&event));
    assert(event.EClock == 9216 + 100
        && event.Sources == CTX81ZFirmwareTimerClock::EventCMI);
    assert(clock.PopDueEvent(&event));
    assert(event.EClock == 150 + 14139
        && event.Sources == CTX81ZFirmwareTimerClock::EventOCI);
}

static void TestOCIOneShotArmAndDisarm()
{
    CTX81ZFirmwareTimerClock clock;
    assert(clock.Initialize(44100, 9216));
    assert(!clock.ArmOCI(0));
    assert(clock.ArmOCI(50));
    assert(clock.AdvanceFrames(10));
    CTX81ZFirmwareTimerClock::TEvent event;
    assert(clock.PopDueEvent(&event));
    assert(event.EClock == 50 && event.Sources == CTX81ZFirmwareTimerClock::EventOCI);
    clock.DisarmOCI();
    assert(!clock.IsOCIArmed());
    assert(clock.AdvanceFrames(1000));
    while (clock.PopDueEvent(&event))
        assert(event.Sources == CTX81ZFirmwareTimerClock::EventCMI);
}

static void TestCoincidentSourcesAreNotArbitrarilyOrdered()
{
    CTX81ZFirmwareTimerClock clock;
    assert(clock.Initialize(48000, 14139));
    assert(clock.ArmOCI(14139));
    assert(clock.AdvanceFrames(400));
    CTX81ZFirmwareTimerClock::TEvent event;
    assert(clock.PopDueEvent(&event));
    assert(event.EClock == 14139);
    assert(event.Sources == (CTX81ZFirmwareTimerClock::EventCMI
                            | CTX81ZFirmwareTimerClock::EventOCI));
}

int main()
{
    CTX81ZFirmwareTimerClock clock;
    assert(!clock.AdvanceFrames(1));
    assert(!clock.Initialize(0, 1));
    assert(!clock.Initialize(48000, 0));
    TestRationalFrameConversion();
    TestCMIAndOCIChronology();
    TestOCIOneShotArmAndDisarm();
    TestCoincidentSourcesAreNotArbitrarilyOrdered();
    return 0;
}

#include <assert.h>
#include <string.h>
#include "tx81zdelaycontrolleradapter.h"

int main()
{
    CTX81ZDelayVoiceSnapshot::TState snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    const uint8_t owners[8] = { 0, 1, 0xFF, 7, 2, 0xFF, 4, 3 };
    for (unsigned i = 0; i < 8; ++i) snapshot.M793B[i] = owners[i];

    uint8_t values[8], depths[8];
    for (unsigned i = 0; i < 8; ++i)
    {
        values[i] = static_cast<uint8_t>(10 + i);
        depths[i] = static_cast<uint8_t>(30 + i);
    }

    CTX81ZDelayControllerAdapter::TRuntimeState runtime;
    memset(&runtime, 0, sizeof(runtime));
    for (unsigned p = 0; p < 8; ++p)
    {
        runtime.Breath[p] = static_cast<uint8_t>(40 + p);
        runtime.Foot[p] = static_cast<uint8_t>(50 + p);
        runtime.Volume[p] = static_cast<uint8_t>(60 + p);
        runtime.Effect[p] = static_cast<uint8_t>(70 + p);
    }
    runtime.Feedback = 81;
    runtime.EffectFlags = 0x02;
    for (unsigned i = 0; i < 8; ++i)
    {
        runtime.PreviousController[i] = static_cast<uint16_t>(100 + i);
        runtime.PreviousOperatorBreath[i] = static_cast<uint8_t>(110 + i);
        runtime.PreviousOperatorLevel[i] = static_cast<uint8_t>(120 + i);
    }

    CTX81ZDelayControllerRefresh::EntryInput inputs[8];
    assert(CTX81ZDelayControllerAdapter::Build(
        snapshot, values, depths, runtime, inputs));
    for (unsigned i = 0; i < 8; ++i)
    {
        assert(inputs[i].operatorValue == values[i]);
        assert(inputs[i].operatorDepth == depths[i]);
        assert(inputs[i].partSelector == owners[i]);
        assert(inputs[i].outputIndex == i);
        assert(inputs[i].feedback == 81);
        assert(inputs[i].effectFlags == 0x02);
        assert(inputs[i].previousController == 100 + i);
        assert(inputs[i].previousOperatorBreath == 110 + i);
        assert(inputs[i].previousOperatorLevel == 120 + i);
        if (owners[i] == 0xFF)
        {
            assert(inputs[i].partBreath0 == 0);
            assert(inputs[i].partFoot == 0);
            assert(inputs[i].partVolume == 0);
            assert(inputs[i].partEffect == 0);
        }
        else
        {
            const unsigned p = owners[i];
            assert(inputs[i].partBreath0 == 40 + p);
            assert(inputs[i].partFoot == 50 + p);
            assert(inputs[i].partVolume == 60 + p);
            assert(inputs[i].partEffect == 70 + p);
        }
    }

    // The multi-chip API takes shared part/controller inputs separately
    // from chip-local previous-entry accumulators.
    CTX81ZDelayControllerAdapter::TGlobalRuntimeState shared;
    CTX81ZDelayControllerAdapter::TChipRuntimeState chip0, chip1;
    memset(&shared, 0, sizeof(shared));
    memset(&chip0, 0, sizeof(chip0));
    memset(&chip1, 0, sizeof(chip1));
    shared.Feedback = 9;
    shared.EffectFlags = 3;
    shared.Breath[0] = 44;
    chip0.PreviousController[0] = 123;
    chip1.PreviousController[0] = 456;
    chip0.PreviousOperatorBreath[0] = 12;
    chip1.PreviousOperatorBreath[0] = 34;
    chip0.PreviousOperatorLevel[0] = 56;
    chip1.PreviousOperatorLevel[0] = 78;
    assert(CTX81ZDelayControllerAdapter::Build(
        snapshot, values, depths, shared, chip0, inputs));
    assert(inputs[0].previousController == 123);
    assert(inputs[0].previousOperatorBreath == 12);
    assert(inputs[0].previousOperatorLevel == 56);
    assert(inputs[0].partBreath0 == 44);
    assert(CTX81ZDelayControllerAdapter::Build(
        snapshot, values, depths, shared, chip1, inputs));
    assert(inputs[0].previousController == 456);
    assert(inputs[0].previousOperatorBreath == 34);
    assert(inputs[0].previousOperatorLevel == 78);
    assert(inputs[0].partBreath0 == 44);

    // Invalid active owner must reject the complete batch without modifying
    // the caller's destination array.
    snapshot.M793B[3] = 8;
    CTX81ZDelayControllerRefresh::EntryInput untouched[8];
    memset(untouched, 0xA5, sizeof(untouched));
    assert(!CTX81ZDelayControllerAdapter::Build(
        snapshot, values, depths, runtime, untouched));
    const unsigned char *bytes =
        reinterpret_cast<const unsigned char *>(untouched);
    for (unsigned i = 0; i < sizeof(untouched); ++i)
        assert(bytes[i] == 0xA5);

    return 0;
}

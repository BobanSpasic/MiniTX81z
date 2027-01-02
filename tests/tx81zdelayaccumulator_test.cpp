#include <assert.h>
#include <stdint.h>
#include "tx81zdelayaccumulator.h"

static void TestThresholdAndSaturation()
{
    CTX81ZDelayAccumulator::TState state = {};
    const uint16_t m7796[8] = {
        0x0064u, 0xFFFEu, 0xFFFFu, 0xFFFFu,
        0x0000u, 0xFF00u, 0x1234u, 0xFFFEu
    };
    const uint16_t m77a6[8] = {
        0x0100u, 0x0200u, 0xFFFEu, 0xFFFFu,
        0x0400u, 0x0500u, 0x0600u, 0x0700u
    };
    const uint16_t m780e[8] = { 1, 1, 1, 0x100u, 0, 0x200u, 0x10u, 2 };
    CTX81ZDelayAccumulator::Initialize(&state, m7796, m77a6);
    assert(CTX81ZDelayAccumulator::Advance(&state, m780e));

    assert(state.M7796[0] == 0x0065u);
    assert(state.M77A6[0] == 0x0100u); // threshold not reached
    assert(state.M7796[1] == 0xFFFFu);
    assert(state.M77A6[1] == 0x0201u); // exact FFFF triggers second stage
    assert(state.M7796[2] == 0xFFFFu);
    assert(state.M77A6[2] == 0xFFFFu); // second-stage saturation
    assert(state.M7796[3] == 0xFFFFu);
    assert(state.M77A6[3] == 0xFFFFu);
    assert(state.M7796[4] == 0u);
    assert(state.M77A6[4] == 0x0400u);
    assert(state.M7796[5] == 0xFFFFu);
    assert(state.M77A6[5] == 0x0700u);
    assert(state.M7796[6] == 0x1244u);
    assert(state.M77A6[6] == 0x0600u);
    assert(state.M7796[7] == 0xFFFFu);
    assert(state.M77A6[7] == 0x0702u);
}

static void TestRepeatedSaturatedPhaseAndFailureAtomicity()
{
    CTX81ZDelayAccumulator::TState state = {};
    const uint16_t m7796[8] = { 0xFFFFu, 0, 0, 0, 0, 0, 0, 0 };
    const uint16_t m77a6[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    const uint16_t m780e[8] = { 0x0100u, 0, 0, 0, 0, 0, 0, 0 };
    CTX81ZDelayAccumulator::Initialize(&state, m7796, m77a6);
    assert(CTX81ZDelayAccumulator::Advance(&state, m780e));
    assert(state.M77A6[0] == 0x0100u);
    assert(CTX81ZDelayAccumulator::Advance(&state, m780e));
    assert(state.M77A6[0] == 0x0200u);

    const uint16_t before = state.M77A6[0];
    assert(!CTX81ZDelayAccumulator::Advance(&state, 0));
    assert(state.M77A6[0] == before);
}

int main()
{
    TestThresholdAndSaturation();
    TestRepeatedSaturatedPhaseAndFailureAtomicity();
    // F_A354 preserves a slot's history only when M780E is exactly $1300.
    uint16_t resetM7796[8] = { 0x1111, 0x2222, 0x3333, 0x4444,
                               0x5555, 0x6666, 0x7777, 0x8888 };
    uint16_t resetM77A6[8] = { 0xAAAA, 0xBBBB, 0xCCCC, 0xDDDD,
                               0xEEEE, 0x9999, 0x8888, 0x7777 };
    CTX81ZDelayAccumulator::TState noteStart;
    CTX81ZDelayAccumulator::Initialize(&noteStart, resetM7796, resetM77A6);
    assert(CTX81ZDelayAccumulator::PrepareSlotForNote(&noteStart, 3, 0x1300));
    assert(noteStart.M7796[3] == 0x4444 && noteStart.M77A6[3] == 0xDDDD);
    assert(CTX81ZDelayAccumulator::PrepareSlotForNote(&noteStart, 3, 0x12FF));
    assert(noteStart.M7796[3] == 0 && noteStart.M77A6[3] == 0);
    assert(noteStart.M7796[2] == 0x3333 && noteStart.M77A6[2] == 0xCCCC);
    assert(!CTX81ZDelayAccumulator::PrepareSlotForNote(&noteStart, 8, 0));
    assert(!CTX81ZDelayAccumulator::PrepareSlotForNote(0, 0, 0));

    return 0;
}

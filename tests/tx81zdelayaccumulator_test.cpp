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
    return 0;
}

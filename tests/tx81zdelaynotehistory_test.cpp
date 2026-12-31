#include <assert.h>
#include <stdint.h>
#include "tx81zdelaynotehistory.h"

static void TestRoutingGatesAndSlotZero()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t initial[8] = { 10, 20, 30, 40, 50, 60, 70, 80 };
    const uint16_t increments[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const uint8_t routing[8] = { 0, 0, 1, 2, 3, 3, 7, 3 };
    uint8_t mask = 0xFF;
    CTX81ZDelayNoteHistory::Initialize(&state, initial);
    assert(CTX81ZDelayNoteHistory::Advance(&state, routing, increments, &mask));
    assert(mask == 0xB1u); // slots 0, 4, 5, and 7
    assert(state.History[0] == 11);
    assert(state.History[1] == 20);
    assert(state.History[2] == 30);
    assert(state.History[3] == 40);
    assert(state.History[4] == 55);
    assert(state.History[5] == 66);
    assert(state.History[6] == 70);
    assert(state.History[7] == 88);
}

static void TestSixteenBitWrapAndRepeatedCadence()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t initial[8] = { 0xFFFFu, 0, 0, 0, 0, 0, 0, 0 };
    const uint16_t increments[8] = { 1, 0, 0, 0, 0, 0, 0, 0 };
    const uint8_t routing[8] = {};
    uint8_t mask = 0;
    CTX81ZDelayNoteHistory::Initialize(&state, initial);
    assert(CTX81ZDelayNoteHistory::Advance(&state, routing, increments, &mask));
    assert(mask == 1u);
    assert(state.History[0] == 0u);
    assert(CTX81ZDelayNoteHistory::Advance(&state, routing, increments, &mask));
    assert(state.History[0] == 1u);
}

static void TestConditionalFirmwareInitialization()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t initial[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    CTX81ZDelayNoteHistory::Initialize(&state, initial);
    assert(CTX81ZDelayNoteHistory::InitializeSlot(&state, 3, false));
    assert(state.History[3] == 3u);
    assert(CTX81ZDelayNoteHistory::InitializeSlot(&state, 3, true));
    assert(state.History[3] == 0x3FFFu);
    assert(!CTX81ZDelayNoteHistory::InitializeSlot(&state, 8, true));
    assert(state.History[3] == 0x3FFFu);
}

static void TestInvalidInputsAreFailureAtomic()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t initial[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const uint16_t increments[8] = {};
    const uint8_t routing[8] = {};
    uint8_t mask = 0xA5;
    assert(!CTX81ZDelayNoteHistory::Advance(&state, routing, increments, &mask));
    assert(mask == 0xA5u);
    CTX81ZDelayNoteHistory::Initialize(&state, initial);
    assert(!CTX81ZDelayNoteHistory::Advance(&state, 0, increments, &mask));
    assert(!CTX81ZDelayNoteHistory::Advance(&state, routing, 0, &mask));
    assert(!CTX81ZDelayNoteHistory::Advance(&state, routing, increments, 0));
    assert(state.History[0] == 1u);
    assert(state.History[7] == 8u);
}

int main()
{
    TestRoutingGatesAndSlotZero();
    TestSixteenBitWrapAndRepeatedCadence();
    TestConditionalFirmwareInitialization();
    TestInvalidInputsAreFailureAtomic();
    return 0;
}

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
    assert(mask == 0xF1u); // slots 0, 4, 5, 6, and 7
    assert(state.History[0] == 11);
    assert(state.History[1] == 20);
    assert(state.History[2] == 30);
    assert(state.History[3] == 40);
    assert(state.History[4] == 55);
    assert(state.History[5] == 66);
    assert(state.History[6] == 77);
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

static void TestM77B6ContributionStages()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t history[8] = {
        0x0000u, 0x4000u, 0x8000u, 0xFFFFu,
        0x2000u, 0x6000u, 0xA000u, 0xE000u
    };
    const uint8_t routing[8] = { 0, 3, 3, 3, 0, 3, 3, 3 };
    const uint8_t base[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const uint8_t plus8[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const uint16_t m77a6[8] = {
        0x0100u, 0x0200u, 0x0300u, 0x0400u,
        0x0500u, 0x0600u, 0x0700u, 0x0800u
    };
    int16_t result[8];
    uint8_t slotZero = 0xFFu;
    CTX81ZDelayNoteHistory::Initialize(&state, history);
    assert(CTX81ZDelayNoteHistory::CalculateContributions(
        &state, routing, base, plus8, m77a6, result, &slotZero));

    // Slot zero's intermediate is captured before adding the 0x80 offset.
    assert(slotZero == 0x00u);
    // Unrouted slots are explicitly cleared, not left stale.
    assert(result[4] == 0);
    // These expected values exercise positive, negative, and wrapped
    // 16-bit intermediate paths from the firmware's MUL/COM/ADDD sequence.
    assert(result[1] == 0);
    assert(result[2] == -18);
    assert(result[3] == 0);
    assert(result[5] == 0);
    assert(result[6] == 30);
    assert(result[7] == -128);
}

static void TestM77B6ZeroFactorAndSaturation()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t history[8] = {};
    const uint8_t routing[8] = { 0, 3, 3, 0, 0, 0, 0, 0 };
    const uint8_t base[8] = { 0, 200, 200, 0, 0, 0, 0, 0 };
    const uint8_t plus8[8] = { 0, 56, 57, 0, 0, 0, 0, 0 };
    const uint16_t m77a6[8] = { 0xFF00u, 0xFF00u, 0xFF00u, 0, 0, 0, 0, 0 };
    int16_t result[8] = { 11, 11, 11, 11, 11, 11, 11, 11 };
    uint8_t slotZero = 0xA5u;
    CTX81ZDelayNoteHistory::Initialize(&state, history);
    assert(CTX81ZDelayNoteHistory::CalculateContributions(
        &state, routing, base, plus8, m77a6, result, &slotZero));
    assert(result[0] == 0); // zero factor
    assert(result[1] == 0); // 200 + 56 wraps to zero before BEQ
    assert(result[2] == -128); // 200 + 57 carries and saturates to 255
    assert(result[3] == 0);
}

static void TestM77B6FailureAtomicity()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t history[8] = {};
    const uint8_t routing[8] = {};
    const uint8_t values[8] = {};
    const uint16_t multipliers[8] = {};
    int16_t result[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    const int16_t before[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint8_t slotZero = 0x5Au;
    CTX81ZDelayNoteHistory::Initialize(&state, history);
    assert(!CTX81ZDelayNoteHistory::CalculateContributions(
        &state, routing, values, values, multipliers, result, 0));
    assert(!CTX81ZDelayNoteHistory::CalculateContributions(
        &state, routing, values, values, multipliers, 0, &slotZero));
    assert(memcmp(result, before, sizeof(result)) == 0);
    assert(slotZero == 0x5Au);
}

static void TestExactF_8525InitializationBranches()
{
    CTX81ZDelayNoteHistory::TState state = {};
    const uint16_t initial[8] = {
        0x1000, 0x1001, 0x1002, 0x1003,
        0x1004, 0x1005, 0x1006, 0x1007
    };
    const uint8_t m782e[8] = { 1, 0, 1, 1, 0, 0, 0, 0 };
    uint8_t routing[8] = {};
    CTX81ZDelayNoteHistory::TInitializationResult result = {};
    CTX81ZDelayNoteHistory::Initialize(&state, initial);

    // Selector 1: source slot 2 is active, so M7852 bit $10 is set.
    // The input slot's history is not reset, but slot zero is independently
    // reset because M782E[0] is active.
    routing[1] = 1;
    assert(CTX81ZDelayNoteHistory::InitializeFromF_8525(
        &state, 1, routing, 2, 3, m782e, 0x04, &result));
    assert(result.WriteM7852 && result.M7852 == 0x14);
    assert(result.HistoryResetMask == 0x01);
    assert(state.History[0] == 0x3FFF && state.History[1] == 0x1001);
    assert(state.History[2] == 0x1002);

    // Selector 2: source slot 3 is active, so M7852 bit $20 is set.
    routing[3] = 2;
    assert(CTX81ZDelayNoteHistory::InitializeFromF_8525(
        &state, 3, routing, 2, 3, m782e, result.M7852, &result));
    assert(result.WriteM7852 && result.M7852 == 0x34);
    assert(result.HistoryResetMask == 0x01);
    assert(state.History[3] == 0x1003);

    // Selector 0 and selector 3 take the other branch: reset the input
    // history only when its own M782E flag is active, then check slot zero.
    routing[4] = 0;
    assert(CTX81ZDelayNoteHistory::InitializeFromF_8525(
        &state, 4, routing, 2, 3, m782e, result.M7852, &result));
    assert(!result.WriteM7852 && result.HistoryResetMask == 0x01);
    assert(state.History[4] == 0x1004);
    routing[3] = 3;
    assert(CTX81ZDelayNoteHistory::InitializeFromF_8525(
        &state, 3, routing, 2, 3, m782e, result.M7852, &result));
    assert(result.HistoryResetMask == 0x09);
    assert(state.History[3] == 0x3FFF);

    // A negative source slot skips the M7852 write; it does not trigger the
    // selector-0/3 history reset branch. Slot zero remains independently gated.
    routing[1] = 1;
    const uint8_t negativeFlags[8] = { 0, 1, 0, 0, 0, 0, 0, 0 };
    assert(CTX81ZDelayNoteHistory::InitializeFromF_8525(
        &state, 1, routing, 0xFF, 3, negativeFlags, 0x40, &result));
    assert(!result.WriteM7852 && result.M7852 == 0x40);
    assert(result.HistoryResetMask == 0);
    assert(state.History[1] == 0x1001);

    // Corrupt nonnegative source indices fail atomically.
    uint16_t before[8];
    memcpy(before, state.History, sizeof(before));
    const bool initializedBefore = state.Initialized;
    result.M7852 = 0xA5;
    result.HistoryResetMask = 0x5A;
    result.WriteM7852 = true;
    assert(!CTX81ZDelayNoteHistory::InitializeFromF_8525(
        &state, 1, routing, 8, 3, m782e, 0x11, &result));
    assert(memcmp(state.History, before, sizeof(before)) == 0);
    assert(state.Initialized == initializedBefore);
    assert(result.M7852 == 0xA5 && result.HistoryResetMask == 0x5A
           && result.WriteM7852);
}

int main()
{
    TestRoutingGatesAndSlotZero();
    TestSixteenBitWrapAndRepeatedCadence();
    TestConditionalFirmwareInitialization();
    TestExactF_8525InitializationBranches();
    TestInvalidInputsAreFailureAtomic();
    TestM77B6ContributionStages();
    TestM77B6ZeroFactorAndSaturation();
    TestM77B6FailureAtomicity();
    return 0;
}

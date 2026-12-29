#include "../src/tx81zsustain.h"
#include <assert.h>
#include <stdio.h>

static void TestCompleteMidiValueDomain()
{
    for (unsigned initial = 0; initial <= 1; ++initial)
    {
        CTX81ZSustainState state;
        state.Reset(initial != 0);
        bool applied = initial != 0;
        for (unsigned raw = 0; raw <= 127; ++raw)
        {
            const bool requested = raw >= CTX81ZSustainState::PedalDownThreshold;
            const CTX81ZSustainState::ETransition expected =
                requested == applied ? CTX81ZSustainState::NoTransition
                : (requested ? CTX81ZSustainState::PedalDown
                             : CTX81ZSustainState::PedalUp);
            assert(state.ApplyMidiCC64(static_cast<uint8_t>(raw)) == expected);
            applied = requested;
            assert(state.IsRequested() == requested);
            assert(state.IsApplied() == applied);
        }

        // Every value outside the MIDI 7-bit domain must preserve both latches.
        for (unsigned raw = 128; raw <= 255; ++raw)
        {
            const bool beforeRequested = state.IsRequested();
            const bool beforeApplied = state.IsApplied();
            assert(state.ApplyMidiCC64(static_cast<uint8_t>(raw))
                   == CTX81ZSustainState::InvalidValue);
            assert(state.IsRequested() == beforeRequested);
            assert(state.IsApplied() == beforeApplied);
        }
    }
}

static void TestDescendingMidiValueDomain()
{
    CTX81ZSustainState state;
    state.Reset(true);
    bool applied = true;
    for (int raw = 127; raw >= 0; --raw)
    {
        const bool requested = raw >= CTX81ZSustainState::PedalDownThreshold;
        const CTX81ZSustainState::ETransition expected =
            requested == applied ? CTX81ZSustainState::NoTransition
            : (requested ? CTX81ZSustainState::PedalDown
                         : CTX81ZSustainState::PedalUp);
        assert(state.ApplyMidiCC64(static_cast<uint8_t>(raw)) == expected);
        applied = requested;
        assert(state.IsRequested() == requested);
        assert(state.IsApplied() == applied);
    }

    // Repeatedly cross the exact threshold in both directions. Values 63
    // and 64 are adjacent but must produce opposite latch states.
    for (unsigned repeat = 0; repeat < 32; ++repeat)
    {
        assert(state.ApplyMidiCC64(63) == CTX81ZSustainState::NoTransition);
        assert(state.ApplyMidiCC64(64) == CTX81ZSustainState::PedalDown);
        assert(state.ApplyMidiCC64(64) == CTX81ZSustainState::NoTransition);
        assert(state.ApplyMidiCC64(63) == CTX81ZSustainState::PedalUp);
    }
}

int main()
{
    TestCompleteMidiValueDomain();
    TestDescendingMidiValueDomain();
    CTX81ZSustainState a, b;

    assert(!a.IsRequested() && !a.IsApplied());
    assert(a.ApplyMidiCC64(63) == CTX81ZSustainState::NoTransition);
    assert(a.ApplyMidiCC64(64) == CTX81ZSustainState::PedalDown);
    assert(a.IsRequested() && a.IsApplied());
    assert(a.ApplyMidiCC64(64) == CTX81ZSustainState::NoTransition);
    assert(a.ApplyMidiCC64(127) == CTX81ZSustainState::NoTransition);
    assert(a.ApplyMidiCC64(63) == CTX81ZSustainState::PedalUp);
    assert(!a.IsRequested() && !a.IsApplied());
    assert(a.ApplyMidiCC64(0) == CTX81ZSustainState::NoTransition);

    // The controller state is per instrument, not a global pedal latch.
    assert(a.ApplyMidiCC64(127) == CTX81ZSustainState::PedalDown);
    assert(!b.IsRequested() && !b.IsApplied());
    assert(b.ApplyMidiCC64(0) == CTX81ZSustainState::NoTransition);
    assert(b.ApplyMidiCC64(64) == CTX81ZSustainState::PedalDown);
    assert(a.IsApplied() && b.IsApplied());
    assert(b.ApplyMidiCC64(0) == CTX81ZSustainState::PedalUp);
    assert(a.IsApplied() && !b.IsApplied());

    // Reject non-MIDI values without changing either state byte.
    assert(a.ApplyMidiCC64(128) == CTX81ZSustainState::InvalidValue);
    assert(a.IsRequested() && a.IsApplied());
    a.Reset();
    assert(!a.IsRequested() && !a.IsApplied());
    a.Reset(true);
    assert(a.IsRequested() && a.IsApplied());
    puts("TX81Z sustain state tests passed");
    return 0;
}

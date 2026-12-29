#include "../src/tx81zsustain.h"
#include <assert.h>
#include <stdio.h>

int main()
{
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

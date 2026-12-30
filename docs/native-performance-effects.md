# Native DX11 performance effects

The native DX11 performance effects are voice/performance behaviours selected by PCED EFSEL and backed by the four EFG memories. They are separate from the optional audio-buffer effects used by the host audio path.

## Implemented

- **Chord:** the engine expands an input note using the selected EFG chord row, allocates the generated pitches through the normal voice allocator, and groups them for note-off and sustain. Out-of-range generated MIDI pitches are rejected rather than wrapped. The current implementation does not expand mono/alternate-assign notes.
- **Pan model primitive:** source selection (LFO, velocity, note), direction, and range are decoded into a centred 0..127 pan position. The manuals do not publish the exact transfer curve, so this is a linear approximation. It is not yet wired to paired output-I/output-II performance-part routing.
- **Delay scheduler primitive:** implements the documented 10..1280 ms timing, -24..+24 semitone pitch interval, four-entry capacity, and oldest-entry replacement. It returns due retrigger events for the engine to consume.

## Not yet complete

The Pan primitive still needs to be connected to eligible output-I/output-II part pairs and the native performance routing path. The Delay scheduler still needs to be connected to the voice allocator, note lifecycle, and sustain handling. The Yamaha documentation describes feedback as velocity reduction and an indirect control of echo count, but does not provide the recurrence formula; the runtime must not invent a supposedly exact formula. The caller currently supplies each scheduled event's velocity.

The numeric Pan curve and the exact Delay feedback recurrence remain approximate/unknown until validated against a DX11 capture or instrument.

## Tests

The script tests/run_tx81zperformanceeffects_tests.sh checks Pan source/direction/range mapping and Delay timing, pitch interval, capacity, oldest-entry replacement, and argument validation. The test is included in the host-test workflow.

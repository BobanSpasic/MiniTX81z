# Native DX11 performance effects

The native DX11 performance effects are voice/performance behaviours selected by PCED EFSEL and backed by the four EFG memories. They are separate from the optional audio-buffer effects used by the host audio path.

## Implemented

- **Chord:** the engine expands an input note using the selected EFG chord row, allocates the generated pitches through the normal voice allocator, and groups them for note-off and sustain. Out-of-range generated MIDI pitches are rejected rather than wrapped. The current implementation does not expand mono/alternate-assign notes.
- **Pan:** velocity- and note-controlled Pan is connected to the performance note-on path. It derives the shared position from the selected EFG memory and scales only parts assigned exclusively to output I or II; output-off and I+II assignments are left untouched. The balance law keeps both sides at unity in the centre. The exact Yamaha transfer curve is undocumented, so position movement remains a linear approximation. LFO-driven Pan is not yet connected.
- **Delay scheduler primitive:** implements the documented 10..1280 ms timing, -24..+24 semitone pitch interval, four-entry capacity, and oldest-entry replacement. It returns due retrigger events for the engine to consume.

## Not yet complete

LFO-driven Pan still needs a phase/waveform source and periodic level updates. The velocity/note path is implemented but its precise transfer curve needs instrument comparison. The Delay scheduler still needs to be connected to the voice allocator, note lifecycle, and sustain handling. The Yamaha documentation describes feedback as velocity reduction and an indirect control of echo count, but does not provide the recurrence formula; the runtime must not invent a supposedly exact formula. The caller currently supplies each scheduled event's velocity.

The numeric Pan curve and the exact Delay feedback recurrence remain approximate/unknown until validated against a DX11 capture or instrument.

## Tests

The script tests/run_tx81zperformanceeffects_tests.sh checks Pan source/direction/range mapping, output-I/output-II balance gains, and Delay timing, pitch interval, capacity, oldest-entry replacement, and argument validation. The test is included in the host-test workflow.

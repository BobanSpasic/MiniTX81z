# Native DX11 performance effects

The native DX11 performance effects are voice/performance behaviours selected by PCED EFSEL and backed by the four EFG memories. They are separate from the optional audio-buffer effects used by the host audio path.

## Implemented

- **Chord:** the engine expands an input note using the selected EFG chord row, allocates the generated pitches through the normal voice allocator, and groups them for note-off and sustain. Out-of-range generated MIDI pitches are rejected rather than wrapped. The current implementation does not expand mono/alternate-assign notes.
- **Pan:** velocity- and note-controlled Pan is connected to the performance note-on path. It derives the shared position from the selected EFG memory and scales only parts assigned exclusively to output I or II; output-off and I+II assignments are left untouched. The balance law keeps both sides at unity in the centre. The exact Yamaha transfer curve is undocumented, so position movement remains a linear approximation. LFO-driven Pan now samples the live primary YM2414 LFO waveform exposed by the LLE backend and updates eligible output-I/output-II part levels from the audio-block update path. The sample is normalized from the LLE's sign/magnitude waveform representation into the centred 0..127 Pan control domain. Backends that do not expose a live LFO sample leave this source inactive; no synthetic oscillator is substituted.
- **Delay:** the first delayed note is now scheduled by the performance engine and retriggered through the normal voice allocator when due. It uses the documented 10..1280 ms timing, -24..+24 semitone pitch interval, and Effect Level scaling. Pending echoes are cancelled when their source note is released (unless sustain holds it); pedal-up, All Notes Off, and All Sound Off also cancel pending events. Generated echoes share the source note's release group. The pending-event scheduler holds up to 32 queued retriggers and replaces the oldest pending event when full. Separately, the engine limits simultaneously sounding delayed voices to four, keying off the oldest delayed voice when a fifth is triggered. A source-key Note Off can cancel its pending retrigger even if the source voice was already stolen by the allocator.

## Not yet complete

The Pan source conversion and exact transfer curve still need validation against a DX11 capture or instrument. The current LFO path uses the LLE primary LFO's raw bipolar PM waveform as a normalized control source; this is a reasoned software mapping, not a hardware-verified Yamaha Pan transfer curve. The velocity/note path is implemented but its precise transfer curve needs instrument comparison. Delay feedback recurrence and the lifecycle of more than the first echo remain unimplemented: the manual says Feedback controls velocity reduction and echo count but gives no recurrence formula. The current runtime deliberately emits only the first echo, and drops out-of-range pitches rather than claiming the undocumented fold-back rule.

The numeric Pan curve and the exact Delay feedback recurrence remain approximate/unknown until validated against a DX11 capture or instrument.

## Tests

The script tests/run_tx81zperformanceeffects_tests.sh checks Pan source/direction/range mapping, output-I/output-II balance gains, Delay timing, pitch interval, first-echo scheduling, source-note/sustain/All Notes Off cancellation, and argument validation. The test is included in the host-test workflow.

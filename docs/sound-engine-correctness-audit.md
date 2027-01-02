# Sound-engine correctness audit

This document separates implemented register-path behaviour from approximations that still need DX11/TX81Z reference validation. Host tests prove deterministic software behaviour; they do not prove the numerical curves match Yamaha hardware.

## Pitch envelope generator

The engine stores PR1/PR2/PR3 and PL1/PL2/PL3 from the DX11 VCED extension and advances the three-stage trajectory in `AdvancePitchEnvelope`. PL2 is held while the key remains down; PR3 begins after note-off. PEG pitch is added to portamento and pitch bend at the YM2414 register boundary.

Current numerical model:
- Pitch level is mapped logarithmically around PL=50, using the 1/8..8 pitch-ratio span described by DeicsOnze (approximately six octaves end-to-end).
- Each rate is converted to a duration by a bounded quadratic approximation (about 3.05 s at PR=0 and 50 ms at PR=99).
- Interpolation between stage endpoints is linear in pitch-level space.

The level span and rate-to-time curve are not yet established from a DX11 measurement or authoritative Yamaha rate table. Tests currently verify stage transitions, representative interpolation, held PL2, PR3 release, and the broad pitch range; they validate the implementation's present model, not hardware timing accuracy.

## Portamento

The engine supports voice-level enable, MIDI CC65 override, poly/full-time glide, mono/fingered eligibility, and independent pitch contribution alongside PEG.

Current numerical model:
- Full-range duration is a quadratic function of the 0..99 portamento-time setting, reaching approximately 30 seconds at the maximum setting.
- Duration is scaled linearly by the interval, capped at 36 semitones.
- Pitch trajectory is linear in semitone/log-frequency space.

The test uses a 12-semitone interval at maximum time and verifies the initial, halfway, and final register pitches. The test comment explicitly identifies the time curve as provisional. Do not treat this curve as a measured Yamaha TX81Z/DX11 portamento law.

## Operator level and key scaling

The driver combines output-level attenuation, carrier/algorithm offsets, key-velocity sensitivity, key-level scaling, and controller-derived EG bias before writing operator total-level registers.

- Velocity sensitivity uses 17 measured anchor rows and interpolates between them.
- Key-level scaling uses five measured sensitivity rows and interpolates between them.
- Both curves are compact approximations of published/measured TX81Z register data, not full per-value captured tables.
- The DX11/TX81Z VMEM path treats KVS and level scaling as non-negative values. The signed extension fields in the internal operator structure are not evidence that negative settings exist in this format.

Regression coverage should continue to compare register-level outputs at anchor points and edge notes/velocities. Avoid changing the curves without retaining the source data and provenance for each measurement.

## LFO and modulation

The YM2414-LLE backend exposes its live primary LFO PM sample for native Pan. That sample is currently converted from sign/magnitude into a centred 0..127 control value. The Pan path is deliberately inactive on register backends that cannot provide a live LFO sample.

This proves a live software signal path exists; it does not establish that Yamaha routes the exact same waveform, phase, polarity, or depth into DX11 Pan. Pitch/amp modulation depth, waveform and phase still need comparison against a DX11 capture or instrument.

## Performance LFO routing

The PCED LFO Select field is not a simple enable flag. Yamaha documents four choices: off, the first active instrument's LFO, the second active instrument's LFO, and vibrato. The first and second active instruments are determined by non-zero Max Notes, not fixed part numbers.

Current register-path implementation:
- LFO1 global registers are programmed from the first active instrument's voice.
- LFO2 global registers are programmed from the second active instrument's voice when one exists.
- Per-channel PMS/AMS selector bits route LFO Select 1 to LFO1 and LFO Select 2 to LFO2.
- LFO Select 0 clears both sensitivities.
- LFO Select 3 currently maps to LFO1 pitch modulation with amplitude modulation disabled. This is only a compatibility approximation: Yamaha's dedicated per-instrument vibrato mode, which uses each instrument's own voice LFO settings, is not yet reproduced.

Remaining LFO limitations:
- LFO speed is still linearly scaled in the driver; the TX81Z firmware uses waveform-dependent nonlinear mapping.
- Live controller contributions are not yet modeled as the firmware's additive PMD/AMD calculations, and LFO delay is not yet applied as a per-source envelope.
- The exact controller ownership rules when several instruments share one LFO need reference validation.
- Host tests validate register routing and deterministic register programming, not acoustic equivalence.

## Firmware-derived shared LFO controller ownership

The firmware disassembly in `raybellis/TX81Z/hi.asm` resolves two distinct
roles for each shared hardware LFO:

- The first and second performance instruments with non-zero Max Notes become
  the LFO1 and LFO2 source owners (`M784E` and `M784F`). These are not
  necessarily parts 0 and 1.
- Each active part's LFO Select is mapped to its selected source owner in
  `M7846`. LFO Select 3 remains the per-instrument software-vibrato path.
- `M7850` and `M7851` retain the lowest-numbered active part selecting LFO1
  and LFO2. The controller update routine uses that part's live modulation,
  breath, and foot values, but takes controller sensitivities from the
  corresponding source-owner voice.
- The engine now refreshes those shared depths when a performance is loaded
and when a relevant controller value changes (through either the MIDI-channel
or direct part-controller API). Per-note voice programming no longer rewrites
global LFO depth registers, avoiding note-order-dependent overwrites.
The OPZ modulation-depth registers are global per chip, not per voice. The
  engine now performs one controller-depth update per shared resource after
  matching MIDI controller state has been updated. It no longer writes the
  same global registers once for every sounding slot, or lets a later part
  overwrite them merely because it has another active note.

This change follows the owner and minimum-channel selection visible in the
firmware's performance initialization and controller-update routines. It
does not yet implement the separate software-vibrato path or the Timer1
per-channel delay envelope. Those remain explicit gaps; no guessed third
hardware LFO has been introduced.

## Next validation priorities

1. Obtain reference register traces or controlled audio captures for PEG rate endpoints and intermediate values.
2. Measure portamento time at several settings and intervals, including up/down glides, before replacing the provisional law.
3. Compare KVS and key-level scaling at the measured anchor rows and their interpolation boundaries.
4. Verify LFO waveform, phase, and Pan direction/range against DX11.
5. Keep host regression tests deterministic and separate from any claim of hardware-verified sound.


### LFO speed and controller modulation update

- LFO speed now follows the `ax81z` reverse-engineered `expo()` and 256-entry waveform-dependent lookup curve; waveform 3 uses the exponential value directly.
- Controller PMD/AMD updates now use additive modulation-wheel, breath-controller and foot-controller contributions, with Yamaha's exponential sensitivity conversion and the nonlinear AMD lookup curve. Aftertouch is not included in these documented sums.
- Controller updates are routed to LFO1 or LFO2 according to the performance part's `LFOSelect` value. `LFOSelect=0` and the still-unimplemented dedicated vibrato path do not rewrite shared LFO depth registers.
- The implementation currently uses a full LFO-delay factor (delay expired). The time-varying LFO delay envelope remains outstanding; no claim of complete controller/delay emulation is made.


### Dedicated software VIB routing

The firmware's VIB selection is a per-instrument software pitch-modulation
path. The phase and pitch-offset calculation runs in the CMI (Timer 2 counter-
match) interrupt, and the normal pitch update path adds that offset to the
channel frequency. It does
not use a third YM2414 LFO. The current emulator does not yet reproduce that
software calculation. Until it does, PCED LFO Select 3 now leaves the shared
hardware LFO sensitivity register disabled instead of incorrectly borrowing
LFO1. This prevents VIB parts from changing or depending on another
performance part's shared LFO. The audible vibrato remains unimplemented.
The firmware's 100-entry `D_9B6D` table has now been transcribed as
`SoftwareVibratoPhaseIncrement` in `src/tx81zlfo.h`, with range validation
and the 16-bit wrapping phase-advance primitive tested. This establishes the
exact speed-to-phase-increment stage, but not the complete VIB waveform or
depth/delay calculation; the helper is not yet connected to live voices.


#### CMI cadence and decoded VIB data flow

The interrupt dispatcher in `raybellis/TX81Z/hi.asm` toggles `M006D` on
each CMI entry. The negative branch calls `F_A390`, `F_AAF7`,
`F_AA1A` and `F_A538`; the other branch calls `F_A64D`, then the
controller/effects work. Consequently, `F_AAF7` executes on alternating CMI
interrupts, not on every CMI and not on the OPZ IRQ1 note-event interrupt.
The timer is configured for the E clock divided by 128, and its initialization
sets the Timer 2 counter-match register `TCONR` to 72. This source establishes
the divide-by-two relationship between CMI entries and VIB updates and the
hardware divider/match setting. The absolute frequency still depends on the
instrument's E-clock rate and the counter's match-count convention; do not
assume 96 Hz or a sample-rate-based update.

The data path now established from the disassembly is:

- `F_9B02` reads the voice LFO speed at VCED offset `$36`, indexes
  `D_9B6D`, and stores the resulting 16-bit increment in the per-instrument
  `M781E` array.
- `F_AAF7` adds that increment to the per-instrument 16-bit phase in
  `M7836`. It folds the updated phase into a signed triangular waveform sample,
  scales its magnitude using the per-part depth fields at `M7D73` and the
  high byte of the per-part `M77A6` state, restores the sign, and writes a
  sign-extended 16-bit pitch-offset value to `M77B6`.
- `F_A354`, called by the ordinary operator pitch calculation, selects the
  applicable per-part pitch-offset state and resets the relevant delay state
  when the LFO delay has not reached its terminal value. The ordinary pitch
  calculation then adds the selected `M77B6` contribution to the channel's
  base pitch and other pitch offsets.

This confirms the phase table is an increment per *VIB update*, and that the
VIB result is an additive pitch offset rather than a hardware-LFO sensitivity
register write. The exact meaning/scaling of the intermediate fields
`M7D73`, `M77A6`, `M7796`, and the complete waveform/depth envelope still
needs instruction-level reconstruction before the pitch offset can safely be
implemented. The note/pitch programming helper `F_A354` also shows a concrete
restart condition: when the selected part's `M780E` delay state differs from
`$1300`, it clears that part's `M7796` and `M77A6` state. `F_A64D` advances
`M780E` by the corresponding `M7796` value, saturating at `$FFFF`; when the
counter reaches that terminal value it also updates the corresponding
`M77A6` word. `F_AAF7` uses the high byte of `M77A6` as an 8-bit scale factor in its
per-part pitch calculation. This establishes a linked per-part delay/accumulator state
machine, but the meaning of the terminal value and the precise state transition
around it are not yet fully resolved. The absolute CMI rate and delay restart semantics also remain
open. No waveform, depth curve, or update rate is inferred from the phase
table alone.


#### Software VIB waveform and scaling arithmetic

A closer instruction-level reading of `F_AAF7` resolves the waveform shape.
After adding the per-part increment to `M7836`, the routine doubles the
16-bit phase and uses the carry to complement the high byte on the second
half-cycle. It then biases the result by `$80`. This produces a signed,
piecewise-linear triangular waveform over the 16-bit phase cycle; it is not a
sine lookup and must not be implemented as one.

The routine then performs this exact byte-oriented arithmetic:
1. Adds the two per-part depth bytes at offsets `$00` and `$08` in the
   `M7D73` record, saturating the sum at `$FF`.
2. Multiplies that sum by the high byte of the part's `M77A6` word and keeps
   the high byte of the 16-bit product as an 8-bit scale factor.
3. Multiplies the absolute triangle sample by that scale. For negative
   samples, it takes the two's-complement of the 16-bit product.
4. Takes the signed high byte of that product, sign-extends it, then shifts
   the resulting 16-bit value left once. The result is stored in `M77B6`.

The host helper now mirrors these integer operations, including both
truncation points and the final factor-of-two shift. It deliberately accepts
the two decoded depth bytes and the envelope byte as inputs; the voice-data
conversion that supplies them is still being reconstructed.

This establishes the waveform shape and the integer arithmetic structure.
The same `M7D73` and `M7D7B` per-part arrays are also read by `F_AA1A`
when composing the shared hardware-LFO AMD values: that routine combines
source-part values with the selected LFO owner's state before writing the
hardware depth register. This is a useful cross-check that these are shared
modulation/depth inputs, not a standalone waveform table. `F_9D12` also
populates `M7D7B` from the selected voice's VCED `$38` field through
`MUL_660`; the complete meaning of this conversion and the provenance of
`M7D73` still need tracing.

The initialization path is now partly decoded. `F_9C35` reads the
voice's LFO Delay byte at VCED offset `$37` and calls `F_9CF5`. That
routine computes the initial `M780E` word exactly as follows, where
`d` is the voice delay value and `r = 99 - d`:

- `shift = 7 - ((r & $70) >> 4)`
- `M780E = (($10 | (r & $0F)) << 9) >> shift`

The result ranges from `$1300` at delay 0 to `$0040` at delay 99.
`GetFirmwareVibratoDelayInitialCounter()` now reproduces this conversion
and has boundary and intermediate-value tests. This counter is a firmware
fixed-point state, not an audio-frame duration; it must not be confused with
the independently measured completion-time table.

The CMI dispatcher calls `F_AAF7` on one alternating branch and
`F_A64D` on the other. Therefore phase/pitch calculation and delay-state
advancement occur on alternate CMI entries, each at half the CMI entry rate.
`F_A64D` increments `M780E` by the selected part's `M7796` word with
saturation; when `M780E` reaches `$FFFF`, it also increments `M77A6`
using the saturated counter value.

The remaining unknowns are where a nonzero `M7796` is assigned (the
available assembly contains only its reset and read references), the
voice-parameter-to-`M7D73` conversion, the precise `M77A6` progression
and restart semantics, and the exact unit conversion between `M77B6` and
the pitch accumulator. The helper deliberately models only the proven
initial-counter conversion; the live software-VIB state machine remains
unintegrated pending those answers.
Those are still required before connecting this path to the live engine.


#### VIB pitch-offset insertion point

The normal operator pitch routine `F_A155` calls `F_A354` before preparing
operator pitch data. Later in that same routine it adds the selected part's
`M77B6` word to the existing per-part pitch contribution from `M78C3`
(with the first-part/LFO-select condition handled explicitly), then adds the
remaining note/operator pitch offset before converting the result to the OPZ
pitch register value. Thus `M77B6` is injected in the normal pitch-offset
accumulation path, not by changing the OPZ hardware LFO registers.

The VIB result is stored as a signed 16-bit value with its low bit cleared
(the routine sign-extends the 8-bit product and then shifts the word left
once). This gives a concrete representation and insertion point, but the
absolute pitch-unit calibration still needs to be derived from the complete
`M78C3`/pitch-register conversion path and compared against measured
instrument behavior. Do not map the value directly to cents or semitones yet.


### Measured LFO delay timing

The TX81Z register-level analysis by androuet (2020-11-30, “TX81Zを解析した（LFO Delay編）”) reports measured completion times for all VCED LFO Delay values 0..99. Times are expressed in 1/48-second ticks; the measured table is transcribed literally into `src/tx81zlfo.h`. The report notes approximately ±1 tick measurement variation.

The same analysis describes the envelope:
- Delay 0 applies full modulation immediately.
- For nonzero delay, PMD and AMD remain at zero through the first half of the completion interval.
- PMD then rises linearly to its converted 0..127 depth at completion.
- AMD rises on an A-shaped curve; its exact curve has not yet been transcribed from the source graph.

The new helper converts the measured tick table to audio frames and computes the documented PMD ramp. Host tests cover delay values 0, 1 and 99, sample-rate scaling, the half-time boundary, intermediate PMD and completion. This is a tested timing primitive, not yet integrated into the shared LFO register streams. AMD's A-shaped curve and shared-source restart/ownership semantics remain open items. The TX81Z owner's manual quotes roughly 15 seconds at delay 99, while the register analysis measures about 21.3 seconds; the implementation preserves the register-analysis measurement pending instrument verification. A later firmware memory-map analysis identifies a per-channel LFD-derived state value, per-channel LFO source selection (including the software vibrato source), and explicit owner-instrument indices for LFO1 and LFO2. This supports modelling delay and vibrato as channel/voice state coordinated with two shared hardware LFOs, rather than treating the third source as another YM2414 LFO.


#### Software VIB delay-counter write audit (2026-12-30)

A full symbol-reference scan of the available HI-bank firmware source (raybellis/TX81Z/hi.asm) materially narrows the delay-state question:

- The only direct references to M7796 are its address declaration, the two-byte clear in F_A354, and the indexed read in F_A64D. No direct store or increment to this array appears in the HI-bank source. The LO-bank source has no references to M7796.
- F_A64D adds each M7796 word to its corresponding M780E word, saturates at $FFFF, and, on overflow, adds the same M7796 word to M77A6. It does not generate a nonzero increment itself.
- F_A354 clears both the selected M7796 and M77A6 words whenever the selected M780E value differs from $1300. It does not set either word to a nonzero value.
- F_9C35 initializes M780E from the selected voice's VCED LFO Delay byte. It does not initialize M7796 or M77A6.

Therefore the earlier description that F_A64D advances the delay state must be read conditionally: it advances only if some other code has already provided a nonzero M7796. The published HI/LO assembly currently available does not show that producer. If the arrays are zero-initialized and no indirect writer exists, this part of the disassembled firmware would leave M780E unchanged and never advance M77A6. That apparent contradiction may indicate an indirect write through a generic pointer, missing firmware source, or an incomplete disassembly/label map. It is not safe to assume which explanation is correct.

The VCED $38 conversion is clearer: F_9D12 reads that byte, calls MUL_660 (multiply by $A5, then shift the 16-bit product left twice), and writes the resulting byte sequence to M7D7B via F_9AD2. This is an exact source-value conversion for the second per-part depth array. The producer of the corresponding M7D73 array remains to be traced.

Implementation consequence: keep the initial-counter helper and arithmetic unit tests, but do not create a live VIB delay envelope from the apparent F_A64D recurrence. Before integration, search for indirect writes to the RAM range containing M7796 in the full firmware image or obtain a RAM trace from hardware. This audit also means the current helper's envelope argument must remain caller-supplied; it is not yet a derived firmware delay state.


#### Follow-up: per-part depth-array provenance and update dispatch

A second pass over every symbol reference in the available HI-bank listing confirms that M7D73 has no direct store instruction under its symbol or absolute address. Its only labelled references are reads in F_AAF7 and F_AA1A. By contrast, M7D7B is explicitly populated by F_9D12 from VCED offset $38. This makes the two inputs asymmetric in the published listing; it would be incorrect to infer that M7D73 is populated from the adjacent VCED field without evidence.

The performance-update dispatch at the CMI path alternates F_AAF7/F_AA1A with F_A64D. The part update routine calls F_9B02, F_9C35, F_9AC2, F_9C76 and F_9D12 through the common F_92E3 dispatcher. F_9C76 populates other modulation arrays (M7D13 and M7D3B) from voice offsets $39, $48, $4A, $6D, $47, $49 and $6C; it does not populate M7D73. This excludes one plausible but incorrect attribution of the missing depth-array producer.

The remaining likely search path is indirect memory access in generic table-copy/update routines, or initialization/data movement performed outside the published HI-bank source. Until that path is identified, M7D73 must be treated as an externally supplied per-part modulation-depth byte. No guessed VCED offset or live VIB depth conversion has been added.

A further cross-reference clarifies the role of M77A6 without resolving its
missing increment producer. F_A94B reads the selected part's M77A6 high byte
when composing the OPZ hardware AMD register ($17 or $19), multiplying it
with the controller-scaled amplitude-modulation depth. F_AA1A likewise
multiplies the selected M7D7B PMD depth by the corresponding M77A6 high byte
before writing the shared hardware PMD register. Therefore M77A6 is not
merely a software-pitch-vibrato envelope: the same per-part state also scales
the hardware LFO's amplitude- and pitch-modulation depths. The CMI dispatcher
runs F_A64D and F_A94B on the same alternating branch, while F_AAF7 and
F_AA1A run on the other branch. This strengthens the interpretation of
M77A6 as a shared LFO-delay/modulation-depth envelope state, but does not
establish the units or source of M7796 and must not be treated as proof that
the envelope actually advances in the available listing.


#### Native Delay feedback recurrence from firmware

A follow-up disassembly pass located the native Delay event lifecycle in the
published HI-bank source. `F_EA0E` allocates/initializes one of four 0x18-byte
records at `M7751`..`M7754`; `F_EAE6` advances their countdowns from the
Timer 1 output-compare interrupt path (not the alternating CMI modulation
branch); `F_EB28` starts each delayed note and updates its feedback level; and
`F_EBB1` stops the corresponding delayed note. This confirms the four
simultaneously tracked delay-note records are firmware state, not a generic
host echo buffer.

The 0x18-byte record fields used by the Delay routines are now mapped from
the disassembly:

| Offset | Meaning | Evidence |
|---:|---|---|
| 0x00 | Original source note | Written by F_EA0E; read by F_EB28/F_EBB1 |
| 0x04 | Current internal level accumulator | Initialized by F_EA0E; advanced by F_EB28 |
| 0x08 | Echo pitch-step count | Initialized to 1; incremented after each delayed NOTE_START |
| 0x0C | Stop-note count | Initialized to 0; incremented by F_EBB1 |
| 0x10 | Next echo countdown | Initialized/reloaded to EF1T+1; decremented by F_EAE6 |
| 0x14 | Delayed-note stop countdown | Initialized/reloaded to EF1T+1; decremented by F_EAE6 |

F_EAE6 is reached from the Timer 1 output-compare interrupt. OCI schedules
the next compare at OCR1H = FRCH + 14139; its dispatcher also checks the
saved Timer 2 status before calling F_EAE6. Therefore the compare interval
alone is not yet sufficient to claim the effective Delay countdown tick in
milliseconds. The user-facing Yamaha time parameter is documented in 10 ms
steps; DelayTimerTickMs keeps that nominal value adjustable until the timer
clock and dispatch cadence are fully calibrated.

The current host scheduler still has a 32-entry pending queue. That is a
software staging limit, not a claim of firmware equivalence: Yamaha has four
coupled records, each tracking both echo creation and delayed note stopping.
Replacing the queue with those four complete records is part of the remaining
native Delay lifecycle work.

A standalone `CTX81ZDelayRecordBank` now models the four 0x18-byte records.
Each record carries the source note, internal level accumulator, echo count,
stop count, echo/stop countdowns, delay, pitch and feedback. `Tick()` follows
the F_EAE6 order: process an expiring echo first, then an expiring stop for
that record. Echo events use F_EB28's pitch fold, instrument-code selection
and feedback recurrence; stop events use F_EBB1's pitch/count progression.
`NoteOff()` starts the independent stop countdown for the oldest matching
record. When all four records are occupied, `F_EA0E` clears record zero and
calls `F_E821`; the model now replaces record zero and returns a
`stopInstrumentVoices` signal so its caller can perform the corresponding
instrument-wide stop. It does not silently reject the fifth record or pretend
the replacement is an oldest-note eviction. Tests exercise this overflow
behavior, the complete nine-echo feedback-7 sequence for a low initial level,
delayed stopping of all generated notes, and record retention until both
feedback and stopping finish. The stop-all signal is modeled, but the live
engine routing to the selected instrument's allocated voices is still pending.

This record bank is currently a tested model, not yet the engine's live event
source. The existing 32-entry scheduler and velocity-based live echo path
remain active until the host engine can route record events to note allocation
and note release without losing the source-note/echo identity. The final per-operator arithmetic in `F_A155` is now isolated as
`CTX81ZDelayOperatorLevel::Calculate()`. It reproduces the firmware's
multiply-high operation (`M00F0 * M78D3[$20]`), saturating addition of the
M78D3 base and M7943 note term, the M78A3 `$FF` sentinel check, conditional
M7873 addition, and final right shift before the operator TL write. Tests
sweep all 65,536 accumulator/coefficient pairs against five boundary values
for each of the three additive terms. The M78D3 and M7943 construction paths are now narrowed down further.
`F_9FEC` builds the M78D3 base/coefficient pair from the operator record's
byte at offset `$09`; the coefficient is stored at the parallel `$20` offset.
`F_9F00` builds 29 M7943 entries per operator and instrument (operator stride
29 bytes, instrument stride `$74`/116 bytes), using the operator's level-scaling
parameter, algorithm/assignment-dependent base and the `D_9FBC` curve. `F_A01B`
builds M791B's per-instrument semitone offset from the voice transpose and,
in performance assignment mode, the part note shift. `F_A155` adds that offset
to the incoming note, folds it by octaves into the firmware's 0..95 note range,
uses `D_A2F0` to select one of the 29 M7943 entries, then applies M78D3 and
M7873. M7873 is separately updated by the controller/EG-bias path; its live
state must be resolved rather than replaced with a constant.

This validates the arithmetic tail and identifies the table-generation
routines, but the host-side translation of the complete F_9F00 table builder
and M7873's controller/EG state is still open. The helper is therefore not
connected to live Delay voices yet; no provisional output-level values are
being substituted.

The firmware's `M00F1` destination is now traced one step further. `F_EB28`
loads the record accumulator into `M00F1`; `NOTE_START` calls `F_83C0`, which
copies it into `M00F0`; and `F_A155` multiplies `M00F0` by each operator's
`M78D3` coefficient, adds the corresponding `M78A3` base, clamps the result,
and maps it through `D_A2F0` before writing the OPZ operator output-level
registers. Therefore the accumulator is an input to per-operator output-level
calculation, not MIDI velocity. The host engine must reproduce this adjustment
at the operator level (or provide a deliberately provisional, separately
tunable approximation); it must not pass the accumulator as a MIDI velocity.

The feedback update in `F_EB28` is now decoded exactly. After starting an
echo, firmware increments the per-record echo counter, adds one of eight
constants from `D_EBA9` to the record's current level, and stops the
recurrence if the 8-bit addition carries or the result is at least `$78`.
The table, indexed by the EFG1 feedback parameter `EF1F`, is:

| Feedback | Additive step |
|---:|---:|
| 0 | `$FF` |
| 1 | `$76` |
| 2 | `$3B` |
| 3 | `$27` |
| 4 | `$1D` |
| 5 | `$17` |
| 6 | `$13` |
| 7 | `$0E` |

This recurrence is implemented as `CTX81ZDelayFeedback::Advance` and
covered by host unit tests, including the carry and `$78` termination cases.
The value being updated is the firmware's intermediate level accumulator,
not a raw MIDI velocity; it is copied into `M00F1` immediately before
`NOTE_START`. Therefore the helper intentionally does not yet convert
that accumulator into a user-facing velocity or schedule repeated live echoes.

The initial-level calculation in `F_EA0E` is also now transcribed by
`CTX81ZDelayFeedback::InitializeLevel`. For EFG1 Delay Level `L` and the
source-note map byte `K = D_VELOCITY_MAP[note]`, firmware computes
`P = L * $A5`, shifts the 16-bit product left twice, takes the high byte,
complements it and shifts right once, then adds `K`. A carry or result
`>= $78` rejects the first echo; a zero result is changed to one. The helper
validates the documented 0..99 range and has boundary/acceptance tests.
The exact 128-byte `D_VELOCITY_MAP` is also transcribed as
`CTX81ZDelayFeedback::GetKeyMapValue`, and `InitializeForNote` combines it
with the firmware calculation. The map is indexed by the original MIDI note,
not by the transposed echo pitch. This is still the firmware's internal level
accumulator, not MIDI velocity or a directly calibrated operator output
level; it remains separate from the host engine's current velocity-based
first-echo approximation until the complete `NOTE_START` level mapping is
connected and tested.

The source-note Note Off path is also mapped. F_EA9B finds the first record
for the original note whose stop counter at offset 0x0C is still zero, sets
that counter to one, and starts its stop countdown at EF1T+1. F_EBB1 then
stops the transposed note corresponding to that counter, increments it, and
reloads the stop countdown until the stop counter equals the echo counter
and the feedback accumulator is zero; only then is the record cleared.
Consequently, firmware does not simply discard all pending echoes on source
Note Off. The current host engine still cancels the group's pending event and
releases its active group immediately; this is a known lifecycle mismatch to
replace when the four-record state model and level mapping are integrated.

The initial accumulator is prepared in `F_EA0E` from `EF1L` and
`M00F1` (the latter is loaded from the key-indexed `D_VELOCITY_MAP`
for the source note). The firmware also uses the note's source-part identity
and an independently maintained countdown. These details still need to be
traced through the complete event/interrupt path before replacing the current
single-echo engine path. In particular, the event record's per-echo counter
also drives repeated pitch transposition in `F_EB28`. The exact octave-folding
rule is now transcribed as `CTX81ZDelayPitch::Calculate`: apply `EF1P - 24`
once per echo, adding octaves while below MIDI note 0 and subtracting octaves
while above MIDI note 127. The host test compares this helper against a
separate literal model of the firmware's 8-bit branch sequence for all 128
source notes, all 49 pitch settings and the first eight echo counts.
The helper is now used when the engine starts the first live delayed note,
so notes at either MIDI boundary are octave-folded instead of being dropped.
The event structure also carries an echo counter for the eventual recurrence
path, but the live scheduler still creates only the first echo; feedback state
and the exact level-to-voice mapping remain to be integrated.

### Follow-up: native Delay note-level table and dynamic term

The F_9F00 table builder is now translated one step further. After deriving
its voice-dependent coefficient and algorithm-dependent base, firmware walks
the 29-byte D_9FBC curve. For each entry it stores:

`min(255, ((D_9FBC[i] * M007C) >> 8) + M007D)`

The new `CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable()` helper
implements that exact arithmetic and curve. Host tests exhaustively compare
all 256 coefficient values, all 256 base values, and all 29 entries against
an independent integer reference (1,900,544 output comparisons). This verifies
the table's arithmetic tail, not the derivation of the two voice-dependent
inputs; those still need to be connected to the selected VCED operator and
performance assignment.

The direct writer of `M7873` is in `F_A68F`. The CMI dispatcher calls
`F_A68F` after its controller/envelope update path, and the Note On path
can call it twice after `F_ECFE`. It loops over the four operators of the
selected instrument, uses the per-operator records rooted at `M7D1B`,
`M7D23` and `M7D2B`, and incorporates the instrument's Breath and
Foot controller values. The resulting per-operator dynamic value is stored
in `M7873` and consumed by `F_A155` unless the earlier `$FF`
sentinel suppresses that addition. This confirms that `M7873` is a live,
controller/envelope-dependent contribution rather than a fixed voice constant.

The remaining task is to translate the complete `F_A68F` state inputs
and update cadence, including how the `M7D1B`/`M7D23`/`M7D2B`
operator records are initialized from the voice and performance data. The
live Delay path intentionally remains provisional until those values can
be derived without guessing.

### Follow-up: initialization of the F_A68F per-operator inputs

The initialization path for two of the three per-operator arrays has now been
identified in the HI-bank voice-parameter dispatch table:

- `F_A100` reads VCED byte offset `0x43`, calls `MUL_660`, and writes
  four values starting at `M7D1B`.
- `F_A110` reads VCED byte offset `0x4C`, calls `MUL_660`, and writes
  four values starting at `M7D33`.
- `MUL_660` is the literal 16-bit sequence `value * 0xA5`, shifted left
  twice, with the high byte retained. This maps legal VCED values 0..99 into
  0..255.

`F_A68F` addresses these arrays using the same operator index: its
`$18,X` accesses resolve from `M7D1B` to `M7D33`. The routine
writes the intermediate Breath-adjusted values at `$08,X` and
`$10,X`, which resolve to `M7D23` and `M7D2B` respectively.
Those two arrays are therefore runtime state, not additional VCED source
fields. Their values depend on the active instrument controller state and
must be recomputed as `F_A68F` runs.

Added `CTX81ZDelayOperatorLevel::ScaleVcedParameter()` for the exact
`MUL_660` operation, with exhaustive tests for all 100 legal VCED values
and invalid-input behavior. This verifies the scalar conversion but does not
yet model instrument selection, controller state, the Breath/Foot arithmetic,
or the full `M7873` update loop. Those remain prerequisites for routing
the dynamic term into the live Delay operator-level path.


### Native Delay: decoded F_A68F controller/operator update

A full instruction-level pass over the HI-bank `F_A68F` now clarifies the
relationship between the voice-derived arrays and the live Delay contribution.
This routine is called from the alternating CMI dispatcher after
`F_ECFE`; it is therefore a periodic controller/effect update, not a
one-time VCED conversion.

The two VCED-derived four-operator arrays are initialized by `F_A100` and
`F_A110`:
- VCED offset `$43` is passed through `MUL_660` and copied to
  `M7D1B..M7D22` (four values, eight-byte operator stride).
- VCED offset `$4C` is passed through the same conversion and copied to
  `M7D33..M7D3A`.
- `MUL_660` is exactly `(value * $A5 * 4) >> 8`, with the 16-bit
  intermediate semantics of the target CPU.

For each operator index `i=0..3`, the first loop of `F_A68F` addresses
the operator record at `M7D1B + 8*i`. Its `$18,X` operand is the
corresponding `M7D33[i]`; the `$08,X` and `$10,X` operands are
`M7D23[i]` and `M7D2B[i]`. The routine selects the part through
`M793B[i]`, reads that part's breath-controller value from
`INST_BREATH`, and performs byte multiply/subtract operations with
carry-sensitive saturation. It then combines table values from
`D_A82B`, the performance feedback state at `M776D`, and (when the
performance effect flag is active) the corresponding `M7753` state.
The resulting intermediate is converted through the `D_A82B` table and
stored into the operator's `M7893` word pair. A bounded lookup through
`D_A92B` then emits the per-operator control value.

The second loop walks the selected operator/part combinations using
`M7853`, `M7D23`, `M7D2B`, and `M7913`. It multiplies the selected
`M7853` byte by the matching `M7D23` byte, complements the high-byte
result, and maps it through `D_A82B`. The low three bits of the
`M7913` entry select a conditional branch; branches that enable the
dynamic addition add the matching `M7D2B` value with saturation. The
result is stored in `M7873` at the combined part/operator index
(`M0090`). This is the dynamic term consumed by `F_A155` when
programming each operator's total level. The routine also uses the
same value while updating the effect's own OPZ control output.

Consequences for the emulator:
- `M7D23` and `M7D2B` are not additional VCED fields. They are live
  four-byte per-operator state arrays consumed and updated by the
  controller/effect routine.
- `M7D33` is the scaled VCED source for the breath-dependent calculation;
  `M7D1B` supplies the other per-operator source term.
- `M7873` is not a fixed voice parameter. It is a periodically refreshed,
  part/operator-indexed dynamic adjustment, and the Delay operator-level
  path must consume the value corresponding to the actual part and operator.
- The branch decisions depend on the current part assignment, performance
  effect state, and per-operator mode bits. A static approximation from
  VCED alone cannot reproduce them.

The host implementation has not yet connected this routine to allocated
OPZ voices. The exact source arrays and data flow are now substantially
better constrained, but a faithful port still needs the complete initialization
and writer provenance for `M7D23`, `M7D2B`, and `M7853`, plus a direct
instruction-level test model for the two loops. Do not yet describe the
live Delay operator attenuation as firmware-exact.


A subsequent writer-reference scan resolves the remaining `M7853` provenance:
`F_9D68` reads the selected voice byte at offset `$07`, maps it through
`D_9D89 = {00,25,49,6E,92,B7,DB,FF}`, and writes the result into
`M7853` using an eight-byte part stride and a four-entry operator loop.
Thus `M7853` is a voice-derived per-part/per-operator eight-level scaling
array, not an unknown controller input. This also shows that the
`F_A68F` second loop combines a voice-derived scale with the dynamic
`M7D23` state, then conditionally adds `M7D2B`.

The available HI-bank source contains no writer to `M7D23` or
`M7D2B` outside `F_A68F`; that routine updates these arrays in place
from the VCED-derived `M7D1B`/`M7D33` inputs and the current breath and
effect state. Their initial values and reset lifecycle therefore still need
to be traced through RAM initialization and any low-bank or indirect writes.


### Correction: Delay operator state layout and refresh cadence

The address arithmetic in `F_A68F` makes the state layout more precise than
the earlier description. The four-byte arrays are not independent blocks:
`M7D23` is exactly `M7D1B + 8`, and `M7D2B` is exactly
`M7D1B + 16`. The first loop indexes the operator record by byte and
accesses offsets `$00`, `$08`, and `$10`; it reads the breath-scaled
VCED input at offset `$18` from the separate `M7D33` block. Therefore
each operator has a compact record with three live fields plus the
corresponding `M7D33` input, rather than four separately initialized
parameter arrays.

The two VCED conversion routines are copied into the target state by
`F_9AD2`, which writes `M007B` sequential bytes starting at `DPTR`.
Their callers establish the copy count and destination. This confirms that
the `M7D1B` and `M7D33` source blocks are voice-data-derived initial
inputs; `F_A68F` then mutates the two in-record working fields
`M7D23` and `M7D2B`.

Refresh timing is also now confirmed from the call sites:
- The normal CMI dispatcher calls `F_ECFE`, then `F_A68F`, then
  `F_A94B` on its alternating CMI path.
- The startup/initialization path calls `F_A68F` twice consecutively
  after its conditional `F_ECFE` call.
- Consequently, the dynamic operator state is periodically recomputed in
  the firmware interrupt path, with an initialization double pass. It must
  not be modeled as a value calculated only on Note On.

The exact target update loop still needs a cycle/interrupt-safe host
integration design. In particular, the emulator should snapshot the
per-part breath and effect inputs consistently before updating the four
operator records, then publish the resulting `M7873` values atomically to
the audio path. This document corrects the earlier wording that implied
`M7D23` and `M7D2B` were separate arrays outside the operator record.

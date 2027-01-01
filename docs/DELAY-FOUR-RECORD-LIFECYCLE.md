# Native DX11 Delay four-record lifecycle model

## Firmware basis

The state layout and transitions are transcribed from the HI-bank firmware at
`raybellis/TX81Z`, commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`:

- `F_EA0E`: allocate a record, calculate its initial attenuation level,
  and initialize its echo timer.
- `F_EA9B`: find the first matching source note not already stopping and
  initialize its independent stop timer.
- `F_EAE6`: visit records in index order, processing echo before stop.
- `F_EB28`: calculate and start the next echo, increment echo count, then
  advance the feedback level.
- `F_EBB1`: calculate and stop the next delayed note, increment stop count,
  and clear the record only after the stop count catches the echo count and
  feedback has terminated.
- `F_E821`: selected-instrument voice-stop path used when all four record
  slots are occupied and record zero is replaced.

## Record layout

The firmware stores four records in a **structure-of-arrays** layout,
not as four contiguous 0x18-byte structures. The record index is the byte
offset 0..3 within each field array. The six arrays begin at:

| Firmware address | Meaning | Host field |
|---|---|---|
| `M7751` (`$7751..$7754`) | Source MIDI note; zero means free | `SourceNote` / `Active` |
| `M7755` (`$7755..$7758`) | Current feedback attenuation level | `Level` |
| `M7759` (`$7759..$775C`) | Number of echoes already started; begins at one | `EchoCount` |
| `M775D` (`$775D..$7760`) | Number of delayed notes already stopped; zero means no stop pending | `StopCount` |
| `M7761` (`$7761..$7764`) | Echo countdown | `EchoCountdown` |
| `M7765` (`$7765..$7768`) | Stop countdown | `StopCountdown` |

This follows the firmware's indexed accesses: it selects a record with
`X = M7751 + recordIndex`, then accesses the other fields at offsets
`+$04`, `+$08`, `+$0C`, `+$10`, and `+$14`. The equates `M7751` through
`M7754` therefore name the four source-note bytes, not four structure bases.

There is also a significant RAM overlay with the phase-effect path.
`F_ED1E` indexes an eight-byte per-slot modulation array from `M7753`, and
uses an eight-byte active-slot flag array from `M775D`. These ranges overlap
the Delay field arrays: `M7753..M775A` overlaps source-note, level and
echo-count bytes, while `M775D..M7764` overlaps stop-count and echo-countdown
bytes. The phase-effect routine also uses `M7751` and `M7752` as shared
intermediate values, which are Delay source-note bytes. Thus the overlap is
not limited to one table. The host's phase-effect and four-record classes are
logical models of different firmware paths; they must not be combined as
simultaneously independent backing storage without first resolving the
firmware's effect-mode selection, lifetime and aliasing rules.

The host model stores effect parameters, a monotonically assigned record
identity, and source ownership metadata. Those are host-side routing fields,
not additional Yamaha RAM fields.

## Transition rules

1. Allocation selects the first free record in index order. If all four are
   occupied, firmware replaces record zero; it does not evict the oldest
   record. `AllocateOwned` reports this through `stopInstrumentVoices`,
   allowing the engine adapter to perform the selected-instrument stop.
2. The caller supplies the DX11 Effect Level, delay-time, pitch and feedback
   parameters. The model calculates the initial level using the firmware
   key map and `F_EA0E` arithmetic. The first echo timer is
   `delayTime + 1` firmware ticks.
3. A new record starts with `EchoCount=1` and `StopCount=0`; the original
   note is already sounding. At an echo deadline, the next note is calculated
   from the source note, pitch parameter and `EchoCount`; an echo-start
   event is emitted. The count increments, then the firmware feedback
   recurrence advances the level. Carry or a value at/above 0x78 terminates
   further echoes.
4. `NoteOffOwned` matches the source note and exact host ownership tuple
   (part, instrument, voice, allocator-generation token). It selects the
   oldest matching record not already stopping and starts the independent
   stop countdown. It does not cancel every pending echo.
5. At each stop deadline, the model calculates the note from `StopCount`,
   emits a stop event, and increments the stop count. The record is cleared
   only when `StopCount == EchoCount` and the feedback level is zero.
6. If echo and stop deadlines coincide, the echo is processed first, matching
   the instruction order in `F_EAE6`.

## State ownership boundary: record bank versus per-chip refresh

The firmware evidence does **not** justify creating one four-record bank per
physical OPZ chip. The four-record arrays are a single firmware RAM region
selected by the performance instrument gate (M784E); their record index is
not a physical chip or local OPZ channel. By contrast, the dynamic M7873
table and the M006D/M7767 refresh scheduler are explicitly per physical
chip in the refresh audit.

The host architecture must therefore keep these ownership domains separate:

- One performance-level CTX81ZDelayRecordBank for the four firmware records,
  pending confirmation from a further trace of the exact selected-instrument
  and multi-chip routing behavior.
- Per-chip refresh state/coordinator for M7873, M006D, M7767, and the
  transactional OPZ write acknowledgement.
- An explicit mapping from each generated record event to the physical chip
  and local OPZ slot that will render that echo. The record index must never
  be used as a chip/slot selector.
- A single coherent owner for the aliased M7751..M7768 RAM overlay. The
  Delay record and phase-effect models cannot be instantiated as independent
  simultaneously live backing stores. Effect-mode selection and transition
  lifetime must be resolved before either model is wired into the live engine.

This is an architectural constraint, not a claim that multi-chip echo routing
has been implemented. Until the routing and shared-RAM lifetime are proven,
keep the four-record bank and per-chip refresh bank as separate host models
and do not connect either to live note allocation.

## Host implementation and validation

The pure state model is `CTX81ZDelayRecordBank` in
`src/tx81zperformanceeffects.h`. Its tests are part of
`tests/tx81zperformanceeffects_test.cpp`, run by
`tests/run_tx81zperformanceeffects_tests.sh`. Coverage includes feedback
termination, independent echo/stop counters, owner-qualified same-pitch
Note Off, record/owner identity in emitted events, invalid allocation
atomicity, four-record capacity, record-zero replacement, and reset.

The model emits events and a record-zero replacement indication. It does not
allocate an OPZ voice, write operator-level registers, or manage physical chip
slots. The live engine still uses the provisional `CTX81ZDelayScheduler`
rather than this four-record lifecycle.

The OPZ driver's `SetLevel` now accepts an optional four-element
per-operator attenuation vector. Values are added independently to each
operator's existing total-level calculation, after the normal voice,
velocity, part-volume and EBS terms, with 7-bit saturation. This creates a
tested register-writing boundary for native Delay attenuation without
converting Delay level into MIDI velocity. It is deliberately an input
interface only: the live engine does not yet derive or pass the vector from
the firmware M78A3/M7873/M7943 state.

The live provisional path now has a separate `CTX81ZDelaySourceTracker`.
Successful Delay Note On registers a source-key generation token; Note Off
matches the oldest still-key-down token for that part and pitch. This identity
is independent of the physical `TSlot`, so when an older source voice has
been stolen, its Note Off cancels only its own pending scheduler group rather
than a newer same-pitch key. Sustained owners are marked separately and remain
available for pedal-up cleanup. If the bounded source ledger is full, the
new source note still plays but does not schedule a Delay echo; this prevents
an echo from existing without an owner identity. Note Off never guesses by
cancelling an arbitrary same-pitch event. Pedal-up removes all sustained
ledger entries for the part, including entries whose source slots were
already stolen. All Notes Off, All Sound Off and slot reset clear the
corresponding ownership state. The engine regression test exercises
two same-pitch keys with a one-voice allocator: the older source is stolen,
its Note Off must leave the newer key sounding, and only the newer key's echo
may subsequently start.

This tracker is an intermediate safeguard, not a substitute for the native
four-record lifecycle. Scheduler events still do not carry the full record /
echo identity, generated voices are not stopped through firmware's independent
stop countdown, and Delay level still does not flow through the exact
per-operator attenuation path. Per-chip allocation and the 32-voice / four-chip
mapping remain open.

Host tests validate software behavior only. No Pi build or physical
TX81Z/DX11 audio validation is claimed.


## F_A155 feedback-level handoff and runtime OP_ENABLE (2026-12-31)

A second instruction-level trace resolves the value passed to F_A155 for
ordinary notes versus generated Delay echoes:

- `RX_NOTE_ON` maps the incoming MIDI velocity through `D_VELOCITY_MAP`
  and stores the result in `M00F1`.
- `F_83C0` copies `M00F1` to `M00F0` immediately before calling `F_A155`.
- `F_EA0E` initializes each Delay record's offset `$04` (`Level`) using
  the source-note velocity mapping and the selected Delay Level parameter.
- When an echo is due, `F_EB28` copies that record's current offset `$04`
  into `M00F1` immediately before `NOTE_START`. The subsequent `F_83C0`
  therefore supplies that record's current feedback level to `F_A155`.
- After starting the echo, `F_EB28` advances the record's `$04` level
  through the firmware feedback recurrence and terminates the chain on the
  firmware carry / `$78` boundary.

Consequently, an echo's `feedbackLevel` input to
`CTX81ZDelayVoiceSnapshot::CalculateNoteSlot` must be the matching record's
current `Level`, not the original MIDI velocity, the raw velocity-map
index, or the source note. The original source note and generated echo
share the same note/voice context only where the record lifecycle says they
do; their feedback levels are not interchangeable.

### OP_ENABLE runtime-state implementation

`CTX81ZEngine` now owns one global four-bit `m_OperatorEnableMask`, matching
the firmware's four-byte `OP_ENABLE` array. It is transient editor state,
not a field in `CTX81ZVoice` or a VCED/VMEM record.

- Both engine constructors initialize the mask to `0x0F`.
- A successful VCED edit-buffer load and common-voice edit-buffer reload
  reset it to `0x0F`, matching the firmware voice-reload paths.
- ACED/ACED2 supplementary loads leave it unchanged.
- The TX voice editor exposes an On/Off control in each operator submenu.
  The setting is global, as in the firmware, rather than stored separately
  per performance part. Toggling it immediately refreshes the affected TL
  registers for sounding voices and is also applied when subsequent notes
  are allocated. The driver attenuation vector uses the firmware operator
  remap `{3,1,2,0}`.
- The separate seven-byte Yamaha VCED parameter-change message
  (F0 43 1n 12 5D dd F7) for address `$5D` is parsed independently
  from VCED bulk data. Its four-bit data value is decoded in firmware bit
  order and updates the engine mask. The subgroup selector is `0x12`;
  the System Parameter Change selector `0x20` is not interchangeable.
- `CalculateEchoNoteSlot` now bridges an `EchoStart` record event to
  `F_A155`, using the event's generated note and current feedback `Level`
  together with the snapshot's OP_ENABLE mask. It rejects `EchoStop` events.
- Coherent performance and chip-local Delay snapshots carry the current
  mask. The snapshot-based `CalculateNoteSlot` overload passes it into the
  F_A155 calculation; the explicit-mask overload remains available for
  independent reference tests.

Host regression tests cover mask editing, range validation, voice-load
reset, supplementary-group preservation, SysEx parsing, and propagation
through both performance-wide and chip-local snapshots.

This closes the runtime-state and snapshot plumbing only. The live engine
still does not execute the four-record echo lifecycle or route each record's
current `Level` through the complete F_A155/M7873 calculation to owned echo
voices. No physical DX11 comparison is claimed.

## Performance instrument selector gate (M784E)

The HI-bank call sites add an important routing precondition to the four-record
model. Both `F_EA0E` (record allocation) and `F_EA9B` (source Note Off)
compare the incoming instrument index in B with `M784E`; they do nothing
unless the values match and the Delay-active flag is set. The
`NOTE_START`/`NOTE_STOP` operations emitted by the record timer also use
`M784E` as their instrument argument. This is a performance instrument/part
index (0..7), not a physical OPZ channel or a flat 0..31 software slot.

`HI_CALL_0F` scans the eight `M00F6` instrument-allocation entries in part
order and stores the first two nonzero instrument indices in `M784E` and
`M784F`. The performance Delay snapshot derives these selectors from the
PCED `MaxNotes` allocation table, independently of which allocator channels
currently have notes sounding. A missing selector is `0xFF`.

The snapshot fields and first/second-instrument ordering are covered by
`tx81zdelayvoicesnapshot_test.cpp`. The live engine now supplies the
part-selected instrument voices separately from active channel voice images;
the record-bank event routing and OPZ writes are still not integrated.

## Firmware routing boundary: single-chip reference versus host expansion

The upstream `raybellis/TX81Z` firmware was traced directly at
`HI_CALL_0F`, `F_EA0E`, `F_EA9B`, `F_EAE6`, `F_EB28`,
`F_EBB1`, `NOTE_START`, and `NOTE_STOP`.

The reference firmware has one OPZ device and an eight-entry physical-slot
allocator. `F_EB28` places the generated note in `NOTE_NUMBER`, places
the record's current feedback level in `M00F1`, and calls
`NOTE_START` with instrument `M784E`. `F_EBB1` similarly calls
`NOTE_STOP` with `M784E`. The common note routines then select a free
local OPZ slot from the firmware's eight-slot allocation state and perform
the OPZ writes. The record index is only used to select the four-record
state; it is not passed as the OPZ slot.

This confirms the firmware-level instrument routing, but it does **not**
define a four-chip routing policy. There is no physical chip identifier in
these Delay calls: the original firmware targets its single OPZ. Mapping
the selected performance instrument to one of four host OPZ chips, and
choosing a local channel on that chip, is therefore a MiniTX81z host
extension. It cannot be inferred by treating `M784E` as a chip number,
the record index as a slot, or the four-record bank as four per-chip banks.

The safe integration boundary remains:
- preserve one performance-level four-record lifecycle and its
  `M784E` instrument identity;
- resolve each generated event through an explicit host routing/allocation
  policy that returns both physical chip and local slot;
- attach that routing result and an allocator generation to the generated
  voice before issuing operator writes;
- deliver delayed stop only to that exact generated-voice generation, and
  retain the event/ownership state when hardware key-off is not acknowledged.

Until a deterministic host routing policy is designed and covered by
multi-chip allocator tests, native record events must not be connected to
live voice allocation. This audit establishes the firmware boundary; it
does not claim that the host routing policy or multi-chip echo rendering is
implemented, and it does not constitute physical hardware validation.

## Shared-RAM transition audit: note-on and interrupt call order

A follow-up trace of the actual call sites in `hi.asm` at
`0e79f4c32c78cc1a2602a201be62350299cad5ad` does not establish a
mutually-exclusive Delay/phase-effect mode. The enable bits are distinct:
`M776B & $10` gates the Delay record allocation and timer path, while
`M776B & $02` gates the phase-effect refresh and modulation path. The
firmware does not clear one bit when setting the other in the inspected
paths.

The ordinary MIDI Note On path calls `F_EC77` before `F_EA0E` for each
allocated performance instrument. `F_EC77` can call `F_ED1E`, which writes
the phase-effect outputs into `M7753..M775A` and uses `M7751/M7752` as
intermediates. When the same Note On reaches the selected Delay instrument,
`F_EA0E` then writes the Delay record fields through the `M7751` record
base. The two routines therefore touch overlapping addresses in one
execution path; they are not separated by an obvious top-level mode switch
at this call site.

The interrupt paths are also independent. The CMI handler calls `F_EC17`
on every CMI interrupt; on one phase it can call `F_ECFE` and `F_A68F`
when `M776B & $02` is set. The timer-1 output-compare path separately
calls `F_EAE6` when `M776B & $01` is set, and `F_EAE6` then checks the
Delay enable bit `M776B & $10`. These gates do not, by themselves, prove
that the shared address ranges have disjoint lifetimes.

This is a stronger constraint than merely saying that two host classes must
not be backed by independent copies of the same firmware RAM. It is not yet
safe to assert that Delay and phase effects are mutually exclusive, nor to
assert that the overlapping bytes are simultaneously live and semantically
independent. The exact lifetime/alias behavior needs a complete trace of
the relevant interrupt interleavings, flag-setting/clearing paths, and
whether the phase-effect bytes are consumed before a Delay write can
overwrite them (and vice versa).

Implementation rule pending that trace: keep the models separate and do
not create a shared runtime owner by simply composing their current state
structures. Do not disable either feature or silently serialize them in the
host as a guessed workaround. Add an instruction-order reference test only
after the firmware lifetime semantics are established. This audit is based
on static call-site order; it is not a hardware timing or audio validation.

## Correction: effect-mode selection does establish mutual exclusion

The complete `HI_CALL_15` dispatch changes the conclusion above. Its first
operation is:

```asm
LDAA M776B
ANDA #$E9
STAA M776B
```

Mask `$E9` clears bits `$10` and `$02` (as well as the unrelated
`$04` and `$01` bits) before the dispatch selects the active performance
effect. The Delay branch sets `M776B | $10`; the phase-effect branch
initializes its state through `F_E963`, which sets `M776B | $02`.
Consequently, for this dispatch path, Delay and phase-effect enable bits
are not simultaneously retained: the selection clears both first, then
enables the chosen mode. The earlier concern that these two modes could
both remain enabled through ordinary effect selection was too strong and
is superseded by this finding.

The shared addresses are therefore a mode-dependent RAM overlay, not
evidence of simultaneous independent state. In Delay mode, `M7751..M7754`
are the four source-note fields and the associated structure-of-arrays
fields continue through `M7768`. In phase-effect mode, `F_ED1E` uses
`M7751/M7752` as scratch and writes its eight output bytes beginning at
`M7753`; `F_EC17` derives phase-effect refresh values using the
`M775D..M7764` active-entry flags. The same addresses consequently have
different meanings under the selected effect mode.

There are still lifecycle details to preserve. `HI_CALL_16` handles
shutdown/cleanup according to the currently selected enable bit: in Delay
mode it clears `M7751..M7754` and the active timer flag; in phase-effect
mode it clears `M7766`. `F_E963` clears the phase-effect flag/count
arrays before scanning eight instrument entries and setting the phase
effect enable bit only when qualifying entries are found. These are
separate cleanup/initialization paths, so a host mode transition must
complete the old mode's release/cleanup before treating the overlaid
bytes as initialized state for the new mode.

Revised implementation rule: model the shared address range as a single
mode-owned resource with an explicit effect-mode transition. Do not compose
independent Delay and phase-effect RAM images. On transition, quiesce the
old mode, complete its required note releases, run its corresponding
cleanup, then initialize the new mode's state. The exact host transition
must still be checked against the engine's live note ownership and
hardware key-off acknowledgement guarantees before implementation.

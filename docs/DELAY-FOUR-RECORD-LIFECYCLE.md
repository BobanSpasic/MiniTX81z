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

The firmware uses four records at `M7751`, each 0x18 bytes apart. The fields
used by the Delay lifecycle are:

| Offset | Meaning | Host field |
|---|---|---|
| 0x00 | Source MIDI note; zero means free | `SourceNote` / `Active` |
| 0x04 | Current feedback attenuation level | `Level` |
| 0x08 | Number of echoes already started; begins at one | `EchoCount` |
| 0x0C | Number of delayed notes already stopped; zero means no stop pending | `StopCount` |
| 0x10 | Echo countdown | `EchoCountdown` |
| 0x14 | Stop countdown | `StopCountdown` |

The host model also stores effect parameters, a monotonically assigned record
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

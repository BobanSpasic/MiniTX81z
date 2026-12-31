# Native DX11 Delay four-record lifecycle model

## Firmware basis

The state layout and transitions below are transcribed from the HI-bank
firmware at `raybellis/TX81Z`, commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`:

- `F_EA0E`: allocate a record, initialize its level, and start its echo timer.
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

This is a software state model, not a claim that the live engine is already
using it.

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

The host model also stores the effect parameters and source identity needed
for safe event routing. Those fields are metadata, not extra Yamaha RAM
fields.

## Transition rules

1. Allocation selects the first free record in index order. If all four are
   occupied, firmware replaces record zero; it does not evict the oldest
   record. The host emits `EventRecordZeroReplaced` with the displaced
   record identity so the engine adapter can perform the selected-instrument
   stop before reusing the record.
2. A new record starts with `EchoCount=1`, `StopCount=0`, and an echo
   countdown of `EF1T+1` ticks. The caller supplies the already-calculated
   initial level from `F_EA0E`; the host does not reinterpret it as MIDI
   velocity.
3. Each tick processes echo first. When its countdown reaches zero, the
   next note is calculated from the source note, current pitch parameter and
   `EchoCount`; an echo-start event is emitted. The echo count increments,
   then `D_EBA9` feedback recurrence advances the level. A carry or a value
   at/above 0x78 terminates further echoes by setting the level to zero.
4. Note Off matches the source note and exact host ownership tuple
   (part, instrument, voice, allocator-generation token). It starts the
   independent stop counter at one and its own `EF1T+1` countdown. It does
   not cancel every pending echo.
5. Each stop deadline calculates a note from `StopCount`, emits a stop
   event, and increments the stop count. The record is cleared only when
   `StopCount == EchoCount` and the feedback level is zero. If more echoes
   remain possible, stop processing continues at its independent interval.
6. If echo and stop deadlines coincide, the echo is processed first, matching
   the order in `F_EAE6`.

## Host implementation and validation

`src/tx81zdelayrecordbank.h` implements this lifecycle as a fixed-capacity,
allocation-free state machine. `tests/tx81zdelayrecordbank_test.cpp` covers
invalid-allocation atomicity, four-record capacity, record-zero replacement,
same-note owner isolation, stale generation tokens, independent echo/stop
deadlines, and reset.

The model emits events only. It does not allocate an OPZ voice, write
operator-level registers, or manage physical chip slots. The live engine still
uses the provisional `CTX81ZDelayScheduler` until a separate adapter safely
connects these events to the 32-voice allocator and the per-chip operator
attenuation path. In particular, the allocator must supply a generation token
that changes whenever a slot is reused; a slot index or `TSlot::Age` read
after release is not sufficient.

Host CI invokes `tests/run_tx81zdelayrecordbank_tests.sh`. No Pi build or
physical TX81Z/DX11 audio validation is claimed.

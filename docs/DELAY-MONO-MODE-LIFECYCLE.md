# Native DX11 Delay: mono-mode lifecycle audit

## Firmware evidence

Source: `raybellis/TX81Z/hi.asm`, commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`.

The ordinary MIDI receive paths invoke the Delay record handlers as part
of the instrument note lifecycle:

- `RX_NOTE_ON` iterates the instrument bits in `M00DA`. For each selected
  instrument it calls `F_EC77`, then `F_EA0E`, then proceeds to the
  ordinary `NOTE_START` path.
- `_DO_NOTE_OFF` iterates the same selected instrument bits and calls
  `F_EA9B` before `F_ECDD` and the ordinary `NOTE_STOP` path.
- `F_EA0E` and `F_EA9B` gate on the selected instrument matching
  `M784E` and the Delay enable flag. Neither handler checks a mono-mode
  flag.
- Generated echoes use a distinct route: `F_EB28` calculates the echo,
  sets the record's feedback level in `M00F1`, selects the firmware
  instrument code (`0x0C`, `0x14`, `0x24`, or `0x44`), and calls
  `NOTE_START` directly. `F_EBB1` similarly calls `NOTE_STOP` directly.
  These generated notes do not re-enter the MIDI receive / mono key-stack
  path.

This establishes that the firmware's four-record Delay lifecycle is not
simply a polyphonic MIDI retrigger queue. Source-key bookkeeping and
generated-note allocation are distinct paths.

## Host implementation gap

In `CTX81ZEngine::NoteOnUnlocked`, the `monoMode` branch appends a
`TMonoNote`, calls `StartMonoNoteUnlocked`, and returns before the
Delay source tracker is registered and before the provisional Delay event
is scheduled. In `NoteOffUnlocked`, the mono-mode branch likewise handles
the mono note stack and returns before Delay source ownership is consumed.

Consequently, a performance using the native Delay effect with mono voice
assignment currently receives no host-side Delay record/source lifecycle.
This differs from the firmware call graph above.

There is a second constraint on the eventual fix: `ProcessPerformanceDelayUnlocked`
currently calls `NoteOnUnlocked` for generated echoes. If that call follows
the ordinary mono branch, an echo would be inserted into `MonoNotes` as
though it were a new physical key. Firmware `F_EB28` does not do that.

## Required implementation boundary

A correct implementation needs three separate identities/lifetimes:

1. **Physical source key** — one entry in the mono key stack, with its own
   generation token; Note Off and sustain must find the matching physical
   key even if the currently sounding mono voice has moved to another key.
2. **Firmware Delay record** — one of four records, retaining the source
   identity, independent echo/stop counters, feedback level and deadlines.
3. **Generated echo voice** — allocated and stopped through a direct
   generated-note path that does not append/remove entries in the physical
   mono key stack. It must retain record index/identity and firmware
   instrument code so stop events cannot release a replacement voice.

Do not solve this by merely bypassing mono mode for all notes, by adding
generated echoes to `MonoNotes`, or by treating the record's feedback
level as MIDI velocity. The generated-note path must still respect the
shared 32-voice/four-chip allocator and the correct per-operator Delay
attenuation calculation.

## Status

This is a source audit and integration requirement, not an implementation.
No live mono-mode Delay behavior is claimed. Host tests and software
correctness work remain the validation target; physical hardware testing is
separate.


## Generated-note instrument code is an OPZ slot selector

The four constants selected by `F_EB28` / `F_EBB1` are written to
`M0058` before calling `NOTE_START` / `NOTE_STOP`:

| Echo index | M0058 value |
|---:|---:|
| 1 | `0x0C` |
| 2 | `0x14` |
| 3 | `0x24` |
| 4 and later | `0x44` |

These are not performance-part numbers and are not MIDI velocity or voice
numbers. `NOTE_START` combines `M0058` with its note-on flag (`0x02`)
when writing the per-channel bookkeeping word at `M7CE3`. `NOTE_STOP`
uses the same selector bits to find the corresponding active note entry;
its matching test XORs `M0058` with the stored flags and masks with
`0x7C`. `F_E821`, called when the oldest record is evicted, also uses
`M0058 & 0x78` to select exactly the generated-note class whose voices
must be stopped.

The host representation should therefore retain the firmware selector as
an explicit generated-voice attribute. Converting it to an ordinary
performance part or using only `RecordIndex` is insufficient: record index
identifies the feedback record, while `M0058` selects the OPZ note class
that the firmware start/stop routines operate on.

The source call path supplies `M784E` as the performance instrument to
`NOTE_START` / `NOTE_STOP`, while `M0058` independently identifies the
generated echo class. A faithful host event must carry both dimensions.


## Host ownership primitive added

The host-side helper `src/tx81zdelaygeneratednotes.h` now models the
ownership token needed by the direct generated-note path. A token carries:

- the four-record index and a monotonically changing record-generation
  value, so reusing a record cannot inherit old generated voices;
- the performance-instrument selector supplied to the firmware note path;
- the exact `M0058` selector (`0x0C`, `0x14`, `0x24`, or `0x44`);
- the pitch and a unique allocator voice-generation value.

The helper has bounded capacity matching the shared 32-voice allocator.
It supports exact-token stop and record-incarnation eviction. Live stop
handling uses a prepare/commit sequence: look up the exact token, perform
the OPZ key-off, then retire ownership only after the driver acknowledges
the write. Record eviction similarly snapshots all owned tokens and commits
only after the complete stop set has been validated. A stale stop or
eviction for an older record generation cannot release a replacement voice.
The helper deliberately does not allocate voices, send OPZ writes, calculate
feedback, or alter the mono key stack; those responsibilities remain with
the engine integration.

Host tests cover the independent identity dimensions, repeated pitches,
record-index reuse, stale stop protection, selector validation, capacity,
and reset behavior. The runner is included in the host-test workflow.


The ownership primitive now also matches an individual firmware stop event
to its original echo occurrence. Each token includes the echo ordinal, and
the helper validates the firmware progression:
`1 -> 0x0C`, `2 -> 0x14`, `3 -> 0x24`, and `4+` to `0x44`.
`StopEcho` requires the record incarnation, performance instrument,
selector, echo ordinal, and pitch, then returns the allocator voice-generation
token that must be keyed off. This is deliberately stricter than stopping by
pitch or selector alone: multiple generated echoes can share a pitch and
selector class, and a stale stop must not release a later allocation.

This remains a tested ownership primitive, not yet a live engine event route.


## Stop-event ownership is now prepare/commit

A further correctness issue was identified at the hardware boundary: removing an
ownership token before the OPZ driver has acknowledged the corresponding key-off
would lose the only record of a still-sounding generated voice if the write
fails. The helper now separates lookup from commit:

- `FindEchoToStop` resolves the exact record/instrument/selector/echo/pitch
  occurrence but leaves it active.
- The engine can issue the key-off using the returned allocator generation.
- `CompleteStop` retires that token only after the write is acknowledged.
- `FindRecordVoices` snapshots all tokens for record eviction without
  mutating ownership.
- `CompleteRecordStop` validates the entire token set before retiring any
  entry, preventing partial commit if a token became stale.

The old convenience `StopRecordOwned` remains for isolated state tests;
live engine code must use the prepare/commit methods around acknowledged
hardware writes. Host regression tests now cover non-mutating lookup,
wrong-selector rejection, stale tokens, undersized buffers, and atomic
record-stop commit.

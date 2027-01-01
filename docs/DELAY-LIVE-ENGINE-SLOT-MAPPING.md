# DX11 Delay refresh: live engine slot mapping audit

## Scope

This audit compares the live CTX81ZEngine allocator with the firmware-derived
eight-slot Delay model. It defines the safe snapshot boundary without changing
the established 32-note shared software voice pool.

## Facts established from the host implementation

- CTX81ZEngine has four chips with eight channels each. A global software
  slot maps exactly to chip = slot / 8 and local OPZ channel = slot % 8.
- The Note On allocator searches the global active channel pool for the first
  free channel, otherwise it steals according to the engine's existing
  per-part MaxNotes cap and global voice age policy. It does not reserve
  static contiguous channel ranges per part.
- Each active TSlot stores its actual owning performance Part, selected
  VoiceNumber, note, velocity and age.
- Firmware HI_CALL_0F creates a static eight-slot M793B owner map by
  repeating each PCED part index MaxNotes times. This describes the original
  one-chip firmware allocation, not the host's multi-chip shared pool.
- M7873 is a per-physical-chip 32-byte dynamic operator table; M006D and
  M7767 scheduler state and the transactional OPZ write acknowledgement
  must also be owned per chip.

## Correct live mapping

For live refresh, do not rebuild M793B from PCED MaxNotes. For each chip,
construct an eight-entry runtime owner map from the current engine slots:

- Active local channel: use TSlot.Part as the owner.
- Inactive local channel: use -1 (encoded as firmware M793B 0xFF).
- Resolve the owner's voice and current controller/effect inputs from the
  same coherent engine state while holding the engine's serialization lock.
- Keep the chip index explicit; never pass the flat 0..31 engine slot to a
  helper expecting a local 0..7 OPZ slot.

The existing CTX81ZDelayVoiceSnapshot::BuildPerformance accepts an optional
explicit runtime slot-owner array. When supplied, it uses those owners for
M793B, voice-derived arrays, and M7846/M7850/M7851 LFO routing. Without that
argument it retains the original firmware PCED MaxNotes mapping behavior.

The builder now also accepts an optional eight-entry per-slot voice pointer
array. This is important because voice-derived tables belong to the actual
voice image assigned to a physical channel, not merely to its performance
part. The live engine stores the selected absolute VoiceNumber in each TSlot
when the note starts. The number fits the existing uint8_t field because the
engine supports 160 voice-bank entries.

The source audit establishes the current lifetime rules:

- Note On and StartMonoNote store the selected VoiceNumber in TSlot.
- ProgramChangeChannel, ProgramChangeVoiceTarget, ProgramChangeIndividualChannel
  and SetPart release affected part notes when the selected voice changes.
- SetVoiceOperatorParameter, SetVoiceGlobalParameter and StoreEditBufferVoice
  end notes using the replaced voice entry.
- LoadVoiceBank clears the allocator slots before replacing a bank.
- SetVoiceNameForPart is explicitly name-only and does not change synthesis
  parameters or interrupt sounding notes.

Consequently, a live snapshot can safely resolve each active slot's recorded
VoiceNumber from the voice bank while holding the engine lock. It must not
infer a slot's voice from the part's current PCED target. The pure snapshot
builder now supports this per-slot voice input and tests distinct voice images
for two slots owned by the same part. The original per-part voice input remains
the default for static firmware-derived callers.

## Controller and effect-state audit

The engine already retains live controller state per performance part in
TPartState: ModWheel, Breath, Foot, Aftertouch, Volume, Expression, PitchBend,
and sustain/portamento state. ControllerChannel maps incoming channel
controllers to those fields; SetController provides a direct part-indexed
entry point. Controller updates and the state used by Note On are serialized
by the engine lock.

This is not yet a valid substitute for the firmware F_A68F inputs. In
particular, UpdateGlobalLFOControllerDepthsUnlocked currently selects the
first two active PCED parts as shared LFO owners and invokes SetController on
local channel zero for each configured chip. That implementation has not
been proven equivalent to firmware M7D23/M7D2B, M7913, M7753, or the
effect/controller history consumed by F_A68F. Do not feed these host fields
directly into the dynamic-table calculator until each firmware input has a
documented host-side source and the chip/channel scope is established.

The upstream RAM map resolves the three `F_A68F` inputs as `INST_BREATH`,
`INST_FOOT`, and `INST_VOLUME` (eight entries each). Breath and Foot MIDI
inputs are stored as `value << 1`; CC7 Volume uses `254 - 2*value`; PCED
Volume uses the separate `MUL_660` curve. The corresponding conversion
helpers and exhaustive tests are now in `tx81zperformanceeffects.h`. The
engine still needs explicit ownership state to tell whether `INST_VOLUME`
currently reflects the PCED default or a later CC7 override. No guessed
source selection is permitted.
The engine's selected performance effect is represented by the current
performance EFSEL and the loaded EFG memory bank. The current live Delay path
still schedules provisional velocity-scaled retriggers; it does not execute
the firmware M7873 refresh coordinator. Keep those paths separate.

## Remaining integration requirements
- Define the lifetime of channels after ordinary key-off. TSlot may be
  cleared while the OPZ amplitude envelope is still releasing; a live owner
  map must not equate software allocator inactivity with immediate physical
  silence without verifying the hardware write/release lifecycle.
- Capture controller-derived values and effect flags/state coherently with
  the slot-owner map and per-slot voice images. F_A68F uses runtime controller
  history and effect state not derivable from VCED/PCED alone.
- Create one scheduler, persistent M7873 table and transactional coordinator
  per active chip. Serialize each chip's CMI/Note On events and write
  acknowledgements against that chip's state.
- Preserve the transactional contract: prepare a half, apply every OPZ write,
  and only then acknowledge/commit the M7873 table and half phase.
- Only after these inputs and per-chip lifetimes are explicit should the
  coordinator be wired into live Note On and CMI paths.

## Current integration status

No live Note On/CMI wiring has been added. Runtime-owner and per-slot voice
inputs are pure snapshot-builder options and do no I/O. The engine does not
yet expose a coherent per-chip snapshot method, because the physical-channel
release lifetime and controller/effect snapshot boundary still need to be
established. The shared 32-note allocator remains unchanged.

Host implementation and tests: src/tx81zengine.h, src/tx81zengine.cpp,
src/tx81zdelayvoicesnapshot.h, tests/tx81zdelayvoicesnapshot_test.cpp,
and tests/tx81zengine_test.cpp.

## M784E/M784F are allocation selectors, not sounding-voice selectors

The four-record firmware entry points add a stricter requirement to the live
snapshot boundary. `F_EA0E` and `F_EA9B` compare the calling physical slot
with `M784E`; `HI_CALL_0F` derives `M784E`/`M784F` from the first two
allocated physical slots. They do not derive these selectors from whichever
notes happen to be sounding at the instant of the call.

The snapshot builder now exports `M784E` and `M784F` from the supplied
eight-entry slot-owner map. This is correct only when that map represents
the chip's stable firmware instrument allocation. The current
`BuildChipDelayVoiceSnapshot` helper instead builds its map from active
`TSlot` voices. That active-note map is useful for voice-derived parameter
snapshots, but it is not yet proven to be the stable allocation map required
by `M784E`/`M784F`:

- it can become empty while firmware instrument slots remain allocated;
- it can change when a source note is released or stolen;
- software `TSlot.Active` becomes false while the physical OPZ amplitude
  envelope may still be releasing.

Therefore do not route `F_EA0E`/`F_EA9B` using the `M784E` value from
`BuildChipDelayVoiceSnapshot` until the engine exposes a stable per-chip
instrument allocation map and the post-key-off physical-slot lifetime is
defined. The new selector fields and tests establish the firmware data shape;
they do not close this allocator-lifetime question.

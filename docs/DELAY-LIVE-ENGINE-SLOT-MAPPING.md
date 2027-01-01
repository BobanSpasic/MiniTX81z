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
inputs are pure snapshot-builder options and do no I/O. The engine now exposes
`BuildChipDelayVoiceSnapshot(chipNumber, ...)`, which captures the current
runtime owner map and actual per-slot voice images for one physical chip under
the engine lock. This resolves snapshot construction for currently allocated
slots; it does not resolve the physical-channel release lifetime after
allocator key-off or the controller/effect snapshot boundary. The shared
32-note allocator remains unchanged.

Host implementation and tests: src/tx81zengine.h, src/tx81zengine.cpp,
src/tx81zdelayvoicesnapshot.h, tests/tx81zdelayvoicesnapshot_test.cpp,
and tests/tx81zengine_test.cpp.

## M784E/M784F identify performance instruments

The four-record firmware entry points compare the calling instrument index
with `M784E`. `HI_CALL_0F` scans `M00F6` by performance-part index and
stores the first two entries with nonzero instrument allocation in
`M784E` and `M784F`. These selectors are not physical channel numbers and
do not depend on whichever notes happen to be sounding.

The snapshot builder derives `M784E` and `M784F` from the PCED instrument
`MaxNotes` values, while it continues to use the eight-entry runtime
slot-owner map for per-channel voice-derived parameter tables. These are
separate mappings. The LFO selector `M7846` also encodes the source
instrument index; its source voice is resolved from the corresponding
performance instrument, not from a sounding allocator channel.

The engine snapshot now supplies the selected voice image for each allocated
performance instrument separately from its active-channel voice images.
This corrects the selector and LFO source identity boundary. Remaining
allocator-lifetime work concerns the runtime per-channel tables and their
refresh after key-off/steal; it must not be confused with
`M784E`/`M784F`.

## Live source instrument follows M784E

The engine no longer assumes that performance part zero is always the Delay
source. `GetDelayInstrumentUnlocked()` resolves the first part with a
nonzero PCED `MaxNotes` allocation, matching the performance-mode
`M00F6` scan that produces `M784E`. Chord expansion, provisional Delay
source registration, pending echo scheduling, generated echo Note On,
Note Off, sustain release, and All Notes Off now use that selected
instrument. This also applies when part zero is disabled and another part
becomes the first allocated instrument.

When `SetPart` changes the first allocated instrument, the engine resets
the provisional Delay scheduler and source-generation ledger. Pending
events from the old `M784E` cannot be redirected to the newly selected
part. Host engine tests cover a nonzero first instrument, source/echo
release on that part, and selector changes while an echo is pending.

This corrects the instrument-selection boundary only. The current live
scheduler still uses its provisional velocity approximation; the native
four-record feedback and F_A155/M7873 operator-level path is not yet
integrated.


## Effect-selection transition boundary in the current engine

The live engine lock gives a coherent serialization boundary, but the current
performance mutation APIs do not all provide the firmware-equivalent effect
mode transition. The distinction matters because firmware's HI_CALL_15 clears
both Delay-enable ($10) and phase-effect-enable ($02) before selecting one
mode, and HI_CALL_16 performs mode-specific cleanup.

The current host paths behave as follows:

- `SetGlobals()` commits a replacement PCED globals structure while holding
  `m_Lock`. It calls `ClearSlotsUnlocked()` only when `AssignMode` changes.
  A change to `EffectSelect` therefore leaves currently allocated notes and
  their hardware key-down state intact. This is not yet a safe place to switch
  the shared Delay/phase RAM owner.
- `SetPerformance()` and `LoadPerformanceEdit()` call
  `ClearSlotsUnlocked()` before replacing the current performance. That
  routine requires every active hardware key-off to succeed before resetting
  scheduler/source ownership and transient performance-effect timing. These
  are safe note-quiescence boundaries for whole-performance replacement, but
  they do not currently perform an explicit Delay-versus-phase RAM cleanup
  and initialization sequence.
- `LoadEffectGroup()` and `SetEffectParameter()` update effect-memory data
  under the engine lock. They do not change `EffectSelect`, release voices,
  or establish a mode transition.
- `SetPart()` can change the first active performance part (the host's
  Delay-source instrument resolution) and resets provisional Delay source and
  scheduler state when that resolved instrument changes. It does not change
  the global effect selector or implement the firmware's mode-specific
  cleanup.

Consequently, there is a concrete missing transition path: changing
`EffectSelect` through `SetGlobals()` can switch the selected effect while
old notes are still allocated. The current provisional Delay scheduler and
source tracker are not a firmware shared-RAM mode owner, and the independent
phase-effect model must not be assumed to coexist safely with them.

Do not wire native Delay/phase state into `SetGlobals()` by simply resetting
both models. A correct implementation must first determine the required
firmware semantics for a live effect-selector change, then serialize the
transition under `m_Lock`: prevent new notes from entering the old mode,
complete all required hardware key-offs with retry-safe ownership, run the
old mode's cleanup, initialize the new mode, and only then publish the new
selector/mode state. If a hardware key-off fails, the old mode and its
ownership must remain recoverable and the selector change must not be
partially committed.

This audit establishes the host-side gap; it does not claim that firmware
itself waits for all hardware key-offs on every UI selector change. That
behavior still needs to be traced from the actual UI/editor call path before
choosing whether the host transition should release all voices or preserve
some active-note behavior.

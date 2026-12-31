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

The existing CTX81ZDelayVoiceSnapshot::BuildPerformance now accepts an
optional explicit runtime slot-owner array. When supplied, it uses those
owners for M793B, voice-derived arrays, and the M7846/M7850/M7851 LFO routing
derivation. Without that argument it retains the original firmware PCED
MaxNotes mapping behavior. This preserves existing tests and static
firmware-derived use cases while adding a deterministic live snapshot path.

## Remaining integration requirements

- The current snapshot builder accepts one voice pointer per performance
  part. The engine's TSlot also stores VoiceNumber, so a live implementation
  must decide how to represent simultaneous active notes from the same part
  if that part's program changes while earlier notes are still sounding.
  Do not silently substitute the current part voice for an older active
  slot's latched voice.
- Capture controller-derived values and effect flags/state coherently with
  the slot-owner map. F_A68F uses runtime controller history and effect
  state not derivable from VCED/PCED alone.
- Create one scheduler, persistent M7873 table and transactional coordinator
  per active chip. Serialize each chip's CMI/Note On events and write
  acknowledgements against that chip's state.
- Preserve the transactional contract: prepare a half, apply every OPZ write,
  and only then acknowledge/commit the M7873 table and half phase.
- Only after these inputs and per-chip lifetimes are explicit should the
  coordinator be wired into live Note On and CMI paths.

## Current integration status

No live Note On/CMI wiring has been added. The new runtime-owner snapshot
entry point is a pure host-side adapter and does no I/O. The shared 32-note
allocator remains unchanged; this is deliberate and avoids breaking the
existing shared-pool behavior while the refresh integration is developed.

Host implementation and tests: src/tx81zengine.h, src/tx81zengine.cpp,
src/tx81zdelayvoicesnapshot.h, tests/tx81zdelayvoicesnapshot_test.cpp,
and tests/tx81zengine_test.cpp.

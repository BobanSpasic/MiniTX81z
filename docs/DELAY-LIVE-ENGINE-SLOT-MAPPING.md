# DX11 Delay refresh: live engine slot mapping audit

## Scope

This audit compares the live CTX81ZEngine allocator with the firmware-derived
eight-slot Delay model. It deliberately does not connect the refresh coordinator
to Note On yet: the current allocator and firmware ownership model are not
equivalent in all supported configurations.

## Facts established from the host implementation

- CTX81ZEngine::ChipCount is four and ChannelsPerChip is eight. The
  single-sink constructor activates one chip; the multi-sink constructor
  activates all four.
- m_Slots is a 32-entry global array. The register path selects the driver
  with slot / ChannelsPerChip and the local channel with
  slot % ChannelsPerChip. This establishes a physical address decomposition:
  global engine slot = chip index * 8 + local OPZ channel.
- The Note On allocator searches the entire active global slot range for the
  first inactive slot, otherwise steals the globally oldest active slot. It
  does not select a slot from a part-specific reserved range.
- Each active TSlot stores its owning performance Part, note, velocity,
  voice number and age. That runtime owner is authoritative for the sound
  currently occupying the software slot.
- Firmware HI_CALL_0F constructs M793B by repeating each performance part
  index MaxNotes times, in part order. The resulting owner map is a static
  per-chip eight-slot allocation. Unallocated positions are represented by
  0xFF.
- CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap models that eight-entry
  firmware map and rejects allocations whose total exceeds eight. In
  contrast, the host performance model accepts a total MaxNotes budget up to
  32, matching the four-chip software pool.
- The M7873 dynamic table has 32 entries because it is four operators by eight
  local channels. Its indexing and the F_A68F refresh halves are local to an
  eight-channel OPZ device, not a flat 32-channel engine pool.

## Consequences

1. The arithmetic mapping from a global engine slot to a physical device and
   local channel is exact: chip = slot / 8, localSlot = slot % 8.
2. That arithmetic alone does not prove the firmware part owner for the
   local slot. The live allocator can place a note belonging to any part into
   the first free global channel, while firmware M793B assigns local channels
   to parts according to the static MaxNotes ranges.
3. Therefore, feeding TSlot.Part into a snapshot built from the static PCED
   owner map can produce a contradictory snapshot. Conversely, using
   M793B[localSlot] as the live note's part can program the wrong voice when
   the global allocator has placed another part in that channel.
4. A single refresh coordinator/state instance cannot represent all four
   chips. The M006D/M7767 scheduler, persistent M7873 table, and pending
   OPZ-write transaction must be scoped to the physical chip whose registers
   they update. Each chip has its own eight local channels and 32-byte
   operator table.

## Required integration work before Note On wiring

- Decide and enforce the relationship between each part's PCED MaxNotes
  allocation and the engine's channel allocator. The safe firmware-compatible
  approach is to reserve each chip's local channel ranges according to the
  eight-slot firmware map, then allocate/steal only within the owning part's
  reserved range. The current global first-free/global-oldest policy must not
  silently remain in place if firmware-compatible part ownership is required.
- Define how a performance whose total MaxNotes exceeds eight is distributed
  across multiple chips. The current PCED budget check permits up to 32, but
  the firmware-derived slot map helper describes only one eight-channel
  device. The distribution policy must be explicit and tested.
- Own one scheduler, persistent M7873 table and transactional coordinator per
  active chip. A chip's CMI/Note On events and OPZ write acknowledgements must
  be serialized against that chip's state.
- Build each chip's F_A68F input snapshot from the same reserved local-channel
  ownership map and the current runtime controller/effect state. Do not
  synthesize missing controller history or assume initial M006D/M7767/M7873
  values.
- Only after those rules exist should the coordinator be called from the live
  Note On and CMI paths.

## Current integration status

No live Note On/CMI wiring has been added. The current host refresh scheduler,
persistent table state and coordinator remain standalone, tested models. This
is intentional: wiring them to the present global allocator would make the
firmware slot/part association ambiguous.

Host source locations audited: src/tx81zengine.h, src/tx81zengine.cpp,
src/tx81zfirmwareopzkey.h, src/tx81zperformance.h, and
src/tx81zdelayvoicesnapshot.h.

Host test coverage for the eight-slot static firmware allocation is in
tests/tx81zfirmwareopzkey_test.cpp. The live allocator's 32-slot behavior
is exercised by the engine host tests.

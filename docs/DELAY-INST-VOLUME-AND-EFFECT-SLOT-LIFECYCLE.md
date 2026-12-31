# DX11 Delay input ownership and effect-slot lifecycle

## Scope and source

This audit follows the HI-bank firmware at
`raybellis/TX81Z/hi.asm`, commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`. It narrows the host-side
snapshot contract. It does not claim live audio integration or hardware
validation.

## INST_VOLUME is a last-writer value, not a static PCED field

The firmware has three distinct operations that write the eight-byte
`INST_VOLUME` array:

1. `CALC_INST_VOLUME` converts the current PCED part volume
   (`PFM_EDIT_BUF[part * 12 + 8]`) with `MUL_660` followed by
   `COMA`. This is the PCED default mapping
   `~((volume * 660) >> 8)`.
2. `RX_CC_VOLUME` converts incoming CC7 with `ASLA; COMA; DECA`,
   producing `254 - 2 * CC7`, and writes the selected part through
   `F_D012(INST_VOLUME)`.
3. `F_C7FF` establishes a mode-dependent baseline. If
   `M7772 & 0x04` is clear, it clears all eight values to zero. If the bit
   is set, it recalculates all eight from the current PCED values.

The important call paths are:

- `HI_CALL_0F` reaches `F_C7FF` during performance/slot setup.
- The initialization/reset path around line 9500 resets the controller
  arrays and calls `F_C7FF`.
- The performance editor's volume-field path (`C_C135`) calls
  `CALC_INST_VOLUME` for the edited part and then refreshes the Delay
  effect state with `F_EC17`.
- The instrument setup helper `F_C832` initializes the modulation,
  breath, foot and related per-instrument controller values, then calls
  `CALC_INST_VOLUME` for that instrument.
- A later CC7 message overwrites only its addressed part's current
  `INST_VOLUME` value. No separate firmware “CC7 owns this value” flag
  was identified in this path.

Therefore the correct host representation is the effective eight-byte
firmware array, or enough explicitly tracked events to reproduce its
last-writer lifecycle. Choosing between raw `TPart::Volume` and
`m_PartState[].Volume` at snapshot time using a newly invented boolean
would be unsafe unless every reset, performance load, instrument setup,
PCED edit and CC7 event is wired to that boolean in firmware order.

**Integration decision:** do not add a speculative ownership boolean.
The next engine-side task is to expose a per-part effective firmware
volume byte and update it at the same host events that correspond to the
firmware writers. Until that event audit is complete, the Delay snapshot
must accept an explicit caller-supplied effective-volume array.

## M775D and M7753 are physical-slot arrays

The firmware has eight physical OPZ instrument slots. These are not the
same as the eight performance parts, and neither is the same as the
engine's 32 software voice allocator slots.

### M775D: active Delay participation per physical slot

`F_E963` clears the four two-byte regions beginning at `M775D`,
`M775F`, `M7761`, and `M7763`, then scans physical slots 0..7.
For each slot it:

- reads `M7933[slot]` (output-assignment flags);
- skips zero values and values with bit 0 set;
- reads `M793B[slot]` (owner selector) and skips sign-bit-set/unassigned
  slots;
- stores `(M7933[slot] & 0xFE) | 1` in `M775D[slot]`;
- sets the Delay-active bit in `M776B` if at least one slot qualifies.

Thus M775D is an eight-entry **physical-slot** mask. Bit 0 marks the slot
active; the remaining retained bits carry the output-assignment selection.
The name `BuildPartFlags` in the host helper is historical; its input and
output arrays are slot-indexed.

### M7753: slot-written modulation contribution with owner-indexed consumption

`F_EC17` periodically examines `M775D[slot]` and the matching
`INST_VOLUME[slot]` value when finding the maximum active-slot volume.
The same routine derives `M775B` and `M775C` from that maximum, the
`D_A82B` and `D_EF41` tables, and the effect parameters. It indexes
`INST_VOLUME` with the same loop index as `M775D`; this code does not first
translate that index through `M793B`. The relationship between this direct
index and the expanded multi-slot owner map therefore remains an explicit
firmware behavior to preserve, not a host-side assumption.

`F_ED1E` then scans indices 0..7 in parallel across `M775D` and
`M7933`. For an active index it reads bit 1 from `M7933[index]` and writes
either `M7751` or `M7752` to `M7753[index]`; inactive entries are cleared.
The selected scratch value depends on `EF2S` swap state. This writer is
therefore indexed by the same eight-entry slot scan as `M775D`.

There is an important asymmetry at the consumer: `F_A68F` reads
`M793B[slot]` into `M0093`, then indexes `M7753` with `M0093` (the owner
part selector), not with the original slot index. The firmware thus writes
this eight-byte table in the `F_ED1E` slot scan but consumes it through the
slot's owner selector in `F_A68F`. Do not simplify this into a consistently
slot-indexed or consistently part-indexed host array without preserving
and testing this exact writer/reader relationship.

The event sources are distinct:

- `F_EC77` handles the note/velocity-driven path when Delay is enabled and
  `EF2D` is nonzero. It uses the note number or note velocity according
  to `EF2D`, applies the rate-dependent centering, and calls `F_ED1E`.
- `F_ECFE` handles the alternate `M7836` path when `EF2D` is zero,
  then also calls `F_ED1E`.
- `F_ECDD` decrements the shared modulation-event counter for the matching
  active Delay note lifecycle.

The host `CTX81ZDelayEffectState` already models the `F_ED1E` writer
calculation and has an eight-entry `PartFlags` input. The field's current
name is misleading; its semantics are explicitly documented in the source
comment as M775D indexed by the eight-entry slot scan. Its `M7753` output
is written in that same scan order. A separate consumer adapter must apply
the `F_A68F` owner-selector lookup when reading the table.

## Consequences for the live snapshot

1. Build M775D from the same coherent `M7933`/`M793B` slot snapshot used
   by the voice-derived tables.
2. Resolve each slot's owner through `M793B` only when reading
   part-indexed state such as PCED/controller values.
3. Supply the effective eight-byte `INST_VOLUME` image exactly as firmware
   indexes it. `F_EC17` reads `INST_VOLUME[i]` directly beside `M775D[i]`;
   it does not resolve `i` through `M793B`. Do not expand part values through
   the slot-owner map unless an independent trace proves that mapping is
   required for this specific routine.
4. Preserve the asymmetry in `M7753`: `F_ED1E` writes by the eight-entry
   slot scan, while `F_A68F` reads by `M793B[slot]` owner selector. Model
   both operations explicitly; do not silently relabel the array as only
   slot-indexed or only part-indexed.
5. Preserve the distinction between firmware's eight physical slots and
   MiniTX81z's shared 32-channel allocator. Each chip needs its own
   eight-slot firmware state and serialized update lifecycle.

## Remaining integration work

- Trace and implement the engine event lifecycle for effective
  `INST_VOLUME`: performance setup/load, instrument setup, PCED volume
  edit, CC7, and any controller reset path.
- Add transition tests that exercise those events in firmware order before
  exposing the effective array to the Delay snapshot.
- Verify the exact `M7933`/`M793B` snapshot source and per-chip lifetime.
- Wire the already-tested `M775D`/`M7753` state only after the above
  inputs are coherent; do not substitute the engine's global allocator
  indices or performance-part indices.

No Pi build or physical audio comparison was performed as part of this
source-level audit.

## Host engine lifecycle audit

The current engine source was checked in `src/tx81zengine.cpp`:

- Both constructors initialize `m_PartState[].Volume` to raw MIDI 127.
  This is a host controller default, not the firmware's scaled
  `INST_VOLUME` byte.
- `ControllerChannel` stores CC7 directly in
  `m_PartState[p].Volume` and immediately recomputes active operator
  levels. It does not retain whether CC7 has ever overridden the PCED
  volume-derived firmware value.
- `SetController` has no CC7 case; it updates Mod Wheel, Breath, Foot,
  Expression and other listed controls, but not Volume.
- `SetPerformance` and `LoadPerformanceEdit` replace the performance and
  clear active slots, but do not reset or recalculate
  `m_PartState[].Volume`.
- `SetPart` updates the PCED part. It terminates notes when the selected
  voice changes, but it does not detect a PCED Volume change and does not
  update a firmware-equivalent effective Delay volume.
- The engine's ordinary output-level path combines PCED volume, raw CC7
  volume and Expression as a host gain. That combined gain is not the
  firmware `INST_VOLUME` byte and cannot be reused as such.

This confirms that the host currently lacks the firmware-equivalent
last-writer state. It also shows that a simple `CC7Received` flag would
not be sufficient: performance replacement, PCED volume edits, setup
initialization and controller routing need defined reset semantics, and
the firmware's `F_C7FF` mode gate must be represented or deliberately
reconciled with the host's performance-edit model.

**A pure firmware-writer state model is now implemented.**
`CTX81ZInstrumentVolumeState` in `src/tx81zperformanceeffects.h` owns an
eight-byte effective image and exposes three explicit operations:
`ApplyF_C7FF` (whole-array zero or PCED baseline),
`ApplyPerformanceVolume` (one-entry `CALC_INST_VOLUME` write), and
`ApplyMidiCC7` (one-entry live CC7 override). Reads and whole-image copies
are bounds-checked. Operations stage converted values before committing,
so invalid inputs leave the existing image unchanged. Host tests cover the
writer precedence transitions and invalid-input behavior.

This is deliberately **not yet wired into `CTX81ZEngine`**. The engine's
performance-load and edit entry points still need to be mapped to the
firmware setup events, and the `F_C7FF` mode bit must be sourced explicitly.
Until that mapping is complete, the effect helper's eight-byte volume input
remains caller-owned; no claim is made that live engine snapshots now
reproduce firmware `INST_VOLUME`.


## Pure state-model implementation

The new `CTX81ZInstrumentVolumeState` helper represents the firmware
last-writer byte array without inventing a persistent CC7-ownership flag:

- `ApplyF_C7FF(false, ...)` clears all eight bytes.
- `ApplyF_C7FF(true, pcedVolumes)` rebuilds all eight bytes from PCED.
- `ApplyPerformanceVolume(part, value)` applies the one-entry
  `CALC_INST_VOLUME` conversion used by instrument setup and PCED edit.
- `ApplyMidiCC7(part, value)` applies the one-entry CC7 conversion.
- `Get` and `CopyTo` expose the current firmware image with bounds checks.

Tests cover PCED baseline -> CC7 override -> PCED recalculation -> CC7
override -> whole-array reset, plus invalid arguments and state preservation.
The model intentionally does not decide which engine event invokes each
operation; that is the next integration audit.


## F_C7FF mode-bit provenance

A follow-up trace of every direct write to `M7772` shows that bit
`0x04` is not an independent “volume enabled” setting. `M7772` is a
firmware UI/editor mode byte written by the editor dispatch paths:

- `C_B06E` clears it to mode 0.
- `F_B084` selects mode 1.
- `C_B09E` / `C_B0C0` select mode 2.
- `C_B136` selects mode 4.
- `C_B14E` selects mode 5.
- `C_B168` / `C_B179` select mode 6.
- `C_AFF9` also composes high bits from `SYS_MLOCK` into the byte.

The direct `F_C7FF` test therefore checks whether the current mode byte
has bit 2 set, which includes the explicit mode-4 and mode-5 editor paths.
Other code also masks and preserves its low three mode bits. This confirms
that the host must not invent a persistent boolean such as
`UsePerformanceVolume` or infer the F_C7FF branch solely from whether a
performance is loaded. A host mapping requires an explicit equivalent of
the relevant firmware editor mode and the exact transitions into/out of
modes 4 and 5. The existing pure state helper correctly accepts the branch
as an explicit argument and remains intentionally disconnected from engine
lifecycle until that mode mapping is established.

The host-test failure on commit `d9cf1079` was a test expectation error,
not a state-helper defect: the test changed part 3's PCED volume from 25 to
20, then incorrectly expected untouched part 2 to contain part 3's new
value. The assertion now compares part 2 against its original independently
calculated value, preserving the intended cross-part isolation check.


## M775B/M775C derivation and EF2 parameter scope

The firmware's `F_EC17` routine provides a useful source-level boundary
for the next host snapshot. It runs only while Delay-active bit 1 of
`M776B` is set. It increments `M7765` and performs the expensive
recalculation when the byte reaches `0x3C` (60 calls), then clears the
counter. At that point it scans all eight physical slots and finds the
maximum `INST_VOLUME[slot]` among entries whose `M775D[slot]` active flag
is nonzero. This is a maximum, not a sum or average.

The selected maximum is transformed through two firmware lookup tables:

1. The index into `D_A82B` is the 8-bit complement of that maximum.
2. The result from `D_A82B` is complemented and used as the index into
   `D_EF41`.
3. The selected `D_EF41` byte becomes `M775B`.

The second derived byte, `M775C`, depends on the effect's `EF2D` mode and
pre-scaled `EF2R_VALUE`:

- If `EF2D == 0`, `M775C` is the high byte of
  `D_EF41_value * EF2R_VALUE`.
- If `EF2D != 0` and `EF2R_VALUE >= 0x40`, `M775C` is simply
  `D_EF41_value`.
- If `EF2D != 0` and `EF2R_VALUE < 0x40`, the firmware multiplies
  `D_EF41_value` by `EF2R_VALUE * 4` and stores the high byte.

`CALC_EF2R_VALUE` computes `EF2R_VALUE = (EF2R * 660) >> 8` from
`EF2R` (the 0..99 effect parameter). It is called during the performance
effect initialization/update path, not merely read from the parameter
record at every Delay event. The host must preserve this derived byte or
recompute it from a coherent current `EF2R` snapshot before using it.

The live event paths further constrain the mode:

- `F_EC77` is the `EF2D != 0` path. It chooses source note or source
  velocity according to the exact value of `EF2D` (1 selects velocity;
  other nonzero values select note), doubles that byte, and applies the
  signed/range-dependent `EF2R_VALUE` arithmetic before calling
  `F_ED1E`.
- `F_ECFE` is the `EF2D == 0` path. It derives its source from
  `M7836`, then calls `F_ED1E`.
- `F_ED1E` first multiplies its source by `M775B`. It then applies the
  matching `EF2D`/`EF2R_VALUE` rate calculation, subtracts `M775C`,
  and writes the two complementary result bytes to `M7751` and
  `M7752`. When `EF2S` is nonzero, those two values are swapped before
  being stored. Each active physical slot receives one of those bytes
  according to bit 1 of its `M7933` assignment flags; inactive slots are
  cleared in `M7753`.

These observations establish arithmetic and indexing, but do not yet
identify the host-side source and lifetime for the complete live firmware
effect image (including the effect selection, `EF2D`, `EF2S`, `EF2R`,
`M7836`, and the 60-call refresh phase). The host implementation must not
substitute current UI parameter values without also reproducing the
firmware's derived-value refresh and event ordering. No live-engine wiring
is justified by this audit alone.


## EF2D/EF2S/EF2R storage and note-state source

The upstream RAM map defines `EF2D`, `EF2S`, and `EF2R` as offsets
4, 5, and 6 from the shared `EFFECTS_PARAMS` block. Their legal maxima
are 2, 1, and 99 respectively in the firmware parameter-range table.
They are therefore the currently loaded second-effect parameter image,
not per-part controller fields. The derived `EF2R_VALUE` is a separate
runtime byte at `$7750`; it is refreshed by `CALC_EF2R_VALUE` using
`MUL_660` whenever the effect-range editor changes the parameter and in
the performance/effect initialization path (`F_D8BB`). The host must
snapshot the three effect parameters and their derived range byte together;
reading only the EFG source bank while ignoring the active runtime image
would not reproduce firmware behavior.

The two event modes are not interchangeable: `EF2D == 0` uses the
firmware-derived `M7836` note-state input in `F_ECFE`, while nonzero
`EF2D` uses either note number or note velocity in `F_EC77` (mode 1
selects velocity; mode 2 selects note). `EF2S` swaps the two calculated
feedback bytes before they are distributed to active slots. These fields
are shared effect parameters; they do not establish that the associated
state is shared across all four chips in the host. The correct scope of
runtime effect state still needs to follow the engine's actual OPZ-chip
routing and firmware execution model.

`M7836` is not a static effect parameter. It is a 16-byte note-history
area containing eight 16-bit entries, indexed by physical firmware slot.
`F_AAF7` walks the eight slots and, for active/routed slots, combines the
current note-state word with the matching `M781E` word and pitch-related
per-slot data before storing the updated word back at `M7836 + 2*slot`.
`F_8525` also initializes the corresponding 16-bit entry to `$3FFF` when
its slot-state conditions require it. `F_ECFE` specifically reads the
first byte of `M7836` (slot zero's word), subtracts `0x3F`, and applies
the firmware's signed-range conversion before calling `F_ED1E`.
Consequently, a host implementation of the `EF2D == 0` path needs the
correct slot-zero note-history value after the relevant firmware update,
not simply the MIDI note number. The source mapping and per-chip ownership
of all eight entries must be established before connecting the coordinator
to live events.

The firmware's parameter table and the initialization/editor call sites
now establish where the effect parameters and derived range originate.
What remains open is the precise mapping from the host's loaded EFG memory
bank and active performance-effect selection to a coherent runtime image,
and how the four host OPZ chips should own or share that image and the
four-entry `M7836` history. This audit therefore remains documentation-only;
no guessed effect-state adapter or live Delay wiring has been introduced.

### Active EFFECTS_PARAMS image versus the four host EFG memories

The firmware RAM map identifies one 55-byte `EFFECTS_PARAMS` block at
`$75F1`, laid out exactly like the Yamaha System-2 bulk payload. Its
first seven bytes are `EF1T`, `EF1P`, `EF1F`, `EF1L`, `EF2D`, `EF2S`,
and `EF2R`; the remaining 48 bytes are the chord table.

The System-2 receive handler is exact and direct. `RECV_SYSEX_SYS2`
computes the destination offset as `MIDI_RX_DATA_COUNT - 0x0F`, writes
the received byte to `EFFECTS_PARAMS + offset` for offsets 0 through
54, and includes every received byte in the running checksum. It advances
the receive count until `0x46`, then marks the block complete. The
transmit handler sends the same 55-byte block, masking each payload byte
to seven bits for MIDI and accumulating the checksum. Thus System-2
SysEx is a direct read/write interface to the active image; this handler
does not choose among stored EFG memories.

A correction to the earlier audit is important: `HI_CALL_18` is fully
implemented in the audited `hi.asm`. It reads `SYS_TUNE`, performs a
signed fixed-point conversion, and stores the two-byte result in
`M0086`. It is a tuning helper, not an effect-image loader, and there
is no missing external implementation to resolve for this vector.
The previous statement that its implementation was absent, and the
resulting proposal to search for an EFG transfer behind that vector,
were incorrect.

The effect-enable logic is instead visible in `HI_CALL_15`. When
performance-edit mode is active (`M7772 & 0x04`), it reads
`PFM_EDIT_EFFECT`: values 1, 2, and 3 select the firmware's Delay,
Pan, and Chord enable paths respectively; other values clear the
effect-enable bit. Outside performance-edit mode it uses editor context
(`M7772`, `M7774`, and `M7788`) rather than the PCED selector.
This routine configures effect enable flags in `M776B`; it does not
copy an EFG payload into `EFFECTS_PARAMS`.

The RAM map places `PFM_EDIT_EFFECT` at `PFM_EDIT_INST_END + 2`,
inside the PCED edit buffer's global fields. In the audited firmware
source, its only executable read is the `HI_CALL_15` effect-enable
dispatch described above; there is no corresponding four-bank EFG
selector or active-image copy in the available `hi.asm`, `lo.asm`,
or include files. Consequently, the host's four-memory `TEffectMemoryBank`
is a host-side abstraction and must not be presented as a proven
one-to-one mirror of four firmware EFG stores. The exact relationship
between Yamaha performance selection and System-2's active effect image
remains unverified.

The current source audit therefore establishes the active 55-byte
parameter image, its direct System-2 SysEx interface, and the selector's
role in enabling an effect type. It does not yet establish the exact
firmware operation that transfers a selected stored EFG memory into the
active image. That operation may be in another call path or outside the
available source, but it must not be attributed to `HI_CALL_18`.
Until the transfer semantics and timing are proven, do not wire the live
Delay coordinator to `GetSelectedEffect()` as if the selector alone
supplied a coherent firmware runtime image.

### DX11 EFG groups, PCED EFSEL and the TX81Z firmware boundary

The DX11 Service Manual confirms that the host's four-group interpretation
is the correct DX11 data model. DX11 has four independent EFG groups,
each containing Delay, Pan and Chord data. They are transferred as four
separate 55-byte universal SysEx payloads with identifiers
`LM  8976S2` through `LM  8976S5`. The same manual defines PCED parameter
98 (EFSEL) as values 0..12 and gives the exact formula
`EFSEL = EFSEL2 * 3 + EFSEL1`: 0 is Off, then each group selects Delay,
Pan or Chord. PMEM stores EFSEL2 in byte 64 bits 4..5 and EFSEL1 in byte
65 bits 1..2.

The manual also assigns the single-parameter Effect Parameter Change
numbers 124, 120, 121 and 122 to EFG1..EFG4 respectively. The host parser
and PMEM conversion follow these definitions. See
`docs/DX11-EFFECT-GROUP-AND-EFSEL-MAPPING.md` for the complete table and
regression-test references.

The audited `raybellis/TX81Z` source remains useful, but it is TX81Z
firmware, not the complete DX11 implementation. Its low-level bulk/tape
dispatcher copies one 55-byte active `EFFECTS_PARAMS` image, and its
`HI_CALL_15` reads the TX81Z-compatible `PFM_EDIT_EFFECT` as 1 (Delay),
2 (Pan) or 3 (Chord). The DX11 service manual explicitly documents
compatibility reduction when DX11 data is transferred to a TX81Z:
four Delay groups collapse to Delay, four Pan groups to Pan, and four
Chord groups to Chord. Therefore the TX81Z single-image path must not be
used to invalidate the DX11 PCED EFSEL 1..12 mapping.

The remaining gap is narrower: the available TX81Z source does not show
the DX11 runtime lifecycle that selects a particular EFG and makes its
55-byte contents active for the effect processor. Keep the following
distinct until that DX11-specific lifecycle is traced:

1. Four stored DX11 EFG images.
2. PCED EFSEL 0..12, identifying group and effect type.
3. The TX81Z-compatible active 55-byte System-2 image and three-way
   selector.
4. The host engine's selected-effect state.

The host's four-memory and 1..12 selector mapping is supported by the
DX11 service manual. Do not, however, invent the missing active-image
copy/selection lifecycle or wire the live Delay coordinator to an
unverified adapter.

# DX11 Delay controller and operator update: F_A68F

## Scope

This note records the HI-bank firmware flow at `F_A68F` (source lines
5118–5331 in the currently inspected `raybellis/TX81Z/hi.asm`). It is a
reference for the host implementation, not a claim that the live MiniTX81z
Delay voice path already uses these calculations.

The routine has two phases:

1. Refresh four controller/intermediate values in `M7893`, using the
   currently selected four-entry half of the operator state.
2. Refresh the 32-byte part/operator adjustment table `M7873`, using
   `M7853`, fields in the `M7D1B` operator-state block, and `M7913`.

The routine runs from the CMI dispatcher after `F_ECFE`. The dispatcher
alternates the selected half through `M0091`; startup also invokes the
routine twice so both halves are initialized.

## State layout and indexing

- `M7D1B` is the base of an operator-state block. Its four per-operator
  records are separated by eight bytes.
- `M7D23` is the `M7D1B + 8` field view; `M7D2B` is the
  `M7D1B + 16` field view. They are offsets into the same state block,
  not independent arrays.
- The `$18` field used by the first phase is read from the corresponding
  record. Its source is the parallel `M7D33` values prepared by `F_A110`.
- `M793B` selects the part for each first-phase entry. A negative entry is
  skipped; otherwise it indexes `INST_BREATH`.
- `M7853` is prepared by `F_9D68` from selected voice byte offset
  `$07`, through the eight-value scale table `D_9D89`. Its index is
  `operator * 8 + part`: eight consecutive part entries for each of four
  operators.
- `M7913` supplies per-entry branch flags; only its low three bits are used
  by the second phase.
- `M7893` has eight 16-bit intermediate entries, with four refreshed on each half-cycle. `M7873` is the
  32-byte dynamic per-part/operator adjustment consumed downstream by
  `F_A155`.

## Phase 1: M7893 refresh

The starting index is zero or four, selected by `M0091`. Four entries are
visited, wrapping within that selected group.

For each entry, the index advances from 0 to 3 or from 4 to 7 (ascending):

1. Read the record's `$18` field and look up the part in `M793B`.
   Skip the entry if the part selector is negative.
2. Read that part's `INST_BREATH` value. Multiply it by the record's
   `$18` byte and retain the high product byte as `M00F4`.
3. Subtract `M00F4` from the record's `$18` byte and store the result
   at record offset `$08`.
4. Multiply the record's byte at offset zero by the selected part's
   offset-`$08` breath value; retain the high product byte at offset
   `$10`.
5. Form the next byte from the record's offset-zero value, subtracting the
   offset-`$10` value and adding the selected breath offset-`$10` value.
   A carry saturates the result to `$FF`; the firmware then complements it.
6. Add the table value selected by the complemented result from `D_A82B`
   to the table value selected by the complement of `M776D`. Saturate on
   carry. If the effect-enable bit `M776B & 2` is set, add the corresponding
   `M7753[owner]` contribution, where `owner` is `M793B[slot]` and saturate again.
7. Store this value at record offset `$10`. The complement of offset
   `$08` is mapped through `D_A82B` and added to the computed level. The
   9-bit result is formed by `CLRA`/`ADDB`/`ROLA` and stored in `M7893`.
8. Compare that 16-bit value with the previous `M7893[index]` value.
   The absolute difference is bounded to the 32-entry `D_A92B` table;
   differences at or above 32 select zero. If the difference is nonzero, the selected table byte (or zero for a
   difference of 32 or more) is written using `OPZ_OUT_A` with `M0097` as
   the register selector, under the firmware's short interrupt-disabled
   write window. A zero difference skips the write entirely.

The exact `D_A82B` and `D_A92B` byte tables are in `hi.asm` immediately
after `F_A68F`. The host translation must preserve the 8-bit lookup
indices, complement operations, carry tests, and 16-bit absolute-difference
step rather than algebraically simplifying them.

## Phase 2: M7873 refresh

The outer loop visits four groups. The inner loop visits four entries in
descending order. `M0092` selects the first or second four-entry half,
and `M0090 = M0088 * 8 + M0097 + M0092` forms the 0..31 destination.

For each destination:

1. Read `M7853[M0090]`.
2. Read the matching `M7D23[M0097 + M0092]` byte and multiply. The
   high product byte is complemented, then used as an index into
   `D_A82B`; this gives the initial adjustment.
3. Read `M7913[M0097 + M0092] & 7`, subtract four, and follow the
   firmware's branch tree. The branch conditions also inspect `M0088`
   and, for one branch, bit one of `M0088`.
4. The branch mapping from the assembly's subtract-four / carry tree is:
   - low-three-bit values 0–3: add only for group 3;
   - value 4: add when bit 1 of the group index is set;
   - values 5–6: add for any nonzero group;
   - value 7: always add.
   When selected, add `M7D2B[M0097 + M0092]` with 8-bit saturation
   at `$FF`.
5. Store the result in `M7873[M0090]`.
6. The routine separately adds the matching `M78A3[M0090]` byte to the
   dynamic value, saturates at `$FF`, and performs `RORA`. Carry is cleared
   only when `M776B & 2` is set and `M7767` is nonzero; otherwise carry is
   set. The output register is `0x60 + M0090`, covering the full
   `0x60..0x7F` range. `M0097` is only the physical-slot component of
   `M0090`. This operation is implemented separately as
   `CTX81ZDelayDynamicOperatorTable::CalculateOutput`.

This phase is a 4-by-8 layout, not a simple four-element array. A host model
should expose the dimensions and index calculation explicitly.


The 256-byte `D_A82B` table was checked byte-for-byte against both the
production helper's lookup table and the independent test reference; all
256 entries match the assembly source. The phase-2 branch mapping above was
also checked against the corresponding `F_A68F` branch instructions.

## Host implementation requirements

Before connecting this calculation to live voices:

- Translate both phases as separate pure functions over explicit snapshots
  of firmware state.
- Use fixed-width unsigned intermediates and explicit carry/saturation
  helpers. Do not rely on signed overflow or implicit host integer width.
- Snapshot breath, effect-enable, `M7753`, `M776D`, `M776B`, and
  `M7767` inputs consistently for one update. Publish the completed
  `M7873` table atomically to the audio/voice path.
- Keep firmware state initialization/reset separate from periodic refresh.
- Add independent literal-assembly reference tests for the full byte
  domain, including each `M7913` branch and both `M0091` halves.
- Only then replace the provisional live Delay operator-level path.

## Validation status

The source-level data flow and table contents have been traced. The phase-2
`M7873` calculation is now implemented as the standalone
`CTX81ZDelayDynamicOperatorTable::UpdateHalf` helper. Its host test compares
all 256-by-256 multiply input pairs, all eight `M7913` branch values, all
four groups, and both selected halves against a separate literal-table
reference. The phase-1 `M7893` arithmetic is implemented in
`CTX81ZDelayControllerRefresh::CalculateEntry`, and its `UpdateHalf` walks
the selected four entries in ascending order. It returns the updated
`M7D23`/`M7D2B` bytes, 16-bit controller value, and conditional output
selector/data without writing the OPZ port. The phase-2 `M78A3`/`RORA`
calculation is implemented in `CTX81ZDelayDynamicOperatorTable::CalculateOutput`.
The two phases are also composed by `CTX81ZDelayFirmwareRefresh::UpdateHalf`.
It returns the phase-one writes followed by the sixteen phase-two writes in
firmware order, while keeping the updated operator and dynamic tables in a
caller-owned result snapshot. Live CMI scheduling, atomic publication of
refreshed state, and the final connection to the live Delay voice path are
not yet integrated. No physical DX11 comparison has
been performed.


## F_A155 OPZ write contract correction (2026-12-31)

A closer instruction-level read of `F_A155` shows that its result is a
**direct total-level register target**, not an extra attenuation to add to
the normal voice level:

- For each logical operator, `F_A155` computes the complete value,
  stores the pre-dynamic accumulator in `M78A3`, conditionally adds
  `M7873`, shifts right once, and writes the result to
  `$60 + M0080`.
- `M0080 = loopOperator * 8 + firmwareSlot`. The loop uses
  `D_OPERATOR_MAP={3,1,2,0}` only when looking up `OP_ENABLE` and the
  `M7943` curve. It does **not** remap the output address: the four direct
  writes use offsets `{0,8,16,24}` from `$60 + firmwareSlot`.
  `SetOperatorLevelOverrides` now follows this ascending F_A155 address
  order; ordinary VMEM `SetLevel` retains its separate voice-operator map.
- A disabled operator enters the calculation with an initial `$FF`
  accumulator; it therefore resolves to total level 127 (silence).
- Consequently, `CTX81ZOPZDriver::SetLevel(..., additionalOperatorAttenuation)`
  is **not** the correct destination for F_A155: it adds the supplied value
  to ordinary velocity, part-volume and EBS attenuation. That API remains
  useful for other independent attenuation terms, but must not be used to
  inject the native Delay result.
- `CTX81ZOPZDriver::SetOperatorLevelOverrides` now provides the
  correct low-level write contract: four validated, already-computed
  7-bit total-level values are written directly to the channel's four
  operator registers, without recalculating velocity, volume or EBS.
  Its host regression test checks operator/register ordering, exact values,
  and rejection without partial writes.

This is only the driver-side output contract. The live path still needs to
calculate all four F_A155 values from the correct per-chip firmware slot,
note, operator-enable state, `M78D3`, `M7943`, and current `M7873`, then
associate those values with an owned generated voice. No native Delay
integration or physical DX11 validation is claimed.

## Live Delay path audit (2026-12-31)

A source review of the current live allocator confirms that the provisional
path must remain explicitly separate from the firmware model:

- `NoteOnUnlocked` registers a source-key generation in
  `CTX81ZDelaySourceTracker` and schedules a provisional
  `CTX81ZDelayScheduler` event.
- The provisional event currently computes
  `echoVelocity = velocity * DelayLevel / 99`. This is not a
  firmware-equivalent level calculation: it modifies MIDI velocity before
  the normal voice-level calculation and therefore cannot represent the
  independent per-operator attenuation produced by F_A155.
- `CTX81ZOPZDriver::SetLevel` accepts four independent
  `additionalOperatorAttenuation` values, but those are added after ordinary
  voice and EBS level terms. The F_A155 audit below establishes that native
  Delay instead writes a complete total-level target. The separate
  `SetOperatorLevelOverrides` API now matches that direct-write contract;
  neither API is yet fed by the live Delay path.
- `CTX81ZDelayOperatorLevel` computes the F_A155 arithmetic tail only
  when given prepared firmware terms. Its own contract explicitly leaves
  the live VMEM-to-firmware-table resolution as a separate step.
- `CTX81ZDelayRecordBank` models the four firmware records, feedback,
  pitch and independent delayed stop sequence. It is not yet the owner of
  live allocated echo voices.

Consequently, do not promote `DelayLevel` to a velocity, do not feed
the native record bank into `NoteOnUnlocked` as an ordinary note, and
do not translate a firmware stop event into an unqualified channel key-off.
The safe integration sequence remains:

1. Resolve and test the complete F_A155 operator-level inputs from the
   allocated source voice and firmware slot, including the correct physical
   slot/chip mapping.
2. Convert the resulting per-operator attenuation into the existing
   `SetLevel` argument without changing MIDI velocity or EBS.
3. Allocate each echo as an explicitly owned generated voice, retaining
   record ID, echo index, source generation, chip and local channel.
4. Route delayed stop events only to the exact generated voice generation;
   a reused channel must never be released by a stale stop.
5. Add engine-level tests for record replacement, same-pitch overlapping
   sources, stop/retrigger races, sustain, voice stealing and multi-chip
   routing before enabling the native path.

This is a source-code audit, not a claim of hardware validation. No physical
DX11 comparison has been performed.

## Engine-side snapshot mapping audit (2026-12-30)

The firmware source was rechecked against the engine's current data model.
This narrows the integration boundary but does not yet justify connecting the
routine to the live audio path.

### Confirmed host-side correspondences

| Firmware state | Firmware construction/use | Current MiniTX81z candidate | Status |
|---|---|---|---|
| Eight firmware OPZ instrument slots | `HI_CALL_0F` expands each part's `M00F6` MaxNotes count into up to eight physical slot selectors; a part can therefore occupy multiple slots. Unused slots are marked negative. | `CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap` already implements this exact expansion from PCED MaxNotes. | Exact host counterpart exists. Do not confuse these eight firmware slots with the engine's 32 software allocator slots. |
| `M793B[slot]` | The expanded `M00F6` map selects the owning performance part for each physical slot. | `CTX81ZFirmwareOPZKey::BuildPerformanceSlotPartMap`. | Exact mapping already implemented and reusable by the snapshot adapter. |
| `INST_BREATH[part]` / `INST_FOOT[part]` / `INST_VOLUME[part]` | `inc/ram.asm` defines the three contiguous eight-byte arrays at `$7D5B`, `$7D63`, and `$7D6B`. `F_A68F` reads them as `INST_BREATH + 0`, `+8`, and `+16`. `RX_CC_BREATH` and `RX_CC_FOOT` execute `ASLA`; `RX_CC_VOLUME` executes `ASLA`, `COMA`, `DECA`. `CALC_INST_VOLUME` instead uses `MUL_660` then `COMA` for the PCED 0..99 value. Channel aftertouch also writes through the `INST_BREATH` base when `SYS_AT` and `SYS_COINF` permit it. | `m_PartState[part].Breath`, `Foot`, and `Volume` retain raw 7-bit controller values; PCED volume remains in `TPart::Volume`. | Exact conversions now exist: Breath/Foot = `midi << 1`; CC Volume = `254 - (midi << 1)`; PCED Volume = `~((volume * 660) >> 8)`. All legal input domains are exhaustively tested. The live snapshot still needs to know whether each `INST_VOLUME` value currently comes from the PCED default calculation or a later CC7 override; do not select a source by guessing. |
| `M7D1B[slot]`, `M7D33[slot]` | `F_A100/F_A110` scale VCED offsets `$43` and `$4C`; `F_9AD2` repeats each part's scaled value into its allocated slots using `M007B=M00F6[part]`. | `m_LiveInstrumentVoice[part].ExportVCED()` plus the firmware slot map. | Exact offsets/scaling and expansion are now implemented by `BuildInstrumentParameterArrays`; host tests exhaust all 10,000 legal value/depth pairs and check repeated slots and failure atomicity. |
| `M7753` | In the phase-effect path, `F_ED1E` writes an eight-byte table at `M7753..M775A` in its `M775D`/`M7933` scan order; `F_A68F` reads it using `M793B[slot]` (the owning part selector). **This address range aliases the Delay four-record structure-of-arrays region**: `M7753` is also source-note byte 2, and subsequent bytes overlap the other Delay fields. These are not independent simultaneous RAM objects. | `CTX81ZDelayEffectState::TState::M7753[8]` and `CTX81ZDelayRecordBank` are separate logical path models. A runtime owner must resolve effect-mode selection/lifetime and this shared-RAM alias before both can coexist. | Pure calculations exist, but the shared-memory lifetime and live ownership are unresolved. Do not combine both models as independent per-chip state or copy a raw EFG parameter into `M7753`. |
| `M776D` | Master Volume setting displayed by `C_9E9E`; `F_AB9E` changes it in the UI editor and phase one indexes `D_A82B[~M776D]`. | No explicit engine-wide master-volume setting is currently exposed; part volume and output-level paths are separate. | Firmware value and editor arithmetic are modeled; host master-volume ownership and application point remain unresolved. |
| `M776B & 2`, `M7767` | `F_E963` sets bit 1 when an active firmware slot is assigned exclusively to output I or II (not I+II). On Note On, if bit 1 is set and `M7767` is zero, firmware sets it to 3 and performs two immediate `F_A68F` passes. On the alternating CMI path, nonzero `M7767` is masked to two bits, decremented, and the refresh is skipped; once zero, `F_ECFE` and `F_A68F` run. `F_EC17` also uses this flag to refresh `M775B/M775C` and the active-slot `M7753` state every 60 ticks. | Performance part Output Assign and the existing CMI/audio scheduling path. | The gating and three-step refresh delay are traced. The separate 60-tick effect-state refresh and its relationship to CMI scheduling still need a dedicated host model; do not replace them with wall-clock milliseconds. |
| `M7853[operator/slot]` | `F_9D68` derives a 32-entry table from the selected VCED field through `D_9D89`, expanding values according to the active slot count. | Selected VCED voice data resolved through the eight-slot part map. | Source curve is known; the operator-major, eight-slot indexing adapter still needs a dedicated reference test. |
| `M7913[slot]` | `F_9A41` builds each allocated slot's cached byte from the owning voice's algorithm/feedback and slot flags; the phase-two branch uses its low three bits. | `CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData` and `RefreshPerformanceOPZRegisterData` already construct the eight slot values. | Exact host counterpart exists. Pass its per-slot values as the phase-two branch flags; do not recalculate from the 32 software voices. |
| `M78A3[operator/slot]` | Written by `F_A155` after its note/operator level calculation; consumed by phase two as the base value. | Driver's total-level path and active note state. | Dynamic per-slot/operator state, not a static VMEM value. Need a shared calculation result or explicit state capture. |



## Upstream effect-state construction: M7753, M775B, M775C

The physical-slot byte read by phase one as `M7753[slot]` is not a raw
EFG parameter. It is built from a shared pair of intermediate values and
the eight physical-slot assignment flags.

**Memory alias and mode warning:** the same firmware addresses are used by
the Delay four-record lifecycle. Its six four-byte field arrays begin at
`M7751`, `M7755`, `M7759`, `M775D`, `M7761`, and `M7765`. The
phase-effect `M7753[8]` modulation table overlaps the Delay source-note,
level and echo-count arrays; its `M775D[8]` active-slot flags overlap the
Delay stop-count and echo-countdown arrays. `F_ED1E` also uses
`M7751`/`M7752` as intermediate values, overlapping Delay source-note
bytes.

The dispatch inputs are also explicit in the firmware source. In
performance mode (`M7772 & $04`), `HI_CALL_15` reads
`PFM_EDIT_EFFECT`, which is the PCED effect-select byte at
`PFM_EDIT_BUF + 98` (`PFM_EDIT_INST_END + 2`). Values 1, 2, and 3
select Delay, phase effect (initialized by `F_E963`), and the third
effect path respectively; other values clear the phase-effect bit and do
not enable Delay. In the non-performance branch, dispatch instead depends
on `M7772` low bits, `M7788`, and `M7774`; it is not simply a read of
the PCED effect selector.

The audited call sites show `HI_CALL_15` as part of firmware setup/refresh
sequences (including `F_B805`, which reloads instruments and slot ranges
before calling it), and in other editor initialization/update paths. The
available call-site evidence does not yet establish that a PCED
EffectSelect edit invokes this routine immediately while notes are held.
Therefore the host-side `SetGlobals()` behavior cannot be judged against
a presumed immediate firmware live-switch policy. The remaining firmware
trace must identify the exact editor/MIDI mutation path for
`PFM_EDIT_EFFECT` and whether it calls the setup sequence before deciding
whether active notes are stopped, allowed to finish, or left allocated
across the mode change.

The firmware selection path has now been traced: `HI_CALL_15` first applies
`ANDA #$E9` to `M776B`, clearing both Delay enable (`$10`) and phase-effect
enable (`$02`) before selecting the requested path. The Delay branch sets
`$10`; the phase-effect initialization (`F_E963`) sets `$02`. Therefore
the normal firmware selector makes these interpretations mutually exclusive;
the shared addresses are a mode-dependent RAM overlay, not simultaneous
independent state. This corrects the earlier uncertainty about whether the
two enable bits could remain set together.

The two host classes remain independent arithmetic/state models, however,
and the host engine does not yet implement an equivalent live mode owner or
mode-specific cleanup/initialization transition. In particular,
`SetGlobals()` can change `EffectSelect` without quiescing existing notes.
Do not compose both host models as independent per-chip state until that
transition is implemented and its failure/retry semantics are tested. See
`DELAY-FOUR-RECORD-LIFECYCLE.md` for the field map and
`DELAY-LIVE-ENGINE-SLOT-MAPPING.md` for the host transition audit.

- `F_EC17` runs only when `M776B & 0x02` is set. It advances a
  60-tick counter, then finds the greatest `INST_VOLUME` among entries
  marked active in `M775D[0..7]`. It converts the complement of that
  maximum through `D_A82B` and `D_EF41`, storing the result in
  `M775B`.
- Still in `F_EC17`, `M775C` is derived from `M775B` and
  `EF2R_VALUE`. If `EF2D == 0`, the high product byte is used. If
  `EF2D != 0`, the product is scaled by four when
  `EF2R_VALUE < 0x40`; at or above that threshold the high product byte
  is stored directly.
- `F_EC77` reacts to the note or velocity modulation selected by
  `EF2D`. It derives a signed modulation around 0x80, scales it by
  `EF2R_VALUE`, and calls `F_ED1E`.
- `F_ECFE` is the alternate path when `EF2D == 0`. It derives a
  signed value from `M7836 - 0x3F`, doubles the magnitude, then calls
  `F_ED1E`.
- `F_ED1E` combines the modulation with `M775B` and
  `EF2R_VALUE`, subtracts the result from `M775C`, and stores the
  two possible outputs in `M7751` and `M7752`. If `EF2S` is
  nonzero, the two bytes are swapped.
- It then visits all eight physical-slot `M775D` flags. An inactive slot has its
  `M7753[slot]` byte cleared. An active slot receives `M7751` or
  `M7752`: the choice is controlled by bit 1 of that slot's
  `M7933` assignment byte.

Thus the phase-one effect term is a per-slot, periodically refreshed
modulation result, derived from active-slot volume, EF2R/EF2D/EF2S,
and the current note/velocity or alternate modulation input. It must not
be replaced with a direct copy of Delay Level, Delay Feedback, or a
similarly named host parameter. The 60-tick refresh is part of the firmware
state lifecycle; it is not a millisecond timer and should not be folded into
the host CMI tick until its scheduler relationship is mapped.


### Breath, Foot and Volume input mapping verified against RAM and MIDI code

The upstream RAM map in `inc/ram.asm` defines:

- `INST_BREATH` at `$7D5B` (eight bytes),
- `INST_FOOT` at `$7D63` (eight bytes),
- `INST_VOLUME` at `$7D6B` (eight bytes).

`F_A68F` reads the three arrays using offsets 0, 8 and 16 from
`INST_BREATH`; the names in the assembly therefore resolve to Breath,
Foot and Volume respectively.

The MIDI receive handlers establish the conversions:

- `RX_CC_BREATH`: when `SYS_AT` is clear, `ASLA` then
  `F_D012(INST_BREATH)`; enabled channel aftertouch also uses `ASLA` and
  the same destination when `SYS_AT` and `SYS_COINF` permit it.
- `RX_CC_FOOT`: `ASLA` then `F_D012(INST_FOOT)`.
- `RX_CC_VOLUME`: `ASLA`, `COMA`, `DECA`, then
  `F_D012(INST_VOLUME)`, yielding `254 - 2*CC7`.
- The PCED initialization path `CALC_INST_VOLUME` uses `MUL_660`
  (`value * 660 / 256`, high byte) then `COMA`; this differs from the
  live CC7 override conversion.

The helpers `ScaleMidiBreathValue`, `ScaleMidiFootValue`,
`ScaleMidiVolumeValue`, and `ScalePerformanceVolume` now implement these
conversions. Tests exhaust all 128 MIDI inputs and all 100 PCED volume
values. The host still needs explicit ownership state to distinguish an
`INST_VOLUME` value last written by PCED initialization from one last
overridden by CC7. Do not choose between these sources by assumption.

## M776D Master Volume update

`M776D` is the firmware's Master Volume value: `C_9E9E` renders the
`S_MASTER_VOLUME` label and displays a value derived from `~M776D >> 1`;
`F_B3B5` renders its horizontal bar. Startup path `HI_CALL_01` clears
`M776D` to zero, and the later `F_C7C2` initialization path caps it at
`0xB1`. `F_AB9E` updates it from an editor-event index passed in B.
For the controller index `0x0B`, the high seven bits are decremented
unless already zero. For other accepted controller indices, they are
incremented unless already at 0x7F. The seven-bit value is doubled and
stored, so `M776D` is an even 8-bit scaled controller state. Indices
`0x0D` and `0x0E` take the early return and clear the controller-update
flag instead. During the initialization path around `F_C7C2`, firmware
clamps `M776D` to at most `0xB1` (the compare/store sequence only lowers
values above that threshold). The direct caller reaches `F_AB9E` through `C_8B9E` in the UI/menu
editor dispatch path. This is not a MIDI CC handler. The exact mapping of
event indices to the menu's increment/decrement actions is not fully
reconstructed, but the routine's arithmetic is exact. The new
`UpdateM776D` pure helper models this byte-level Master Volume update,
including the two no-write indices and the seven-bit increment/decrement
saturation. `ClampM776DForInitialization` also models the separate
`F_C7C2` initialization cap at `0xB1`; the editor routine itself can still
reach the full even seven-bit range. The host still needs a deliberate
decision about where global master volume belongs in the output pipeline;
do not confuse it with each performance part's `Volume` field.

\n### Important architectural consequence

The phase-one loop is four of the eight firmware OPZ slots per half-cycle.
It resolves part-scoped Breath/Foot/Volume and operator inputs through
`M793B`. For the Delay modulation contribution, it reads `M7753` using
that resolved owner selector; this differs from `F_ED1E`, which writes the
eight-entry table in its `M775D`/`M7933` scan order. The phase-two loop is a 4-by-8 traversal over operator/slot destinations.
The existing `BuildPerformanceSlotPartMap` and
`BuildPerformanceSlotRegisterData` helpers already reproduce the firmware's
eight-slot ownership and `M7913` construction. The new VCED adapter accepts
per-part voice data plus that slot map, then expands the scaled `$43/$4C`
values into physical slots. Do not use the 32 software allocator slots as a
substitute for the firmware's eight-slot state.

The existing engine already owns the candidate data in separate places:
live voices in `m_LiveInstrumentVoice[8]`, part controller values in
`m_PartState[8]`, PCED routing in `m_CurrentPerformance`, and active
voice/operator state in the register-driver path. They are not currently
published as one coherent snapshot. The engine's spinlock protects these
objects during normal API calls, but the refresh must not perform a long
firmware calculation or OPZ register burst while holding that lock in the
audio callback.

### Next integration steps

1. **Completed:** add the exact eight-slot `M00F6`/`M793B` map to the
   VCED adapter and expand each part's scaled `$43/$4C` values into its
   allocated firmware slots. Tests cover all 10,000 legal value/depth pairs,
   repeated slots, unused slots, invalid ownership, and failure atomicity.
2. Reuse `CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData` for the
   existing `M7913` per-slot values and pass them as phase-two branch flags.
   Confirm the same coherent map is used by both snapshot inputs.
3. Implement and test the now-traced `F_EC17`/`F_EC77`/`F_ECFE`/
   `F_ED1E` state construction for `M775B`, `M775C`, and `M7753`, including
   the 60-tick refresh and the eight physical-slot assignment flags. Model the
   confirmed `M776B & 2` / `M7767` CMI refresh gating separately. Keep the
   `M776D` controller mapping unresolved until its incoming event index and
   initialization source are independently identified.
4. Derive `M7853` and `M78A3` using the actual 4-operator by 8-slot
   indexing and the existing voice/register-level calculations.
5. Only after the remaining adapter inputs have complete independent tests,
   copy the minimal snapshot under the engine lock, run the pure calculation
   outside the lock, and publish/apply the returned ordered writes through a
   bounded owner path.

Reference source: `raybellis/TX81Z/hi.asm`, inspected at commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad` (notably `F_9306`,
`HI_CALL_0F`, `F_A100`, `F_A110`, `F_9D68`, `F_A68F`,
`F_A155`, `F_AB9E`, and the `M7753` writer path).


## Pure upstream effect-state model added

`CTX81ZDelayEffectState` now models the traced upstream calculation without
claiming to implement the firmware scheduler or hardware path:

- `Refresh` reproduces the 60-enabled-tick `F_EC17` counter, maximum
  active-slot `INST_VOLUME` selection, the `D_A82B` inverse lookup,
  the 256-byte `D_EF41` curve, and the `M775C` rate scaling.
- `ApplyNoteEvent` models the shared first-note gate in `F_EC77`, the
  note-versus-velocity source selection, the centered high-rate modulation,
  and the `F_ED1E` writeback to active `M7753` entries in scan order.
- `ApplyAlternateEvent` is the separate `F_ECFE` alternate-input path.
- `EndNoteEvent` models the corresponding `F_ECDD` shared modulation
  counter decrement.

This is a pure state helper. The caller still must provide the exact
`M775D` slot flags, `INST_VOLUME` snapshot, event source, and correct
firmware call cadence. No live engine connection has been made. The tests
exercise periodic refresh, shared event gating, part selection, and the
alternate-path enable conditions. These tests are host-side only.


## Voice-derived inputs: M7853 and M78A3

The upstream HI-bank source was re-audited at commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`.

### M7853: per-slot/operator voice scale

`F_9D68` is part of the normal voice-parameter preparation sequence
(`HI_CALL_05` dispatches it across the eight firmware slots).
It calls `F_99EF` to resolve the voice selected for the current firmware slot, reads voice
byte offset `$07`, and maps that byte through the eight-entry table
`D_9D89 = {00,25,49,6E,92,B7,DB,FF}`. The resulting value is written to
all four operator entries for that firmware slot in `M7853`. In the host
voice model, VCED byte `$07` is `TOperator.EGBiasSensitivity`. The pure
`BuildVoiceScaleTable` helper reproduces the 32-byte expansion and rejects
out-of-range scale selectors without partially changing its output.

The table index is the raw value of voice byte `$07`; this is a bounded
eight-value lookup, not a continuous scale. The 32-byte table layout is
four operator-major blocks of eight firmware slots, with the index
calculated as `M006F * 8 + M0076` (operator * 8 + slot). The phase-two loop's
`group * 8 + operator + halfOffset` addressing is the same physical
layout: group is the operator block and operator is the slot position
within the selected four-slot half. This is selected-voice state, not an
EFG parameter and not a value to add to the tuning INI.

### M78A3: per-note base operator output

`M78A3` is not populated by the Delay table refresh. Its writer is in
`F_A155`, the operator-level calculation path. For each of four operators,
that routine combines the operator enable state, note/key-level adjustment
(`M7943`, `M791B`, and the note/operator lookup path), and the prepared
per-operator level terms in `M78D3` with the source note's mapped key
value (`M00F0`), not MIDI velocity. The resulting saturated byte is stored in the corresponding
`M78A3` slot.

The same routine then adds the corresponding `M7873` dynamic Delay
contribution (unless the base has reached the `$FF` sentinel), saturates,
halves the result, and writes the OPZ output register. This confirms the
semantic role of `M78A3`: it is the per-note, per-operator base level
immediately before the dynamic Delay contribution, not a static voice
parameter and not an independent EFG setting.

### Note-specific F_A155 calculation

The snapshot now exposes `CTX81ZDelayVoiceSnapshot::CalculateNoteSlot`,
a pure per-note calculation for one firmware slot. Its `firmwareSlot` argument
is the resolved `M0084` value after `F_A354`, not necessarily the incoming
`M0053 >> 1` slot. `F_A354` consults `M7846`; when the slot selects LFO 1 or 2
and the corresponding `M7850`/`M7851` source slot is valid, it redirects the
operator calculation to that shared source slot. The pure helper
`ResolveF_A354Slot` now models that selection directly from the eight
`M7846` values and the two `M7850`/`M7851` source-slot values. A
negative (sign-bit-set) source falls back to the original slot; a
nonnegative source is validated as a physical slot. The caller still
supplies this runtime state explicitly because the performance snapshot
does not yet own a proven builder for those three arrays. The note
calculation consumes the resolved slot. It resolves
`M00F0` from the source MIDI note through the exact
`D_VELOCITY_MAP`, passes the firmware note argument
`NOTE_NUMBER - 0x0D`, combines it with the slot's `M791B`, and applies
the `D_A2F0` note-index conversion before selecting the 29-entry
`M7943` curve.

A source audit of `F_A155` established an important distinction between
its operator indices:

- The four-operator loop index (`M0085`) addresses `M78D3`,
  `M78A3`, and `M7873` as `loopOperator * 8 + firmwareSlot`.
- `D_OPERATOR_MAP = {3,1,2,0}` remaps that loop index when reading
  `OP_ENABLE` and when selecting the operator curve inside `M7943`.
- The final output register address is
  `0x60 + loopOperator * 8 + firmwareSlot`.

The helper therefore accepts an explicit `operatorEnableMask`. Its bits
represent the low-bit state of `OP_ENABLE[0..3]` in the remapped
operator order. The firmware initializes all four enable bytes to one,
but its later editor state can change them. The host's current algorithm
and operator-enable state have not yet been proven equivalent, so this mask
is caller-supplied rather than inferred.

For each operator the result exposes the pre-dynamic `M78A3` byte, the
note-curve index, the output register address, and the final level byte.
Disabled operators reproduce the firmware's `$FF` sentinel and skip the
`M7873` addition. Enabled operators add the supplied dynamic-table byte
with saturation, then shift right once exactly as in `F_A155`.

This calculation remains standalone: it performs no OPZ writes and is not
connected to the live Delay voice path. Host tests cover operator remapping,
enable-mask behavior, note mapping, output addressing, dynamic addition,
sentinel handling, and failure atomicity. The operator-enable mask's
runtime source and equivalence to host voice/algorithm state remain open.

### Integration boundary

The current host Delay model correctly consumes a snapshot of `M7853`
and `M78A3`, but the host engine does not yet expose a proven one-to-one
snapshot corresponding to these firmware RAM arrays. In particular,
mapping the `F_A155` intermediate arrays (`M78D3`, `M7943`,
`M791B`, and the selected voice/operator state) to the current host
operator-level pipeline still needs a source-to-host audit. Do not synthesize
these arrays from similarly named host values or connect the Delay model
until that mapping is established.

No hardware or audible-output validation is implied by this source analysis.


### Host operator-level comparison (not yet an equivalent mapping)

The current host path in `CTX81ZOPZDriver::CalculateTotalLevel` computes
an attenuation from output level, algorithm/carrier offset, a 17-anchor
velocity-sensitivity approximation, and an interpolated key-level-scaling
approximation. It then combines this with part volume before writing the
operator level register.

That is not yet demonstrated to be arithmetically equivalent to firmware
`F_A155`. The firmware path uses prepared per-slot arrays
(`M78D3`, `M7943`, `M791B`, and related state), performs fixed-width
multiply-high and saturation operations, and stores an intermediate in
`M78A3` before adding `M7873`. The host path currently writes a final
operator level directly and does not retain a proven equivalent of the
firmware's pre-dynamic intermediate.

Consequently, the safe next step is a separate firmware-equivalent
operator-level calculation model with explicit inputs and arithmetic tests,
then a deliberate comparison against the host driver. Reusing
`CalculateTotalLevel` output as `M78A3` would collapse distinct stages
and risks double-applying or omitting part-volume, velocity, key-scaling,
and Delay contributions.


### M78D3 preparation

The source writer is `F_9FEC`, dispatched alongside the other voice
preparation routines. It resolves the current firmware slot's selected voice via
`F_99EF` and reads voice byte offset `$09`. For a nonzero byte (v),
it prepares two per-slot/per-operator terms. VCED byte `$09` maps to
`TOperator.KeyVelocitySensitivity`; `BuildM78D3Terms` models both 32-byte
halves and the firmware's special zero handling:

- coefficient byte: low byte of (v * 0x20), stored at
  `M78D3[slot + 0x20]`;
- base byte: `~((2 * v) | 0xF0)`, stored at `M78D3[slot]`.

For a zero voice byte, both terms are zero. The 32 slots are indexed as
`operator * 8 + firmwareSlot`, matching the `M006F * 8 + M0076`
address calculation. In `F_A155`, the coefficient is multiplied by `M00F0`,
the high byte of that product is added to the base with saturation, and
the result is then combined with the separately calculated
`M7943` note/operator term before being stored in `M78A3` at the same
operator-major slot index.

This narrows the missing host mapping: the two `M78D3` terms originate
from voice byte `$09`, but the firmware's `M00F0` runtime multiplier
and the note/operator term still need independent host-source mapping.
The voice byte `$07` scale feeding `M7853` is a separate input.


### M00F0 runtime multiplier

The note-start path loads `M00F1` from `D_VELOCITY_MAP` using the
source `NOTE_NUMBER` as its index. The Delay setup routine also uses
this same table entry when calculating the initial internal echo-level
accumulator. In the OPZ update path, `F_83C0` copies `M00F1` into
`M00F0` immediately before calling `F_A155`, passing
`NOTE_NUMBER - 0x0D` as the note argument.

Therefore, in this path, `M00F0` is the source note's firmware
key-map value, not raw MIDI velocity. This is a crucial distinction for
the host mapping: the firmware combines the `M78D3` coefficient with
the source note's mapped key value, while the separately calculated
note/operator adjustment is based on the shifted note and operator
state. The existing exact 128-entry `D_VELOCITY_MAP` transcription
and its regression comparison are the reference for this multiplier.


### M791B: per-firmware-slot note offset

`F_A01B` prepares the note offset from the selected VCED byte at offset
`$3E` (`TGlobal.Transpose`), subtracting `0x18`. In performance-edit mode
(`M7772 & 4`), when the current firmware slot's `M793B` selector is
nonnegative, it adds the slot's performance-edit byte
`PFM_EDIT_BUF[slot * 12 + 7] - 24`. The result is copied to the allocated
firmware slots through `F_9AD2`, which writes the same value for the
current part's `M00F6` slot count. `CalculateNoteShift` models the
8-bit subtract/add behavior, including the performance-edit and negative
selector gates.

During `F_A155`, the slot's `M791B` byte is added to the incoming note
argument. The note argument on the Delay OPZ path is
`NOTE_NUMBER - 0x0D`, supplied by `F_83C0`. The firmware then uses
signed `BLT` and unsigned `CMPB #$60` branches to fold the byte by
octaves into 0..95. The new
`NormalizeNoteForAdjustment` helper models the processor's signed
overflow behavior for all 8-bit input pairs; the corresponding index helper
then performs the `D_A2F0` lookup and 29-entry curve-index conversion.
The 65,536 possible byte pairs are covered by an exhaustive host test.

### M7943: exact 29-step note/operator curve

`F_9F00` prepares one 29-byte curve for each of four logical operator
indices and eight firmware slots. The address is
`M7943 + slot * 0x74 + operator * 0x1D`; this is firmware-slot-major,
with four consecutive 29-byte operator curves inside each 0x74-byte
slot block.

For each firmware-slot/operator pair:

1. The selected VCED byte at offset `$05` (`TOperator.LevelScaling`) is passed through
   `MUL_660` to form `M007C` (the same multiply-by-`0xA5`, shift-left
   twice scaling implemented by `ScaleVcedParameter`).
2. The selected VCED byte at offset `$0A` (`TOperator.OutputLevel`) is mapped by `F_9FD9`.
   Values below 20 use `D_9FA8`; values 20..99 map to `99 - value`.
   This is implemented by `MapVoiceOutputLevel`.
3. `M007D` is formed from that mapped level and
   `M7913[slot] & 7`, with a logical operator-index-dependent offset:
   selector 0..3 doubles the mapped level, except logical operator 3
   takes the special-override branch; selector 4 adds 8 for operators
   2/3; selectors 5/6 add 13 for operators 1..3; selector 7 adds 16
   for all operators. The latter offset branches perform the firmware's
   signed-byte clamp to 0x7F before doubling. If the special branch is
   taken and performance-edit mode is active, the part assignment is
   present and `M793B[slot]` is negative, the final base is forced to
   0xFF. This logic is implemented by
   `CalculateNoteAdjustmentBase`.
4. Each entry is
   `min(0xFF, high(D_9FBC[index] * M007C) + M007D)`, for indices 0..28.
   `BuildNoteAdjustmentTable` implements the exact 29-byte curve. The composed
`BuildM7943Table` helper builds all 32 slot/operator curves into the firmware's
928-byte slot-major memory image, preserving the distinction between its
operator-major voice input arrays and slot-major destination layout.

`F_A155` selects the curve entry by adding the slot's `M791B` note
shift to the incoming note, folding by octaves into the firmware's
0..0x5F note domain, mapping through `D_A2F0`, subtracting 0x0E,
clamping to 0..0x70, and dividing by four. The resulting index is 0..28. `CalculateNoteAdjustmentIndex`
models the 96-entry `D_A2F0` lookup and the subtract/clamp/divide
sequence for an already normalized note value. The octave-folding of the
incoming note plus `M791B` remains a separate input-normalization step
because its exact signed-branch behavior depends on the raw 8-bit sum.
The chosen `M7943` value is then added, with saturation, after the
`M78D3` base-plus-key-map product. Its table address is
`slot * 0x74 + operator * 0x1D`, intentionally different from the
operator-major eight-slot indexing used by `M7853`, `M78D3`, and
`M78A3`. The helper `GetNoteAdjustmentTableOffset` exposes this
firmware address calculation.

The pure helpers now model M7853, M78D3, M791B note folding and M7943
curve preparation from explicit firmware inputs. The live adapter still needs to supply the
selected firmware slot's resolved VCED offsets, `M7913`, `M7933`, `M793B`, and the
performance-edit flag from the correct host state. This is not yet a
claim that the host's current `CalculateTotalLevel` is equivalent.

### M7836 and M781E: per-slot note-history inputs

The firmware RAM map and all direct references confirm that `M7836` is a
16-byte array of eight 16-bit entries, indexed by physical OPZ slot.
`F_8525` initializes an entry to `$3FFF` when the slot's routing and
voice-state conditions require initialization. The routine also
initializes slot zero's entry through its common tail. This is not a
four-entry or byte-sized note cache.

`F_AAF7` is called from the alternating CMI service path (the branch
selected when the toggled `M006D` phase is negative). It iterates all
eight physical slots. Slot zero is always processed; for slots one
through seven, processing is conditional on the low two bits of
`M7846[slot]` being `3`. For each processed slot it adds the
corresponding 16-bit `M781E[slot]` value to `M7836[slot]` and writes
the updated word back. It then derives the slot's signed/scaled
contribution using `M7D73` and `M77A6`, storing the result in
`M77B6[slot]`. The slot-zero intermediate is also copied to `M776A`.
Slots excluded by the routing condition have their `M77B6` result
cleared; their `M7836` word is not advanced by this routine.

The audited writer for `M781E` is `F_9B02`. It resolves the physical
slot's routing byte through `M7846`. The low two bits select whether the
voice-specific OPZ write is needed; bits 2..4 identify the performance
instrument index passed to `GET_VOICE_PTR_A`. It reads that instrument
voice's byte at offset `$36`, applies `MUL_660`, and, except for the voice
special case identified by byte `$3B == 3`, applies the `D_A82B` lookup
and complement. It stores the resulting 16-bit table value from `D_9B6D`
into `M781E[slot]`. `M0076` remains the physical destination slot index.
Thus `M781E` is a voice-derived per-slot increment, not a raw MIDI note.

The Delay source path `F_ECFE` subsequently consumes the first byte
of `M7836` (slot zero's word), subtracts `$3F`, and performs its
signed conversion before passing the result into `F_ED1E`. This means
the host equivalent must preserve the 16-bit slot-zero history and its
firmware update ordering; deriving the input from the current MIDI note
alone is not equivalent.

Host integration remains intentionally deferred. A correct implementation
needs a per-chip eight-slot history image, the exact selected-voice-derived
`M781E` values, and serialization of the CMI update with the Delay
refresh path. It must also preserve the firmware routing gate for slots
one through seven and the special slot-zero behavior.


### M7836 update cadence and initialization gates

The call site is significant: `F_AAF7` is not run on every CMI. The
CMI handler toggles `M006D` first and calls `F_AAF7` only on the negative
phase branch. The other phase performs the Delay refresh/countdown logic.
Consequently, the per-slot history accumulator advances at the alternating
CMI service cadence, independently of whether a Delay refresh is due on that
same interrupt. A host implementation must not advance `M7836` from every
audio block or every CMI callback.

The `F_AAF7` loop's exact gate is also asymmetric: slot zero always enters
the accumulator path; slots one through seven enter it only when
`(M7846[slot] & 3) == 3`. For every other slot, the routine clears that
slot's `M77B6` derived contribution but leaves its 16-bit `M7836` history
untouched. The slot-zero result is copied to `M776A` before the later
`M7D73`/`M77A6` scaling. These are separate state transitions and should
remain separately testable in a host model.

The initialization routine `F_8525` has additional routing-dependent
behavior; it is not a blanket reset of all eight histories. For routing value
1 or 2, it checks the corresponding shared LFO owner (`M7850` or
`M7851`) and the per-slot `M782E` state before issuing the associated OPZ
command. Other routing values initialize that slot's `M7836` word to
`$3FFF` only when its `M782E` state is nonzero. A common tail separately
initializes slot zero when `M782E[0]` is nonzero. Preserve this conditional
initialization rather than zeroing histories on every note allocation.

Finally, `F_9B02` is one of the per-slot voice-preparation routines run by
the firmware's voice setup dispatcher. Its `M0076` index walks the physical
slot list, while `M007B` controls the number of slot entries processed.
For a routed slot (low routing bits neither 0 nor 3), the high selector bits
of `M7846` resolve the performance instrument index, not a physical slot.
The routine derives `M781E` from that instrument voice's byte `$36`, the
special-case byte `$3B`, and the fixed `D_A82B`/`D_9B6D` tables. Unrouted
or shared-routing slots skip the voice-specific OPZ write but still receive
the table-derived `M781E` value from the routine's common tail. The host
adapter must therefore keep the instrument-indexed voice image separate
from the physical destination-slot tables.


### Host model for the M7836 accumulator

`src/tx81zdelaynotehistory.h` now provides a small per-chip state model for
the part of `F_AAF7` that updates `M7836`. It accepts one coherent
eight-slot routing/increment snapshot, always advances slot zero, advances
other slots only when their low routing bits equal 3, and preserves 16-bit
wraparound. It reports the processed-slot mask so a future adapter can keep
the derived `M77B6` stage aligned with the exact slots whose histories were
updated.

The model also exposes the conditional `$3FFF` slot initialization used by
`F_8525`; the caller must supply the already-resolved `M782E` condition.
Host tests cover slot gating, slot-zero behavior, wraparound, repeated
advances, conditional initialization, and failure atomicity. This helper does
not yet model the signed/scaled `M77B6` calculation, OPZ writes, CMI phase
scheduling, or the live engine's per-chip snapshot. It is a tested primitive,
not a claim of complete Delay equivalence.


### M77B6 derived contribution arithmetic

The remaining arithmetic in `F_AAF7` is now represented by
`CTX81ZDelayNoteHistory::CalculateContributions`. It consumes the already
updated M7836 history plus per-slot `M7D73[slot]`,
`M7D73[slot + 8]`, and `M77A6[slot]` snapshots (specifically the high byte of each 16-bit M77A6 word, which the 6800-family `LDAB ,X` instruction reads). It models the 16-bit
history left shift and carry-dependent high-byte complement, captures the
slot-zero intermediate as `M776A`, performs the 8-bit M7D73 sum and its
carry saturation, then follows the firmware's two MUL stages and signed
complement/two's-complement path. The final low product byte is sign-extended
to the 16-bit `M77B6` entry. Slots excluded by the routing gate are cleared.

One subtlety is retained literally: the firmware tests the 8-bit M7D73 sum
for zero before checking carry. Therefore a mathematical sum of 256 wraps to
zero and takes the zero-contribution branch; sums from 257 upward saturate
to 255. This is not equivalent to a conventional saturating-add helper.

Tests now exercise the intermediate capture, routing clears, zero-sum wrap,
signed output, and invalid-argument failure atomicity. The arithmetic helper
still depends on caller-supplied coherent snapshots; it does not resolve
M7D73/M77A6 from engine state or schedule the alternating CMI phase.


### M77A6 producer and alternating-phase dependency

The M77A6 input is not a static voice parameter. In the CMI handler,
`F_A64D` runs on the phase opposite `F_AAF7`. For each of the eight
physical slots it adds the slot's M780E word to M7796, saturating M7796 at
`$FFFF`. If the resulting M7796 word is `$FFFF`, the following
`ADDD #1` wraps to zero and triggers a second accumulation: M780E is added
to M77A6, also saturating at `$FFFF`. This makes M77A6 a per-slot,
16-bit overflow-stage accumulator. `F_AAF7` reads its high byte with
`LDAB ,X` and uses that byte as the first MUL operand.

The two alternating CMI phases therefore form a coupled update sequence:
`F_A64D` advances M7796/M77A6 on one phase, while `F_AAF7` advances
M7836 and calculates M77B6 on the other. A faithful host adapter must preserve
that ordering and snapshot M77A6 after the preceding F_A64D phase; a stale
or independently reconstructed M77A6 value changes the M77B6 result. The
current contribution helper accepts the high-byte-bearing 16-bit M77A6
snapshot but intentionally does not yet own the M7796/M77A6 accumulator.


### Host model for the M7796/M77A6 phase

`src/tx81zdelayaccumulator.h` now models the other half of the alternating
CMI update. For each physical slot it adds M780E to M7796 with unsigned
16-bit saturation. When the stored M7796 reaches exactly `$FFFF`, it also
adds M780E to M77A6 with the same saturation rule. This includes the exact
non-overflow sum `$FFFF`, because the firmware's subsequent `ADDD #1`
sets the zero condition for that value just as it does for a saturated
result. Once M7796 remains at `$FFFF`, M77A6 continues accumulating on each
F_A64D phase.

The model is deliberately independent of the M7836/F_AAF7 history class.
A future per-chip scheduler must invoke the two models on their respective
alternating CMI phases, with a coherent M780E image. Tests cover the exact
threshold, both saturation stages, repeated updates after threshold, and
failure atomicity. No live engine wiring is added.



### M780E producer: voice byte $37 and F_9CF5

The firmware's voice-preparation dispatcher invokes `F_9C35` as part of
the same per-slot setup sequence that invokes `F_9B02`. `F_9C35`
starts with parameter offset `$37` and calls `F_A121` to resolve that
parameter in the current performance part's VCED image. The enclosing
`F_9306` dispatcher supplies the active-part slot count from `M00F6`,
advances the VCED offset in `M0074` by 110 bytes per part, and maintains
`M0076` as the physical-slot index across the eight-slot pass. For each
physical slot, `F_9C35` applies the routing selector in `M7846`: when the
slot is routed to a distinct performance instrument, the high selector bits
resolve that instrument voice through `GET_VOICE_PTR_A`; otherwise the
current part's voice pointer is retained. It then calls `F_9CF5` and stores the returned 16-bit value
into `M780E[slot]`.

`F_9CF5` converts the selected voice's byte at offset `$37` into a
16-bit value. Its operations are literal: calculate `$63 - voice[$37]`,
derive a shift count from bits 4–6 of that difference, retain the low
nibble, OR it with `$10`, shift the resulting 16-bit quantity left once,
then logically shift right by the derived count. The output is therefore
a nonlinear fixed-point increment derived from the voice's parameter
`$37`, not a note number and not a value to be recomputed from MIDI
pitch at note-on.

This completes the immediate producer chain for the accumulator input:
`F_9C35 -> F_9CF5 -> M780E[physical slot]`, followed by
`F_A64D` consuming that per-slot word on its CMI phase. The slot iteration is supplied by `F_9306`/`M0076`; the selected voice
pointer is governed by the physical-slot routing map in `M7846`. A host adapter
must therefore resolve the same per-slot voice image used by the firmware
and calculate the fixed-point value from that image's byte `$37`.

The source audit establishes the producer and arithmetic, but does not yet
establish when the firmware refreshes this value relative to every possible
voice edit or live parameter change. Keep the model input explicit until
the voice-preparation dispatcher and edit/update paths are mapped. No
engine integration is implied by this documentation update.


### Voice-preparation refresh lifecycle for M780E

The call-site audit shows two confirmed refresh contexts for `F_9C35`.
The full voice-preparation sequence in `HI_CALL_05` invokes
`F_9B02` and then `F_9C35` through the `F_92E3` eight-slot
dispatcher. The voice-edit command path `C_C18F` likewise runs
`F_9A87`, `F_9B02`, and `F_9C35` in sequence before returning
through `C_C1D8`. Thus M780E is refreshed during full voice setup and
during this specific voice-edit refresh path; it is not recalculated by
every individual parameter update.

The source also contains partial-update paths that deliberately omit
`F_9C35`. For example, `F_95E5` refreshes `F_9A41` and
`F_9F00`, while `COPY_OPERATOR_EG` refreshes operator envelope-related
tables. These paths do not touch M780E. This is consistent with M780E
depending specifically on VCED byte `$37`, but the full set of edit
commands capable of changing that byte still needs to be traced before
the host decides which UI/SysEx mutations must invalidate the cached
per-slot increment.

Practical integration constraint: calculate or refresh the M780E image
when the selected voice is prepared, and when a change to that voice's
parameter `$37` is committed through a path equivalent to the firmware's
full voice refresh. Do not blindly recalculate M780E for unrelated
operator-envelope or effect edits. Until the host edit/invalidation paths
are mapped, retain explicit M780E inputs in the accumulator model rather
than coupling it to a broad "patch changed" notification.


## M780E invalidation: host edit-path audit (2026-12-31)

The source mapping for the input to `F_9CF5` is now explicit:

- The assembly reads VCED byte offset `$37` (decimal 55).
- In the host's 128-byte VMEM layout, `m_Data[55]` is
  `BreathPitchBias`. `CTX81ZVoice::GetGlobalParameters` exposes it
  as `TGlobal::BreathPitchBias`; `ExportVCED` places it at VCED byte 55.
- `CTX81ZVoice::SetGlobalParameter(23, value)` writes `m_Data[55]`.
  The accepted range is 0..99. This is the direct UI/editor setter that
  can alter the M780E source without replacing the whole voice.

The engine paths have different scope and must not be conflated:

- `SetVoiceGlobalParameter(part, 23, value)` edits the shared stored
  voice selected by that performance part and ends notes for that voice.
  If multiple parts select the same stored voice, all of them observe the
  changed source byte.
- `LoadVoiceEdit` and `LoadVoiceEditWithReset` replace only the global
  edit buffer. They do not, by themselves, replace a performance part's
  stored voice or its live instrument snapshot.
- `StoreEditBufferVoice` copies the edit buffer into a stored voice-bank
  entry. This can change the source for every performance part targeting
  that entry; the edit buffer's previous value is not itself a live part
  voice.
- `ProgramChangeCommonVoiceTarget` changes the global edit buffer only;
  it does not change PCED performance-part voice targets.
- `SetLiveInstrumentVoice` changes a live single-mode instrument snapshot.
  `RefreshLiveInstrumentVoicesFromPerformance` replaces the live
  instrument snapshots from the current PCED part voice targets.
- Performance part voice-target changes and voice-bank/bulk loads must be
  treated as source-identity changes, not just byte-55 parameter edits.

Therefore a correct M780E cache key needs both the selected voice identity
(or the live single-mode instrument identity) and the current byte-55 value.
A byte-55 edit invalidates every physical firmware slot routed to a part
using the changed shared voice. A voice-target change invalidates the
affected part's slots even when the new voice happens to have the same
byte-55 value. In single mode, a live-instrument replacement invalidates
the slots mapped to that instrument. Unrelated ACED/ACED2/ACED3 edits,
operator edits, voice-name edits, and changes to other global parameters
do not alter this particular M780E input.

This is an invalidation analysis, not a live implementation. The host still
needs one authoritative mapping from current firmware physical slots to
their selected voice images, including single-mode's one-/two-instrument
override. Do not calculate M780E from the edit buffer unless the firmware
slot resolver actually selects that buffer for the active mode. Bulk SysEx
receiver dispatch and all voice-bank load call sites must be audited before
connecting the helper to live refresh scheduling.

## Performance and SysEx source-identity paths (continued audit)

The engine's public mutation paths confirm these additional distinctions:

- `SetPart` changes the current PCED part's voice target when the target
  fields differ. It releases that part's sounding notes, but does not
  rebuild the separate single-mode live-instrument snapshots.
- `ProgramChangeVoiceTarget` and `ProgramChangeChannel` update current
  performance part voice targets. `ProgramChangeIndividualChannel`
  applies the corresponding target change to matching active parts (subject
  to assign-mode handling). Each is a performance-mode source-identity
  change for the affected parts.
- `SetVoiceGlobalParameter(part, 23, value)` writes the stored voice-bank
  entry, so its effect is shared by every part pointing at that entry.
- `LoadVoiceBank` replaces every stored voice in one bank and clears active
  slots. It does not itself refresh the separate live-instrument snapshots.
- `LoadPerformanceBank` only replaces the stored PMEM bank. The current
  performance is changed separately by `SetPerformance`; loading a bank
  alone is not proof that the active slot-to-voice map changed.
- `LoadVoiceEdit`/additional edit loads update the edit buffer. The edit
  buffer becomes a stored voice only through `StoreEditBufferVoice`.

The generic `tx81zsysex.cpp` layer parses and validates messages into
typed payloads; the state-changing effects occur in engine methods. The
repository audit therefore needs to include the caller/receiver that maps
parsed payload types to these engine methods. The core engine API has no
single universal “voice changed” event today.

### Consequence for a safe refresh adapter

A future adapter should receive explicit change notifications with scope:
(1) stored voice entry replaced/edited, (2) performance part target changed,
(3) live single-mode instrument replaced, and (4) active mode/performance
changed. It should then resolve physical slots using the firmware OPZ
register map and the exact voice source selected by that mode. It must not
treat an edit-buffer load as an active voice change, nor assume a stored
voice-bank load also updates live single-mode snapshots.

No production M780E cache or audio-path wiring is introduced by this audit.


## MIDI SysEx receive and engine dispatch (2026-12-31)

The TX81Z SysEx path is present; it is not routed through the UI. The
receive path is:

1. USB, serial, AppleMIDI/RTP-MIDI, and UDP-MIDI device handlers deliver
   complete MIDI messages to `CMIDIDevice::MIDIMessageHandler`.
   The UDP/RTP device callbacks call that same handler directly; the
   transport layer does not interpret TX81Z payloads.
2. For a message beginning with `F0`, `MIDIMessageHandler` takes the
   SysEx branch and iterates the configured tone generators. For a TX81Z
   instance, routing is checked with `IsTX81ZSysExChannel`, which uses
   that instance's Yamaha Basic Receive Channel rather than the generic
   MiniDexed channel map.
3. The generic TX816/TX216 seven-byte parameter message is handled in
   `mididevice.cpp`. Other TX81Z messages reach
   `CMIDIDevice::HandleSystemExclusive`, which calls
   `CMiniDexed::checkSystemExclusive`.
4. `checkSystemExclusive` performs the Yamaha message parsing in
   `CTX81ZSysEx` and then calls the matching engine or per-TG state
   method. This is the actual bridge from MIDI reception to the typed
   SysEx parser and engine mutation APIs.

The currently confirmed dispatch includes:

- Effect Parameter Change -> `SetEffectParameter` (only if that effect
  memory has already been loaded).
- System Parameter Change -> runtime TX81Z system-parameter state; these
  short messages are accepted even when bulk SysEx reception is disabled.
- System Setup -> `ApplySystemSetup` and the corresponding per-TG
  receive/transmit/controller flags.
- Program Change Table (S1) -> the per-TG
  `TProgramChangeTable` object.
- EFG1..EFG4 effect bulk data -> `LoadEffectGroup`.
- User microtuning octave/full dumps -> per-TG retained microtuning data.
  The source explicitly notes that this data is not yet applied to note
  pitch.
- VMEM voice bank -> `LoadVoiceBank`; the receiver assigns the next
  internal voice-bank slot using `m_nTX81ZBankSlot[t]++` modulo the
  engine bank count.
- PMEM performance bank -> `LoadPerformanceBank`.
- Performance edit -> `LoadPerformanceEdit`.
- VCED, ACED, ACED2 and ACED3 -> the corresponding edit-buffer load
  methods, with VCED/ACED/ACED2 sequencing handled by
  `TVoiceEditSequence`.

Important scope limitations remain visible in the implementation:

- A five-byte Yamaha voice dump request is answered through
  `getSysExVoiceDump`. The corresponding five-byte bank dump request
  is explicitly logged as not implemented.
- A received VMEM bank is loaded into the next internal bank slot; this
  dispatch does not itself establish which bank the user intended to
  replace. Verify the bank-slot selection protocol before treating this
  as fully compatible bank addressing.
- Loading PMEM replaces the stored performance-bank contents; it does not
  itself select or activate a performance. Activation is a separate
  `SetPerformance` operation.
- VCED/ACED-family dumps update the edit buffer. They do not automatically
  store that edit buffer into a performance part's voice-bank entry.
- User microtuning dumps are retained but not yet connected to note pitch.
- The outer MIDI handler requires a minimum SysEx length of three bytes
  before reading the Yamaha device/channel byte. The transport callbacks
  shown above pass messages to the handler; a separate end-to-end test
  should still verify SysEx packet reassembly for each physical/virtual
  transport and large bulk dumps.

This confirms that SysEx dispatch is implemented for the listed message
families. It does not prove complete TX81Z/DX11 protocol coverage or
real-device interoperability. For M780E work, the relevant distinction is
that a received VMEM dump changes stored voice-bank entries, while VCED
and ACED-family messages change the edit buffer. The subsequent store,
performance-target, and live-instrument refresh paths must remain explicit
when invalidating the per-slot M780E source cache.

## Transport SysEx framing audit (2026-12-31)

The serial UART parser had a concrete boundary defect. It appended each byte
with a post-increment and only then tested whether the message had reached
`MAX_MIDI_MESSAGE`. A message that filled the 4104-byte buffer could
therefore write one byte past `m_SerialMessage`. The parser now checks
capacity before writing, drops an overlength SysEx through its terminating
`F7` (or a fresh `F0`), and still dispatches System Real-Time bytes
immediately while a SysEx is in progress. A non-realtime status other than
`F7` aborts the current serial SysEx. This is a bounds-safety correction;
it does not increase the supported maximum message size.

The AppleMIDI/RTP-MIDI parser recognizes first, middle, last, and
cancelled segmented SysEx packets. The initial implementation stripped
markers and forwarded each fragment separately, which could not satisfy
the common MIDI handler's complete-message contract. This was corrected
on 2026-12-31 with a bounded per-device reassembler; see the later
"RTP-MIDI segmented SysEx reassembly" section for framing details and test
coverage. Network interoperability and large-dump behavior still require
real RTP-MIDI endpoint testing.

The RTP-MIDI socket receive buffer is also finite
(`FRAME_BUFFER_SIZE`); packet-level size limits and the maximum legal
SysEx payload need a dedicated test. This audit does not change the network
transport implementation.

The USB MIDI path still needs a separate check of its USB-MIDI event packet
handling and SysEx continuation semantics. Do not infer transport parity
from the shared `MIDIMessageHandler` alone.

## USB host MIDI SysEx assembly audit (2026-12-31)

USB host MIDI input is handled by `CMIDIKeyboard::USBMIDIMessageHandler`
in `midikeyboard.cpp`; the USB gadget class is a separate device-mode
feature and is not the host-input path.

The previous host parser had two correctness gaps:

- The first USB event of a SysEx was copied wholesale without checking for
  `F7`. A complete short SysEx contained entirely in that first event
  could remain buffered and never be dispatched.
- On buffer exhaustion it reset the length and ignored only the remainder
  of the current USB event. Continuation events could then be mistaken for
  ordinary MIDI messages instead of being discarded through the end of the
  oversized SysEx.

The parser now processes the first and continuation events through one
bounded byte-state machine. It dispatches a complete message as soon as
`F7` arrives (including when start and end occur in the same event),
passes System Real-Time bytes immediately, aborts on an unexpected
non-realtime status, and discards an oversized message until `F7` or a
fresh `F0` restores synchronization. The buffer is checked before every
write.

This change is not yet covered by a dedicated host unit test because the
USB keyboard class depends on Circle's USB device interfaces. The CI host
suite does not establish USB packet-level correctness. A follow-up should
extract the byte assembler into a Circle-independent helper and test
single-event completion, multi-event completion, interleaved real-time
bytes, abort/resynchronization, exact-capacity messages, and oversized
messages.

The RTP-MIDI parser's middle-fragment length over-read was fixed by
centralizing segment decoding and passing exact payload bounds to the
reassembler. Host tests now exercise the decoded first/middle/last payload
lengths as well as the bounded reconstruction state machine. Real network
endpoint interoperability and maximum-size dump tests remain outstanding.

## USB MIDI SysEx assembler extraction and host tests (2026-12-31)

The USB host MIDI parser now delegates SysEx stream assembly to
`src/usbmidisysexassembler.h`, a Circle-independent bounded helper. The
keyboard class still forwards ordinary non-SysEx USB MIDI packets through
the existing common MIDI handler; while a SysEx stream is active, the helper
assembles it and sends completed SysEx and interleaved System Real-Time
messages through that same handler.

The standalone host test covers a complete SysEx within one packet,
multi-packet completion, real-time interleaving, ordinary packet pass-through,
exact-capacity completion, overflow discard and recovery, and malformed
status-byte abort followed by a fresh SysEx. These tests are included in
the aggregate host runner. The helper has no timeout because the USB callback
interface currently provides no reliable per-stream timing contract here.
The assembler is explicitly reset by the USB device-removed callback so a
partial or discarded message cannot leak across unplug/replug. RTP-MIDI fragment reassembly is now implemented and has separate host tests.

## RTP-MIDI segmented SysEx reassembly (2026-12-31)

The AppleMIDI parser now distinguishes complete SysEx messages from first,
middle, last, and cancelled RTP-MIDI SysEx segments. It passes only segment
payload bytes to the handler: first retains the initial F0 but removes its
segment-ending F0 marker; middle removes both F7/F0 delimiters; last removes
the leading F7 marker and lets the reassembler append the final F7. This also
fixes the previous middle-fragment callback length, which included two bytes
outside the fragment payload.

`CAppleMIDISysExReassembler` owns bounded per-message state (4104 bytes in
the UDP MIDI device), rejects out-of-order fragments, discards an
over-capacity message through its final fragment, resets on cancellation and
session connect/disconnect, and dispatches each completed F0...F7 message
independently. The 4104-byte capacity is a limit on one reassembled SysEx
message, not on a bulk transfer containing multiple messages. RTP-MIDI's
command-list parser processes successive MIDI commands in the same packet;
each complete SysEx is dispatched before the next command is parsed, and
fragmented messages return to an empty assembler after completion. Therefore
a voice-bank dump followed by microtuning and performance dumps is a sequence
of separate SysEx messages and its aggregate byte count is not constrained by
the per-message buffer.

Host tests cover first/middle/last reconstruction, invalid ordering,
cancellation, overflow discard, fresh-message recovery, overflow in the
last fragment, and two independently reassembled messages whose combined
size exceeds 4104 bytes. The latter verifies the reassembler's message
boundary behavior; the actual RTP-MIDI command-list parser still needs an
end-to-end packet fixture. These tests are included in the aggregate runner
and CI. No network interoperability or physical-device test has yet been
performed.


## M780E source-cache lifecycle audit (2026-12-31)

The firmware-derived M780E increment is sourced from VCED byte 0x37
(decimal 55, exposed as `BreathPitchBias`), but the value alone is not a
sufficient cache key. A cached per-slot value must be associated with the
voice image actually selected for that physical slot. The minimum identity
is therefore the resolved voice source/identity plus byte 55; a part number
alone is insufficient because different slots can retain different selected
voice images, and multiple parts can target the same stored voice.

The engine mutation paths have distinct effects:

| Mutation path | Stored/current source affected | M780E cache consequence |
| --- | --- | --- |
| `SetVoiceGlobalParameter(part, 23, value)` | Edits byte 55 in the stored voice currently targeted by that part; other parts may share it. Active notes using that voice are ended. | Invalidate every cache entry keyed to that stored voice identity. |
| `StoreEditBufferVoice(bank, voice)` | Replaces one stored voice-bank entry; active notes using that entry are ended. | Invalidate every entry keyed to that bank/voice identity. |
| `LoadVoiceBank(bank, VMEM)` | Replaces all 32 entries in one stored bank and clears active slots. | Invalidate all cached entries for that bank. |
| `SetPart`, `ProgramChangeVoiceTarget`, `ProgramChangeChannel`, `ProgramChangeIndividualChannel` | Changes one or more current PCED voice targets and releases affected notes when the target changes. | Re-resolve affected physical slots even if the newly selected voice has the same byte-55 value. |
| `SetPerformance`, `LoadPerformanceEdit` | Replaces the current PCED performance and clears active slots. | Rebuild the performance-mode slot-to-part/voice mapping; do not retain prior slot ownership. |
| `LoadVoiceEdit` and ACED-family edit-buffer loads | Modify the global edit buffer only; they do not store a performance-part voice. | Do not invalidate a performance-bank source unless a later operation explicitly selects/stores the edit buffer as that source. |
| `ProgramChangeCommonVoiceTarget` | Replaces the global edit buffer only. | No performance-slot invalidation. |
| `SetLiveInstrumentVoice` / `CloneLiveInstrumentVoice` | Replace a separate live-instrument voice snapshot. | Invalidate the corresponding single-mode live slot only. |
| `RefreshLiveInstrumentVoicesFromPerformance` | Atomically rebuilds all eight live-instrument snapshots from current PCED targets. | Rebuild the single-mode source map as one atomic operation. |

There is an important stale-copy boundary: stored voice-bank mutation does
not automatically rewrite the separate `m_LiveInstrumentVoice[]` snapshots.
Likewise, changing the current performance or an individual PCED part does
not itself call `RefreshLiveInstrumentVoicesFromPerformance`. Any future
single-mode cache refresh must follow the firmware's explicit live-instrument
reload path; it must not silently assume that the live snapshots always
mirror the current performance bank.

The current engine's `NoteOnUnlocked` resolves a performance part to its
stored voice-bank entry. The live-instrument snapshot APIs are presently
used by separate firmware/UI-state and OPZ-register preparation paths; this
audit does not establish that they are the active source for ordinary
performance note allocation. Consequently, the M780E cache resolver must
take the selected operating mode and actual note/slot voice source as inputs.
Do not select the edit buffer or live snapshot merely because it exists.

This is a source-lifecycle audit, not live scheduler integration. No M780E
per-slot cache has been wired into the audio path yet. Before doing so, add
tests for shared-voice invalidation, target changes with equal byte-55 values,
bank replacement, edit-buffer non-invalidation, and atomic live-snapshot
refresh. The existing pure helpers continue to model firmware history and
accumulator arithmetic independently.


## M780E source identity in the performance snapshot (2026-12-31)

The engine's BuildPerformanceDelayVoiceSnapshot() now publishes two source
fields for every allocated firmware slot:

- M780ESourceVoiceTarget: the absolute stored voice-bank target selected by
  that slot's PCED part.
- M780ESourceBreathPitchBias: VCED byte $37 (BreathPitchBias) from the exact
  decoded voice image used to build the slot's other voice-derived Delay tables.
- M780ESourceValidMask: slots for which both source fields were resolved.

The snapshot also carries M780EIncrement, calculated by the standalone
CTX81ZDelayM780E helper from that same byte. It is the exact 16-bit F_9CF5
result: subtract byte $37 from $63; derive the shift count as
7 - (($difference & $70) >> 4); form (($difference & $0F) | $10) << 1 in
the high byte of a 16-bit word; then perform that many logical 16-bit right
shifts. The helper rejects values outside the legal VCED range 0..99.

The source identity and raw parameter remain alongside the derived increment
so a future per-slot cache can be validated against both.

The engine builds the complete snapshot while holding its state lock. It
resolves each active PCED part to the current stored voice-bank entry, then
publishes the staged snapshot only after every active slot and table has
validated. This naturally refreshes the source data on the next snapshot
build after editing VCED byte $37 through a part (including other parts
sharing that voice), changing a part's voice target even when the replacement
has the same byte $37, replacing a voice bank, or committing the Common edit
buffer with StoreEditBufferVoice().

LoadVoiceEdit() and ProgramChangeCommonVoiceTarget() only change the global
edit buffer; they do not change the stored voice selected by a performance
part and therefore must not change these performance snapshot fields.
StoreEditBufferVoice() is the explicit boundary that commits that buffer to
a stored bank entry.

The source target is included alongside byte $37 so a future per-slot cache
cannot incorrectly treat two different voice-bank entries with equal
Breath Pitch Bias as the same source. There is no independent M780E cache
wired into the live audio path yet. The eight-slot performance snapshot is
still an explicit, caller-requested data build; single-mode live-instrument
source selection remains a separate path and is not inferred from these
performance-mode fields.

The F_A354 lookup uses the resolved physical slot, not necessarily the
incoming slot: M7846 selects the M7850/M7851 source for selector values 1/2,
with a negative source falling back to the input slot. ResolveM780EIncrement()
performs that source selection and reads the selected slot's 16-bit M780E
value. Crucially, F_A354 does not use that value as a new increment at this
point: it compares it with $1300. Exactly $1300 preserves the selected slot's
M7796/M77A6 accumulators; every other value clears both 16-bit accumulators.
ResolveM780EForNote() models this decision and rejects unavailable sources
without partially updating outputs.


## Chip-local live allocator snapshot adapter (2026-12-31)

`BuildChipDelayVoiceSnapshot(chipNumber, ...)` now provides the performance
snapshot from one actual eight-channel chip slice of the engine's shared
32-channel allocator. It examines `m_Slots[chipNumber * 8 + localSlot]` while
holding the engine lock. Inactive channels are marked unallocated; active
channels contribute their actual owning performance part and the exact
stored voice number captured by that allocated channel. The voice image is
resolved from that stored voice number, rather than re-derived from the
part's current PCED target.

This matters because allocator order is dynamic: a note from part 1 can take
chip 0/channel 0 before a note from part 0 takes channel 1, even though the
static firmware `MaxNotes` expansion would assign those channels in the
opposite order. The snapshot adapter now preserves that live order and its
voice identity. `M780ESourceVoiceTarget` therefore describes the actual
voice image selected for the slot, not merely the part's nominal target.

Each of the four chips has its own eight-channel snapshot. The new API is
still a data-preparation boundary: it does not write OPZ registers, schedule
refreshes, or replace the existing live voice programming. It currently
includes sounding active slots; pitch-envelope release-only slots are not
included because their Delay refresh lifecycle has not yet been established.
No live audio-path integration is claimed.

The $1300 preservation sentinel is reachable in ordinary voice data: the
F_9CF5 conversion produces exactly $1300 when VCED Breath Pitch Bias byte
$37 is zero. Thus the comparison is not an unreachable special case; it
changes whether a newly started note inherits or clears the selected slot's
existing M7796/M77A6 history.


## Exact F_8525 history initialization branches (2026-12-31)

The earlier `InitializeSlot()` helper only represented the primitive
conditional `$3FFF` write; it was not a complete translation of F_8525.
`InitializeFromF_8525()` now models the full branch structure from the HI-bank
assembly. For M7846 selector 1/2, it checks M782E at M7850/M7851 and, when
active, ORs `$10`/`$20` into M7852 for the firmware register write. It does
not reset the input slot's M7836 history on those branches. For selectors
0/3, it checks M782E[inputSlot] and conditionally resets that history word to
`$3FFF`. All branches then independently test M782E[0] and may reset slot
zero to `$3FFF`. Negative LFO source indices skip the source check, while
invalid nonnegative indices are rejected atomically by the host helper.

The helper returns the updated M7852 byte, whether firmware would write it,
and a mask of history words reset. It does not perform OPZ I/O. Tests cover
both selectors, both non-LFO selectors, negative and invalid source indices,
slot-zero's independent condition, and failure atomicity.


## M781E producer and M7836 history input (2026-12-31)

F_9B02 derives the per-slot M781E word from voice byte `$36` (hex offset
0x36, decimal 54), which the host voice model exposes as
`BreathControllerAmplitude`. The exact 100-word `D_9B6D` lookup is now
implemented in `CTX81ZDelayM781E` and exhaustively tested against a literal
copy of the firmware table. The performance voice snapshot now records both
the source byte and the derived `M781EIncrement` for each allocated slot.

Keep the two firmware values distinct: M781E is added to M7836 by F_AAF7 to
produce the history used for M77B6; M780E is separately accumulated into
M7796/M77A6 by F_A64D and participates in F_A354's `$1300` history-preserve
comparison. They are not interchangeable. F_9B02 also has a separate
M7846/$3B-dependent OPZ register write in its LFO branch; that register-write
side effect is not represented by the M781E lookup helper and remains a
separate integration item.


## F_9B02 OPZ register side effect (2026-12-31)

The LFO-selected branch of F_9B02 does more than derive M781E. It resolves
the source performance instrument index from M7846 bits 2..4, reads that
instrument voice's byte `$36` and special byte `$3B`, and calculates an OPZ register value.
`MUL_660` yields the high byte of `byte36 * 660`. When byte `$3B` equals 3,
that byte is written directly; otherwise the firmware indexes the exact
256-byte `D_A82B` curve and complements the selected value. Selector 1 writes
OPZ register `$18`; selector 2 writes `$16`. Selectors 0 and 3 do not perform
this register write. `CTX81ZDelayOPZRegister` implements this pure calculation
and the host test exhaustively checks all 256 input byte values for both
selectors and the special-mode bypass. Actual OPZ I/O and firmware timing are
still deliberately outside this helper.

The pure voice snapshot now carries the calculated F_9B02 write per routed
physical destination slot: destination register, byte value, selected source
instrument index, and source voice target, plus a validity mask. It resolves
the source through the PCED instrument table, independently of the active
chip-local allocator channel map. Host tests cover selector 1 and 2,
the `$3B == 3` bypass, stale-write invalidation after routing changes, and a
reversed allocator order where the source voice differs from the static slot
owner. This remains a prepared register-write snapshot. The performance-mode
engine integration now uses the configured eight-slot PCED map when its
voice budget fits the firmware map, and applies the resolved writes after
base global-LFO programming. The separate runtime 32-channel map is not
substituted for this firmware map.


## F_9B02 register-write ordering (2026-12-31)

The firmware voice-preparation path calls F_9A87, then iterates F_9B02
through F_92E3/F_9306 over the active physical slots, then calls F_9C35.
F_9B02 therefore performs per-slot writes to shared OPZ LFO registers
$18 (selector 1) and $16 (selector 2). If multiple slots target one
register, later slots overwrite earlier values; the final value is the write
from the highest-numbered active slot targeting that register. The snapshot
now exposes ResolveFinalLFOOverrides() to reproduce that ordered final state.

CTX81ZOPZDriver::ProgramFirmwareLFOOverrides() applies those resolved values
after ProgramGlobalLFO(), because the latter writes the base $18/$16 LFO
configuration. CTX81ZEngine::ProgramGlobalLFOUnlocked() now builds the
configured eight-slot performance snapshot from the current PCED and stored
voice bank, then applies the final overrides to each configured OPZ chip.
The integration runs on performance load/edit, part or voice-target changes,
and the first required global-LFO initialization. Host tests cover the engine
register output as well as last-slot-wins, missing overrides, invalid
destinations, and chronological write order.

The final-write resolver also retains the physical slot index of each register's last write. The driver emits the two final writes in that same relative slot order (rather than always writing `$16` before `$18`), so the resulting bus trace preserves the firmware's ordering even when the last LFO1 and LFO2 source slots occur in the opposite order.

## Firmware trigger boundaries for F_9B02 (2026-12-31)

The source call sites distinguish instrument preparation from note allocation:

- The reachable HI_CALL_0F path prepares the instrument map, calls
  F_9A87, invokes F_9B02 through F_92E3, then invokes F_9C35
  through F_92E3. F_9A87 writes register $1B; the following
  F_9B02 pass writes $16/$18; the subsequent F_9C35 pass builds
  the M780E table.
- C_C18F repeats the same F_9A87 -> F_9B02 -> F_9C35 sequence
  for the voice-edit path, before the remaining per-slot preparation
  routines.
- F_92E3 dispatches the supplied per-slot routine via F_9306.
  F_9306 starts M0076 at zero and increments it after each allocation
  entry, with M00F6 supplying the per-entry iteration count. Thus the
  writes are emitted in ascending physical allocation-slot order.
- The ordinary note-on engine path is not itself evidence of a new
  F_9B02 preparation pass. Do not trigger these shared-register writes
  merely because a note starts or ends. The engine integration point must
  correspond to the firmware instrument reload / voice-edit preparation
  operation and must use that operation's allocation map.

This is why the current implementation stops at a tested, ordered snapshot
and a driver write primitive. It intentionally does not call the primitive
from NoteOn/NoteOff or ProgramGlobalLFOUnlocked(): neither is a proven
equivalent of the firmware preparation sequence.

## Performance-mode F_9B02 engine integration (2026-12-31)

The engine now applies the F_9B02 register side effect as part of
ProgramGlobalLFOUnlocked(): base global LFO programming is completed first,
then the eight-slot performance snapshot is built from the current PCED
MaxNotes allocation and the selected stored voice images. ResolveFinalLFOOverrides
reduces the per-slot writes to the last value for each shared register while
retaining the final physical slot index. The driver then emits those final
writes in their firmware-relative order on every configured chip.

This intentionally uses the firmware's configured eight-slot map, not the
runtime 32-channel sounding-note map. The emulator supports four chips and
up to 32 shared allocator voices; when the configured MaxNotes total exceeds
eight, the engine keeps the base global-LFO programming and skips the
eight-slot override rather than failing an otherwise valid performance.
A correct per-chip mapping for that expanded allocator remains open work.
Single-mode live-instrument preparation also remains a separate integration
boundary; this change covers the performance-mode PCED path.

The engine host test loads two four-slot parts selecting LFO1 and LFO2,
checks the exact D_A82B-derived values on registers $18 and $16, and verifies
that the last LFO1 write precedes the last LFO2 write in physical slot order.


## Single-mode F_9B02 routing (2026-12-31)

The single-mode branch of HI_CALL_0F does not retain the performance-mode
M7846/M7850/M7851 routing. After constructing the initial part map, it
overwrites all eight M7846 bytes with selector 1, sets M7850 to slot zero,
and sets M7851 to $FF. This is true for ordinary single mode (eight slots on
instrument zero) and the two-instrument editor (four slots on each of the
first two instruments).

As a result, every allocated F_9B02 invocation resolves its source voice
through physical slot zero, writes OPZ register $18, and does not write
register $16. The final value is calculated from slot zero's VCED bytes $36
and $3B; later slots repeat the same source-derived value. The new pure
BuildSingleModeLFOOverrides() helper models this independently from the
performance-mode snapshot builder. Host tests cover both 8+0 and 4+4 slot
allocations, prove that instrument one's voice does not become the source in
the two-instrument editor, and verify failure atomicity for missing source
and invalid allocation maps.

This closes the single-mode routing calculation only. It does not claim that
the engine has identified every UI/voice-edit trigger for HI_CALL_0F or that
the resulting writes have been connected to a live single-mode preparation
path. The caller must supply the actual single-mode M00F6 allocation and the
live instrument-zero voice image.


## Single-mode F_9B02 driver integration (2026-12-31)

The engine now exposes ProgramSingleModeFirmwareLFOOverrides(bool
twoInstrumentEditor) as the explicit preparation-time F_9B02 operation. It
uses the live instrument records under the engine lock, builds the firmware
single-mode allocation (8+0 or 4+4), resolves the final shared-register
write, and sends it to each configured OPZ chip through
ProgramFirmwareLFOOverrides(). It does not call the performance-mode global
LFO initializer and is not invoked from note-on or note-off.

The method is intentionally explicit because the engine API does not itself
own the front-panel/UI transition that identifies completion of HI_CALL_0F.
The caller responsible for the single-mode instrument-load/edit preparation
must invoke it after the preceding base instrument setup, supplying the
two-instrument-editor predicate. Host engine tests verify the exact $18 write,
the absence of a $16 write, the 4+4 case continuing to use instrument zero as
the source, and failure without writes when instrument zero is unavailable.
Multi-chip delivery is performed by the same loop used by the engine's
configured OPZ drivers; physical hardware timing remains unverified.

## Runtime allocator to physical OPZ chip/channel routing (2026-12-31)

The live allocator stores sounding voices in one flat array of 32 entries.
The current engine topology defines four OPZ chips with eight channels each.
The physical destination for a flat allocator index is therefore:

- chip index = flat index / 8
- chip-local channel = flat index % 8

This is the runtime audio allocator mapping, not the firmware's eight-slot
performance allocation map and not a claim that firmware M7873 indices are
global chip/channel addresses. The engine already uses this division/remainder
pair for note programming, key-off, and per-chip Delay snapshots. In
particular, BuildChipDelayVoiceSnapshot() reads exactly the eight allocator
entries belonging to the requested chip and retains each active entry's
captured voice target.

A new multi-sink host regression fills chip 0 with eight notes, then allocates
a ninth note from another part. It verifies the first eight key-on writes are
sent to chip 0 channels 0..7, the ninth is sent to chip 1 channel 0, chips 2
and 3 receive no note writes, and chip 1's Delay snapshot exposes only local
channel zero. This validates software routing across the four independent
register sinks; it does not calibrate physical wiring, chip-select timing, or
the still-unresolved firmware Delay-table interpretation across multiple
physical chips.


## OP_ENABLE ownership audit (2026-12-31)

The firmware source confirms that OP_ENABLE is not a VMEM/VCED operator-enable
parameter and must not be inferred from the voice algorithm or the four
operator output levels.

F_A155 indexes the four-byte OP_ENABLE array through
D_OPERATOR_MAP={3,1,2,0}, then tests bit zero of the selected byte. The
operator editor updates this runtime array directly: C_B233 selects an
OP_ENABLE byte for an operator toggle, and the SysEx parameter handler for
parameter $5D clears all four bytes then unpacks the four enable bits from
SYSEX_B4 into OP_ENABLE[0..3]. The voice-reset / voice-reload paths
(C_B09E, HI_CALL_1B and the VCED bulk-load completion path F_D730)
explicitly initialize all four entries to 1.

Consequences for the emulator:

- A normal freshly loaded voice begins with all four operators enabled.
- The state is mutable editor/runtime state; the selected operator can be
  disabled without changing the voice's algorithm or VMEM operator records.
- The current CTX81ZVoice representation contains no OP_ENABLE field, so a
  snapshot cannot reconstruct the exact state after an operator toggle.
- The existing CalculateNoteSlot(operatorEnableMask, ...) parameter is
  therefore the correct boundary. The caller must pass a separately
  maintained four-bit live mask, in firmware operator order, with bit 0
  meaning enabled.
- Until the UI/editor state is represented in the engine and updated by the
  operator-enable SysEx/editor paths, the live Delay integration must not
  substitute an all-enabled mask except for a voice known to have just been
  reset/reloaded.

The SysEx unpack order is significant: the firmware shifts SYSEX_B4 right
and rotates the carry into OP_ENABLE[3], then [2], [1], [0]. The resulting
array order is therefore the same logical operator order consumed by
D_OPERATOR_MAP, not the raw four-bit field's apparent left-to-right order.

The two uses of the value 0x5D must not be conflated. F_D480 validates a
VCED bulk-dump payload length of 0x5D (93 bytes). Separately, F_D8DD routes
parameter address 0x5D to the OP_ENABLE unpacker in F_DA3F. That parameter
change is an independent message, not a field inside the VCED payload. The
VCED bulk receive completion path (F_D730, mode 0x03) resets OP_ENABLE to
all-enabled; HI_CALL_1B does the same after loading a stored voice. A sender
that needs a non-default operator-enable selection must therefore send the
separate parameter change after the VCED load.

There is also a format-length detail still requiring authoritative DX11
confirmation: F_D520 stores only offsets 0x00..0x56 (87 bytes) in the
firmware VCED buffer, although F_D480 accepts a 0x5D-byte transfer. The
emulator currently models bytes 87..92 as a six-byte PEG extension, but this
assembly path does not store those trailing bytes in VCED. Do not infer that
the six bytes are retained by the original firmware without further evidence.

This closes the source-identification question for OP_ENABLE, but not the
runtime-state plumbing. No live Delay note path was enabled by this audit.

### Manual cross-check: VCED payload versus parameter-change address

The TX81Z owner's manual (System Exclusive Data Format, pp. 68 and 71-72)
defines a 93-byte VCED bulk payload. Its bulk-data indices are 0..92:
parameters 0..86 contain the common TX81Z voice fields, 87..92 are explicitly
unused on TX81Z, and parameter-change address 93 is listed separately as
"Operator 4-1 On/Off" (four bits, 1=on). The parameter-change message format
has a parameter number and data byte; address 93 is therefore not a 94th
byte in the 93-byte bulk payload.

The DX11 service manual makes the distinction explicit. VCED bulk data is
still 93 bytes (indices 0..92); indices 87..92 are the six PEG fields
(PR1, PR2, PR3, PL1, PL2, PL3). Its table labels operator enable at parameter
number 93 under "*** parameter change only ***". Thus the DX11 PEG extension
occupies the six trailing bulk-data bytes, while operator enable is a separate
parameter-change operation.

The V50 owner's manual describes operator on/off as an editing convenience
and explicitly says voices cannot be stored with an operator off; stored
voices have all operators on. Its MIDI bulk-dump description says a V50
voice-edit transfer is a sequence of ACED3, ACED2, ACED, then VCED messages,
with approximately 100 ms between dumps. V50 therefore adds further voice
parameters through ACED3 rather than turning operator-enable into a stored
voice parameter. Its operator-enable UI state must be treated as transient.

Implementation consequence: keep the 93-byte VCED bulk representation at
indices 0..92. Decode/encode PEG bytes 87..92 for DX11-compatible VCED, and
leave them unused for TX81Z. Do not append operator-enable to VCED or VMEM.
Maintain the four-bit operator-enable selection as separate transient editor
state, initialized to all-enabled on voice load and changed via VCED
parameter-change address 93. Preserve it across a multi-message transfer only
when the sender explicitly follows the bulk voice dump with that parameter
change; a plain stored voice dump is expected to restore all operators on.
`ANDA #$E9` to `M776B`, clearing both Delay enable (`$10`) and phase-effect
enable (`$02`) before selecting the requested path. The Delay branch sets
`$10`; the phase-effect initialization (`F_E963`) sets `$02`. Therefore
the normal firmware selector makes these interpretations mutually exclusive;
the shared addresses are a mode-dependent RAM overlay, not simultaneous
independent state. This corrects the earlier uncertainty about whether the
two enable bits could remain set together.

The two host classes remain independent arithmetic/state models, however,
and the host engine does not yet implement an equivalent live mode owner or
mode-specific cleanup/initialization transition. In particular,
`SetGlobals()` can change `EffectSelect` without quiescing existing notes.
Do not compose both host models as independent per-chip state until that
transition is implemented and its failure/retry semantics are tested. See
`DELAY-FOUR-RECORD-LIFECYCLE.md` for the field map and
`DELAY-LIVE-ENGINE-SLOT-MAPPING.md` for the host transition audit.

- `F_EC17` runs only when `M776B & 0x02` is set. It advances a
  60-tick counter, then finds the greatest `INST_VOLUME` among entries
  marked active in `M775D[0..7]`. It converts the complement of that
  maximum through `D_A82B` and `D_EF41`, storing the result in
  `M775B`.
- Still in `F_EC17`, `M775C` is derived from `M775B` and
  `EF2R_VALUE`. If `EF2D == 0`, the high product byte is used. If
  `EF2D != 0`, the product is scaled by four when
  `EF2R_VALUE < 0x40`; at or above that threshold the high product byte
  is stored directly.
- `F_EC77` reacts to the note or velocity modulation selected by
  `EF2D`. It derives a signed modulation around 0x80, scales it by
  `EF2R_VALUE`, and calls `F_ED1E`.
- `F_ECFE` is the alternate path when `EF2D == 0`. It derives a
  signed value from `M7836 - 0x3F`, doubles the magnitude, then calls
  `F_ED1E`.
- `F_ED1E` combines the modulation with `M775B` and
  `EF2R_VALUE`, subtracts the result from `M775C`, and stores the
  two possible outputs in `M7751` and `M7752`. If `EF2S` is
  nonzero, the two bytes are swapped.
- It then visits all eight physical-slot `M775D` flags. An inactive slot has its
  `M7753[slot]` byte cleared. An active slot receives `M7751` or
  `M7752`: the choice is controlled by bit 1 of that slot's
  `M7933` assignment byte.

Thus the phase-one effect term is a per-slot, periodically refreshed
modulation result, derived from active-slot volume, EF2R/EF2D/EF2S,
and the current note/velocity or alternate modulation input. It must not
be replaced with a direct copy of Delay Level, Delay Feedback, or a
similarly named host parameter. The 60-tick refresh is part of the firmware
state lifecycle; it is not a millisecond timer and should not be folded into
the host CMI tick until its scheduler relationship is mapped.


### Breath, Foot and Volume input mapping verified against RAM and MIDI code

The upstream RAM map in `inc/ram.asm` defines:

- `INST_BREATH` at `$7D5B` (eight bytes),
- `INST_FOOT` at `$7D63` (eight bytes),
- `INST_VOLUME` at `$7D6B` (eight bytes).

`F_A68F` reads the three arrays using offsets 0, 8 and 16 from
`INST_BREATH`; the names in the assembly therefore resolve to Breath,
Foot and Volume respectively.

The MIDI receive handlers establish the conversions:

- `RX_CC_BREATH`: when `SYS_AT` is clear, `ASLA` then
  `F_D012(INST_BREATH)`; enabled channel aftertouch also uses `ASLA` and
  the same destination when `SYS_AT` and `SYS_COINF` permit it.
- `RX_CC_FOOT`: `ASLA` then `F_D012(INST_FOOT)`.
- `RX_CC_VOLUME`: `ASLA`, `COMA`, `DECA`, then
  `F_D012(INST_VOLUME)`, yielding `254 - 2*CC7`.
- The PCED initialization path `CALC_INST_VOLUME` uses `MUL_660`
  (`value * 660 / 256`, high byte) then `COMA`; this differs from the
  live CC7 override conversion.

The helpers `ScaleMidiBreathValue`, `ScaleMidiFootValue`,
`ScaleMidiVolumeValue`, and `ScalePerformanceVolume` now implement these
conversions. Tests exhaust all 128 MIDI inputs and all 100 PCED volume
values. The host still needs explicit ownership state to distinguish an
`INST_VOLUME` value last written by PCED initialization from one last
overridden by CC7. Do not choose between these sources by assumption.

## M776D Master Volume update

`M776D` is the firmware's Master Volume value: `C_9E9E` renders the
`S_MASTER_VOLUME` label and displays a value derived from `~M776D >> 1`;
`F_B3B5` renders its horizontal bar. Startup path `HI_CALL_01` clears
`M776D` to zero, and the later `F_C7C2` initialization path caps it at
`0xB1`. `F_AB9E` updates it from an editor-event index passed in B.
For the controller index `0x0B`, the high seven bits are decremented
unless already zero. For other accepted controller indices, they are
incremented unless already at 0x7F. The seven-bit value is doubled and
stored, so `M776D` is an even 8-bit scaled controller state. Indices
`0x0D` and `0x0E` take the early return and clear the controller-update
flag instead. During the initialization path around `F_C7C2`, firmware
clamps `M776D` to at most `0xB1` (the compare/store sequence only lowers
values above that threshold). The direct caller reaches `F_AB9E` through `C_8B9E` in the UI/menu
editor dispatch path. This is not a MIDI CC handler. The exact mapping of
event indices to the menu's increment/decrement actions is not fully
reconstructed, but the routine's arithmetic is exact. The new
`UpdateM776D` pure helper models this byte-level Master Volume update,
including the two no-write indices and the seven-bit increment/decrement
saturation. `ClampM776DForInitialization` also models the separate
`F_C7C2` initialization cap at `0xB1`; the editor routine itself can still
reach the full even seven-bit range. The host still needs a deliberate
decision about where global master volume belongs in the output pipeline;
do not confuse it with each performance part's `Volume` field.

\n### Important architectural consequence

The phase-one loop is four of the eight firmware OPZ slots per half-cycle.
It resolves part-scoped Breath/Foot/Volume and operator inputs through
`M793B`. For the Delay modulation contribution, it reads `M7753` using
that resolved owner selector; this differs from `F_ED1E`, which writes the
eight-entry table in its `M775D`/`M7933` scan order. The phase-two loop is a 4-by-8 traversal over operator/slot destinations.
The existing `BuildPerformanceSlotPartMap` and
`BuildPerformanceSlotRegisterData` helpers already reproduce the firmware's
eight-slot ownership and `M7913` construction. The new VCED adapter accepts
per-part voice data plus that slot map, then expands the scaled `$43/$4C`
values into physical slots. Do not use the 32 software allocator slots as a
substitute for the firmware's eight-slot state.

The existing engine already owns the candidate data in separate places:
live voices in `m_LiveInstrumentVoice[8]`, part controller values in
`m_PartState[8]`, PCED routing in `m_CurrentPerformance`, and active
voice/operator state in the register-driver path. They are not currently
published as one coherent snapshot. The engine's spinlock protects these
objects during normal API calls, but the refresh must not perform a long
firmware calculation or OPZ register burst while holding that lock in the
audio callback.

### Next integration steps

1. **Completed:** add the exact eight-slot `M00F6`/`M793B` map to the
   VCED adapter and expand each part's scaled `$43/$4C` values into its
   allocated firmware slots. Tests cover all 10,000 legal value/depth pairs,
   repeated slots, unused slots, invalid ownership, and failure atomicity.
2. Reuse `CTX81ZFirmwareOPZKey::BuildPerformanceSlotRegisterData` for the
   existing `M7913` per-slot values and pass them as phase-two branch flags.
   Confirm the same coherent map is used by both snapshot inputs.
3. Implement and test the now-traced `F_EC17`/`F_EC77`/`F_ECFE`/
   `F_ED1E` state construction for `M775B`, `M775C`, and `M7753`, including
   the 60-tick refresh and the eight physical-slot assignment flags. Model the
   confirmed `M776B & 2` / `M7767` CMI refresh gating separately. Keep the
   `M776D` controller mapping unresolved until its incoming event index and
   initialization source are independently identified.
4. Derive `M7853` and `M78A3` using the actual 4-operator by 8-slot
   indexing and the existing voice/register-level calculations.
5. Only after the remaining adapter inputs have complete independent tests,
   copy the minimal snapshot under the engine lock, run the pure calculation
   outside the lock, and publish/apply the returned ordered writes through a
   bounded owner path.

Reference source: `raybellis/TX81Z/hi.asm`, inspected at commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad` (notably `F_9306`,
`HI_CALL_0F`, `F_A100`, `F_A110`, `F_9D68`, `F_A68F`,
`F_A155`, `F_AB9E`, and the `M7753` writer path).


## Pure upstream effect-state model added

`CTX81ZDelayEffectState` now models the traced upstream calculation without
claiming to implement the firmware scheduler or hardware path:

- `Refresh` reproduces the 60-enabled-tick `F_EC17` counter, maximum
  active-slot `INST_VOLUME` selection, the `D_A82B` inverse lookup,
  the 256-byte `D_EF41` curve, and the `M775C` rate scaling.
- `ApplyNoteEvent` models the shared first-note gate in `F_EC77`, the
  note-versus-velocity source selection, the centered high-rate modulation,
  and the `F_ED1E` writeback to active `M7753` entries in scan order.
- `ApplyAlternateEvent` is the separate `F_ECFE` alternate-input path.
- `EndNoteEvent` models the corresponding `F_ECDD` shared modulation
  counter decrement.

This is a pure state helper. The caller still must provide the exact
`M775D` slot flags, `INST_VOLUME` snapshot, event source, and correct
firmware call cadence. No live engine connection has been made. The tests
exercise periodic refresh, shared event gating, part selection, and the
alternate-path enable conditions. These tests are host-side only.


## Voice-derived inputs: M7853 and M78A3

The upstream HI-bank source was re-audited at commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`.

### M7853: per-slot/operator voice scale

`F_9D68` is part of the normal voice-parameter preparation sequence
(`HI_CALL_05` dispatches it across the eight firmware slots).
It calls `F_99EF` to resolve the voice selected for the current firmware slot, reads voice
byte offset `$07`, and maps that byte through the eight-entry table
`D_9D89 = {00,25,49,6E,92,B7,DB,FF}`. The resulting value is written to
all four operator entries for that firmware slot in `M7853`. In the host
voice model, VCED byte `$07` is `TOperator.EGBiasSensitivity`. The pure
`BuildVoiceScaleTable` helper reproduces the 32-byte expansion and rejects
out-of-range scale selectors without partially changing its output.

The table index is the raw value of voice byte `$07`; this is a bounded
eight-value lookup, not a continuous scale. The 32-byte table layout is
four operator-major blocks of eight firmware slots, with the index
calculated as `M006F * 8 + M0076` (operator * 8 + slot). The phase-two loop's
`group * 8 + operator + halfOffset` addressing is the same physical
layout: group is the operator block and operator is the slot position
within the selected four-slot half. This is selected-voice state, not an
EFG parameter and not a value to add to the tuning INI.

### M78A3: per-note base operator output

`M78A3` is not populated by the Delay table refresh. Its writer is in
`F_A155`, the operator-level calculation path. For each of four operators,
that routine combines the operator enable state, note/key-level adjustment
(`M7943`, `M791B`, and the note/operator lookup path), and the prepared
per-operator level terms in `M78D3` with the source note's mapped key
value (`M00F0`), not MIDI velocity. The resulting saturated byte is stored in the corresponding
`M78A3` slot.

The same routine then adds the corresponding `M7873` dynamic Delay
contribution (unless the base has reached the `$FF` sentinel), saturates,
halves the result, and writes the OPZ output register. This confirms the
semantic role of `M78A3`: it is the per-note, per-operator base level
immediately before the dynamic Delay contribution, not a static voice
parameter and not an independent EFG setting.

### Note-specific F_A155 calculation

The snapshot now exposes `CTX81ZDelayVoiceSnapshot::CalculateNoteSlot`,
a pure per-note calculation for one firmware slot. Its `firmwareSlot` argument
is the resolved `M0084` value after `F_A354`, not necessarily the incoming
`M0053 >> 1` slot. `F_A354` consults `M7846`; when the slot selects LFO 1 or 2
and the corresponding `M7850`/`M7851` source slot is valid, it redirects the
operator calculation to that shared source slot. The pure helper
`ResolveF_A354Slot` now models that selection directly from the eight
`M7846` values and the two `M7850`/`M7851` source-slot values. A
negative (sign-bit-set) source falls back to the original slot; a
nonnegative source is validated as a physical slot. The caller still
supplies this runtime state explicitly because the performance snapshot
does not yet own a proven builder for those three arrays. The note
calculation consumes the resolved slot. It resolves
`M00F0` from the source MIDI note through the exact
`D_VELOCITY_MAP`, passes the firmware note argument
`NOTE_NUMBER - 0x0D`, combines it with the slot's `M791B`, and applies
the `D_A2F0` note-index conversion before selecting the 29-entry
`M7943` curve.

A source audit of `F_A155` established an important distinction between
its operator indices:

- The four-operator loop index (`M0085`) addresses `M78D3`,
  `M78A3`, and `M7873` as `loopOperator * 8 + firmwareSlot`.
- `D_OPERATOR_MAP = {3,1,2,0}` remaps that loop index when reading
  `OP_ENABLE` and when selecting the operator curve inside `M7943`.
- The final output register address is
  `0x60 + loopOperator * 8 + firmwareSlot`.

The helper therefore accepts an explicit `operatorEnableMask`. Its bits
represent the low-bit state of `OP_ENABLE[0..3]` in the remapped
operator order. The firmware initializes all four enable bytes to one,
but its later editor state can change them. The host's current algorithm
and operator-enable state have not yet been proven equivalent, so this mask
is caller-supplied rather than inferred.

For each operator the result exposes the pre-dynamic `M78A3` byte, the
note-curve index, the output register address, and the final level byte.
Disabled operators reproduce the firmware's `$FF` sentinel and skip the
`M7873` addition. Enabled operators add the supplied dynamic-table byte
with saturation, then shift right once exactly as in `F_A155`.

This calculation remains standalone: it performs no OPZ writes and is not
connected to the live Delay voice path. Host tests cover operator remapping,
enable-mask behavior, note mapping, output addressing, dynamic addition,
sentinel handling, and failure atomicity. The operator-enable mask's
runtime source and equivalence to host voice/algorithm state remain open.

### Integration boundary

The current host Delay model correctly consumes a snapshot of `M7853`
and `M78A3`, but the host engine does not yet expose a proven one-to-one
snapshot corresponding to these firmware RAM arrays. In particular,
mapping the `F_A155` intermediate arrays (`M78D3`, `M7943`,
`M791B`, and the selected voice/operator state) to the current host
operator-level pipeline still needs a source-to-host audit. Do not synthesize
these arrays from similarly named host values or connect the Delay model
until that mapping is established.

No hardware or audible-output validation is implied by this source analysis.


### Host operator-level comparison (not yet an equivalent mapping)

The current host path in `CTX81ZOPZDriver::CalculateTotalLevel` computes
an attenuation from output level, algorithm/carrier offset, a 17-anchor
velocity-sensitivity approximation, and an interpolated key-level-scaling
approximation. It then combines this with part volume before writing the
operator level register.

That is not yet demonstrated to be arithmetically equivalent to firmware
`F_A155`. The firmware path uses prepared per-slot arrays
(`M78D3`, `M7943`, `M791B`, and related state), performs fixed-width
multiply-high and saturation operations, and stores an intermediate in
`M78A3` before adding `M7873`. The host path currently writes a final
operator level directly and does not retain a proven equivalent of the
firmware's pre-dynamic intermediate.

Consequently, the safe next step is a separate firmware-equivalent
operator-level calculation model with explicit inputs and arithmetic tests,
then a deliberate comparison against the host driver. Reusing
`CalculateTotalLevel` output as `M78A3` would collapse distinct stages
and risks double-applying or omitting part-volume, velocity, key-scaling,
and Delay contributions.


### M78D3 preparation

The source writer is `F_9FEC`, dispatched alongside the other voice
preparation routines. It resolves the current firmware slot's selected voice via
`F_99EF` and reads voice byte offset `$09`. For a nonzero byte (v),
it prepares two per-slot/per-operator terms. VCED byte `$09` maps to
`TOperator.KeyVelocitySensitivity`; `BuildM78D3Terms` models both 32-byte
halves and the firmware's special zero handling:

- coefficient byte: low byte of (v * 0x20), stored at
  `M78D3[slot + 0x20]`;
- base byte: `~((2 * v) | 0xF0)`, stored at `M78D3[slot]`.

For a zero voice byte, both terms are zero. The 32 slots are indexed as
`operator * 8 + firmwareSlot`, matching the `M006F * 8 + M0076`
address calculation. In `F_A155`, the coefficient is multiplied by `M00F0`,
the high byte of that product is added to the base with saturation, and
the result is then combined with the separately calculated
`M7943` note/operator term before being stored in `M78A3` at the same
operator-major slot index.

This narrows the missing host mapping: the two `M78D3` terms originate
from voice byte `$09`, but the firmware's `M00F0` runtime multiplier
and the note/operator term still need independent host-source mapping.
The voice byte `$07` scale feeding `M7853` is a separate input.


### M00F0 runtime multiplier

The note-start path loads `M00F1` from `D_VELOCITY_MAP` using the
source `NOTE_NUMBER` as its index. The Delay setup routine also uses
this same table entry when calculating the initial internal echo-level
accumulator. In the OPZ update path, `F_83C0` copies `M00F1` into
`M00F0` immediately before calling `F_A155`, passing
`NOTE_NUMBER - 0x0D` as the note argument.

Therefore, in this path, `M00F0` is the source note's firmware
key-map value, not raw MIDI velocity. This is a crucial distinction for
the host mapping: the firmware combines the `M78D3` coefficient with
the source note's mapped key value, while the separately calculated
note/operator adjustment is based on the shifted note and operator
state. The existing exact 128-entry `D_VELOCITY_MAP` transcription
and its regression comparison are the reference for this multiplier.


### M791B: per-firmware-slot note offset

`F_A01B` prepares the note offset from the selected VCED byte at offset
`$3E` (`TGlobal.Transpose`), subtracting `0x18`. In performance-edit mode
(`M7772 & 4`), when the current firmware slot's `M793B` selector is
nonnegative, it adds the slot's performance-edit byte
`PFM_EDIT_BUF[slot * 12 + 7] - 24`. The result is copied to the allocated
firmware slots through `F_9AD2`, which writes the same value for the
current part's `M00F6` slot count. `CalculateNoteShift` models the
8-bit subtract/add behavior, including the performance-edit and negative
selector gates.

During `F_A155`, the slot's `M791B` byte is added to the incoming note
argument. The note argument on the Delay OPZ path is
`NOTE_NUMBER - 0x0D`, supplied by `F_83C0`. The firmware then uses
signed `BLT` and unsigned `CMPB #$60` branches to fold the byte by
octaves into 0..95. The new
`NormalizeNoteForAdjustment` helper models the processor's signed
overflow behavior for all 8-bit input pairs; the corresponding index helper
then performs the `D_A2F0` lookup and 29-entry curve-index conversion.
The 65,536 possible byte pairs are covered by an exhaustive host test.

### M7943: exact 29-step note/operator curve

`F_9F00` prepares one 29-byte curve for each of four logical operator
indices and eight firmware slots. The address is
`M7943 + slot * 0x74 + operator * 0x1D`; this is firmware-slot-major,
with four consecutive 29-byte operator curves inside each 0x74-byte
slot block.

For each firmware-slot/operator pair:

1. The selected VCED byte at offset `$05` (`TOperator.LevelScaling`) is passed through
   `MUL_660` to form `M007C` (the same multiply-by-`0xA5`, shift-left
   twice scaling implemented by `ScaleVcedParameter`).
2. The selected VCED byte at offset `$0A` (`TOperator.OutputLevel`) is mapped by `F_9FD9`.
   Values below 20 use `D_9FA8`; values 20..99 map to `99 - value`.
   This is implemented by `MapVoiceOutputLevel`.
3. `M007D` is formed from that mapped level and
   `M7913[slot] & 7`, with a logical operator-index-dependent offset:
   selector 0..3 doubles the mapped level, except logical operator 3
   takes the special-override branch; selector 4 adds 8 for operators
   2/3; selectors 5/6 add 13 for operators 1..3; selector 7 adds 16
   for all operators. The latter offset branches perform the firmware's
   signed-byte clamp to 0x7F before doubling. If the special branch is
   taken and performance-edit mode is active, the part assignment is
   present and `M793B[slot]` is negative, the final base is forced to
   0xFF. This logic is implemented by
   `CalculateNoteAdjustmentBase`.
4. Each entry is
   `min(0xFF, high(D_9FBC[index] * M007C) + M007D)`, for indices 0..28.
   `BuildNoteAdjustmentTable` implements the exact 29-byte curve. The composed
`BuildM7943Table` helper builds all 32 slot/operator curves into the firmware's
928-byte slot-major memory image, preserving the distinction between its
operator-major voice input arrays and slot-major destination layout.

`F_A155` selects the curve entry by adding the slot's `M791B` note
shift to the incoming note, folding by octaves into the firmware's
0..0x5F note domain, mapping through `D_A2F0`, subtracting 0x0E,
clamping to 0..0x70, and dividing by four. The resulting index is 0..28. `CalculateNoteAdjustmentIndex`
models the 96-entry `D_A2F0` lookup and the subtract/clamp/divide
sequence for an already normalized note value. The octave-folding of the
incoming note plus `M791B` remains a separate input-normalization step
because its exact signed-branch behavior depends on the raw 8-bit sum.
The chosen `M7943` value is then added, with saturation, after the
`M78D3` base-plus-key-map product. Its table address is
`slot * 0x74 + operator * 0x1D`, intentionally different from the
operator-major eight-slot indexing used by `M7853`, `M78D3`, and
`M78A3`. The helper `GetNoteAdjustmentTableOffset` exposes this
firmware address calculation.

The pure helpers now model M7853, M78D3, M791B note folding and M7943
curve preparation from explicit firmware inputs. The live adapter still needs to supply the
selected firmware slot's resolved VCED offsets, `M7913`, `M7933`, `M793B`, and the
performance-edit flag from the correct host state. This is not yet a
claim that the host's current `CalculateTotalLevel` is equivalent.

### M7836 and M781E: per-slot note-history inputs

The firmware RAM map and all direct references confirm that `M7836` is a
16-byte array of eight 16-bit entries, indexed by physical OPZ slot.
`F_8525` initializes an entry to `$3FFF` when the slot's routing and
voice-state conditions require initialization. The routine also
initializes slot zero's entry through its common tail. This is not a
four-entry or byte-sized note cache.

`F_AAF7` is called from the alternating CMI service path (the branch
selected when the toggled `M006D` phase is negative). It iterates all
eight physical slots. Slot zero is always processed; for slots one
through seven, processing is conditional on the low two bits of
`M7846[slot]` being `3`. For each processed slot it adds the
corresponding 16-bit `M781E[slot]` value to `M7836[slot]` and writes
the updated word back. It then derives the slot's signed/scaled
contribution using `M7D73` and `M77A6`, storing the result in
`M77B6[slot]`. The slot-zero intermediate is also copied to `M776A`.
Slots excluded by the routing condition have their `M77B6` result
cleared; their `M7836` word is not advanced by this routine.

The audited writer for `M781E` is `F_9B02`. It resolves the physical
slot's routing byte through `M7846`. The low two bits select whether the
voice-specific OPZ write is needed; bits 2..4 identify the performance
instrument index passed to `GET_VOICE_PTR_A`. It reads that instrument
voice's byte at offset `$36`, applies `MUL_660`, and, except for the voice
special case identified by byte `$3B == 3`, applies the `D_A82B` lookup
and complement. It stores the resulting 16-bit table value from `D_9B6D`
into `M781E[slot]`. `M0076` remains the physical destination slot index.
Thus `M781E` is a voice-derived per-slot increment, not a raw MIDI note.

The Delay source path `F_ECFE` subsequently consumes the first byte
of `M7836` (slot zero's word), subtracts `$3F`, and performs its
signed conversion before passing the result into `F_ED1E`. This means
the host equivalent must preserve the 16-bit slot-zero history and its
firmware update ordering; deriving the input from the current MIDI note
alone is not equivalent.

Host integration remains intentionally deferred. A correct implementation
needs a per-chip eight-slot history image, the exact selected-voice-derived
`M781E` values, and serialization of the CMI update with the Delay
refresh path. It must also preserve the firmware routing gate for slots
one through seven and the special slot-zero behavior.


### M7836 update cadence and initialization gates

The call site is significant: `F_AAF7` is not run on every CMI. The
CMI handler toggles `M006D` first and calls `F_AAF7` only on the negative
phase branch. The other phase performs the Delay refresh/countdown logic.
Consequently, the per-slot history accumulator advances at the alternating
CMI service cadence, independently of whether a Delay refresh is due on that
same interrupt. A host implementation must not advance `M7836` from every
audio block or every CMI callback.

The `F_AAF7` loop's exact gate is also asymmetric: slot zero always enters
the accumulator path; slots one through seven enter it only when
`(M7846[slot] & 3) == 3`. For every other slot, the routine clears that
slot's `M77B6` derived contribution but leaves its 16-bit `M7836` history
untouched. The slot-zero result is copied to `M776A` before the later
`M7D73`/`M77A6` scaling. These are separate state transitions and should
remain separately testable in a host model.

The initialization routine `F_8525` has additional routing-dependent
behavior; it is not a blanket reset of all eight histories. For routing value
1 or 2, it checks the corresponding shared LFO owner (`M7850` or
`M7851`) and the per-slot `M782E` state before issuing the associated OPZ
command. Other routing values initialize that slot's `M7836` word to
`$3FFF` only when its `M782E` state is nonzero. A common tail separately
initializes slot zero when `M782E[0]` is nonzero. Preserve this conditional
initialization rather than zeroing histories on every note allocation.

Finally, `F_9B02` is one of the per-slot voice-preparation routines run by
the firmware's voice setup dispatcher. Its `M0076` index walks the physical
slot list, while `M007B` controls the number of slot entries processed.
For a routed slot (low routing bits neither 0 nor 3), the high selector bits
of `M7846` resolve the performance instrument index, not a physical slot.
The routine derives `M781E` from that instrument voice's byte `$36`, the
special-case byte `$3B`, and the fixed `D_A82B`/`D_9B6D` tables. Unrouted
or shared-routing slots skip the voice-specific OPZ write but still receive
the table-derived `M781E` value from the routine's common tail. The host
adapter must therefore keep the instrument-indexed voice image separate
from the physical destination-slot tables.


### Host model for the M7836 accumulator

`src/tx81zdelaynotehistory.h` now provides a small per-chip state model for
the part of `F_AAF7` that updates `M7836`. It accepts one coherent
eight-slot routing/increment snapshot, always advances slot zero, advances
other slots only when their low routing bits equal 3, and preserves 16-bit
wraparound. It reports the processed-slot mask so a future adapter can keep
the derived `M77B6` stage aligned with the exact slots whose histories were
updated.

The model also exposes the conditional `$3FFF` slot initialization used by
`F_8525`; the caller must supply the already-resolved `M782E` condition.
Host tests cover slot gating, slot-zero behavior, wraparound, repeated
advances, conditional initialization, and failure atomicity. This helper does
not yet model the signed/scaled `M77B6` calculation, OPZ writes, CMI phase
scheduling, or the live engine's per-chip snapshot. It is a tested primitive,
not a claim of complete Delay equivalence.


### M77B6 derived contribution arithmetic

The remaining arithmetic in `F_AAF7` is now represented by
`CTX81ZDelayNoteHistory::CalculateContributions`. It consumes the already
updated M7836 history plus per-slot `M7D73[slot]`,
`M7D73[slot + 8]`, and `M77A6[slot]` snapshots (specifically the high byte of each 16-bit M77A6 word, which the 6800-family `LDAB ,X` instruction reads). It models the 16-bit
history left shift and carry-dependent high-byte complement, captures the
slot-zero intermediate as `M776A`, performs the 8-bit M7D73 sum and its
carry saturation, then follows the firmware's two MUL stages and signed
complement/two's-complement path. The final low product byte is sign-extended
to the 16-bit `M77B6` entry. Slots excluded by the routing gate are cleared.

One subtlety is retained literally: the firmware tests the 8-bit M7D73 sum
for zero before checking carry. Therefore a mathematical sum of 256 wraps to
zero and takes the zero-contribution branch; sums from 257 upward saturate
to 255. This is not equivalent to a conventional saturating-add helper.

Tests now exercise the intermediate capture, routing clears, zero-sum wrap,
signed output, and invalid-argument failure atomicity. The arithmetic helper
still depends on caller-supplied coherent snapshots; it does not resolve
M7D73/M77A6 from engine state or schedule the alternating CMI phase.


### M77A6 producer and alternating-phase dependency

The M77A6 input is not a static voice parameter. In the CMI handler,
`F_A64D` runs on the phase opposite `F_AAF7`. For each of the eight
physical slots it adds the slot's M780E word to M7796, saturating M7796 at
`$FFFF`. If the resulting M7796 word is `$FFFF`, the following
`ADDD #1` wraps to zero and triggers a second accumulation: M780E is added
to M77A6, also saturating at `$FFFF`. This makes M77A6 a per-slot,
16-bit overflow-stage accumulator. `F_AAF7` reads its high byte with
`LDAB ,X` and uses that byte as the first MUL operand.

The two alternating CMI phases therefore form a coupled update sequence:
`F_A64D` advances M7796/M77A6 on one phase, while `F_AAF7` advances
M7836 and calculates M77B6 on the other. A faithful host adapter must preserve
that ordering and snapshot M77A6 after the preceding F_A64D phase; a stale
or independently reconstructed M77A6 value changes the M77B6 result. The
current contribution helper accepts the high-byte-bearing 16-bit M77A6
snapshot but intentionally does not yet own the M7796/M77A6 accumulator.


### Host model for the M7796/M77A6 phase

`src/tx81zdelayaccumulator.h` now models the other half of the alternating
CMI update. For each physical slot it adds M780E to M7796 with unsigned
16-bit saturation. When the stored M7796 reaches exactly `$FFFF`, it also
adds M780E to M77A6 with the same saturation rule. This includes the exact
non-overflow sum `$FFFF`, because the firmware's subsequent `ADDD #1`
sets the zero condition for that value just as it does for a saturated
result. Once M7796 remains at `$FFFF`, M77A6 continues accumulating on each
F_A64D phase.

The model is deliberately independent of the M7836/F_AAF7 history class.
A future per-chip scheduler must invoke the two models on their respective
alternating CMI phases, with a coherent M780E image. Tests cover the exact
threshold, both saturation stages, repeated updates after threshold, and
failure atomicity. No live engine wiring is added.



### M780E producer: voice byte $37 and F_9CF5

The firmware's voice-preparation dispatcher invokes `F_9C35` as part of
the same per-slot setup sequence that invokes `F_9B02`. `F_9C35`
starts with parameter offset `$37` and calls `F_A121` to resolve that
parameter in the current performance part's VCED image. The enclosing
`F_9306` dispatcher supplies the active-part slot count from `M00F6`,
advances the VCED offset in `M0074` by 110 bytes per part, and maintains
`M0076` as the physical-slot index across the eight-slot pass. For each
physical slot, `F_9C35` applies the routing selector in `M7846`: when the
slot is routed to a distinct performance instrument, the high selector bits
resolve that instrument voice through `GET_VOICE_PTR_A`; otherwise the
current part's voice pointer is retained. It then calls `F_9CF5` and stores the returned 16-bit value
into `M780E[slot]`.

`F_9CF5` converts the selected voice's byte at offset `$37` into a
16-bit value. Its operations are literal: calculate `$63 - voice[$37]`,
derive a shift count from bits 4–6 of that difference, retain the low
nibble, OR it with `$10`, shift the resulting 16-bit quantity left once,
then logically shift right by the derived count. The output is therefore
a nonlinear fixed-point increment derived from the voice's parameter
`$37`, not a note number and not a value to be recomputed from MIDI
pitch at note-on.

This completes the immediate producer chain for the accumulator input:
`F_9C35 -> F_9CF5 -> M780E[physical slot]`, followed by
`F_A64D` consuming that per-slot word on its CMI phase. The slot iteration is supplied by `F_9306`/`M0076`; the selected voice
pointer is governed by the physical-slot routing map in `M7846`. A host adapter
must therefore resolve the same per-slot voice image used by the firmware
and calculate the fixed-point value from that image's byte `$37`.

The source audit establishes the producer and arithmetic, but does not yet
establish when the firmware refreshes this value relative to every possible
voice edit or live parameter change. Keep the model input explicit until
the voice-preparation dispatcher and edit/update paths are mapped. No
engine integration is implied by this documentation update.


### Voice-preparation refresh lifecycle for M780E

The call-site audit shows two confirmed refresh contexts for `F_9C35`.
The full voice-preparation sequence in `HI_CALL_05` invokes
`F_9B02` and then `F_9C35` through the `F_92E3` eight-slot
dispatcher. The voice-edit command path `C_C18F` likewise runs
`F_9A87`, `F_9B02`, and `F_9C35` in sequence before returning
through `C_C1D8`. Thus M780E is refreshed during full voice setup and
during this specific voice-edit refresh path; it is not recalculated by
every individual parameter update.

The source also contains partial-update paths that deliberately omit
`F_9C35`. For example, `F_95E5` refreshes `F_9A41` and
`F_9F00`, while `COPY_OPERATOR_EG` refreshes operator envelope-related
tables. These paths do not touch M780E. This is consistent with M780E
depending specifically on VCED byte `$37`, but the full set of edit
commands capable of changing that byte still needs to be traced before
the host decides which UI/SysEx mutations must invalidate the cached
per-slot increment.

Practical integration constraint: calculate or refresh the M780E image
when the selected voice is prepared, and when a change to that voice's
parameter `$37` is committed through a path equivalent to the firmware's
full voice refresh. Do not blindly recalculate M780E for unrelated
operator-envelope or effect edits. Until the host edit/invalidation paths
are mapped, retain explicit M780E inputs in the accumulator model rather
than coupling it to a broad "patch changed" notification.


## M780E invalidation: host edit-path audit (2026-12-31)

The source mapping for the input to `F_9CF5` is now explicit:

- The assembly reads VCED byte offset `$37` (decimal 55).
- In the host's 128-byte VMEM layout, `m_Data[55]` is
  `BreathPitchBias`. `CTX81ZVoice::GetGlobalParameters` exposes it
  as `TGlobal::BreathPitchBias`; `ExportVCED` places it at VCED byte 55.
- `CTX81ZVoice::SetGlobalParameter(23, value)` writes `m_Data[55]`.
  The accepted range is 0..99. This is the direct UI/editor setter that
  can alter the M780E source without replacing the whole voice.

The engine paths have different scope and must not be conflated:

- `SetVoiceGlobalParameter(part, 23, value)` edits the shared stored
  voice selected by that performance part and ends notes for that voice.
  If multiple parts select the same stored voice, all of them observe the
  changed source byte.
- `LoadVoiceEdit` and `LoadVoiceEditWithReset` replace only the global
  edit buffer. They do not, by themselves, replace a performance part's
  stored voice or its live instrument snapshot.
- `StoreEditBufferVoice` copies the edit buffer into a stored voice-bank
  entry. This can change the source for every performance part targeting
  that entry; the edit buffer's previous value is not itself a live part
  voice.
- `ProgramChangeCommonVoiceTarget` changes the global edit buffer only;
  it does not change PCED performance-part voice targets.
- `SetLiveInstrumentVoice` changes a live single-mode instrument snapshot.
  `RefreshLiveInstrumentVoicesFromPerformance` replaces the live
  instrument snapshots from the current PCED part voice targets.
- Performance part voice-target changes and voice-bank/bulk loads must be
  treated as source-identity changes, not just byte-55 parameter edits.

Therefore a correct M780E cache key needs both the selected voice identity
(or the live single-mode instrument identity) and the current byte-55 value.
A byte-55 edit invalidates every physical firmware slot routed to a part
using the changed shared voice. A voice-target change invalidates the
affected part's slots even when the new voice happens to have the same
byte-55 value. In single mode, a live-instrument replacement invalidates
the slots mapped to that instrument. Unrelated ACED/ACED2/ACED3 edits,
operator edits, voice-name edits, and changes to other global parameters
do not alter this particular M780E input.

This is an invalidation analysis, not a live implementation. The host still
needs one authoritative mapping from current firmware physical slots to
their selected voice images, including single-mode's one-/two-instrument
override. Do not calculate M780E from the edit buffer unless the firmware
slot resolver actually selects that buffer for the active mode. Bulk SysEx
receiver dispatch and all voice-bank load call sites must be audited before
connecting the helper to live refresh scheduling.

## Performance and SysEx source-identity paths (continued audit)

The engine's public mutation paths confirm these additional distinctions:

- `SetPart` changes the current PCED part's voice target when the target
  fields differ. It releases that part's sounding notes, but does not
  rebuild the separate single-mode live-instrument snapshots.
- `ProgramChangeVoiceTarget` and `ProgramChangeChannel` update current
  performance part voice targets. `ProgramChangeIndividualChannel`
  applies the corresponding target change to matching active parts (subject
  to assign-mode handling). Each is a performance-mode source-identity
  change for the affected parts.
- `SetVoiceGlobalParameter(part, 23, value)` writes the stored voice-bank
  entry, so its effect is shared by every part pointing at that entry.
- `LoadVoiceBank` replaces every stored voice in one bank and clears active
  slots. It does not itself refresh the separate live-instrument snapshots.
- `LoadPerformanceBank` only replaces the stored PMEM bank. The current
  performance is changed separately by `SetPerformance`; loading a bank
  alone is not proof that the active slot-to-voice map changed.
- `LoadVoiceEdit`/additional edit loads update the edit buffer. The edit
  buffer becomes a stored voice only through `StoreEditBufferVoice`.

The generic `tx81zsysex.cpp` layer parses and validates messages into
typed payloads; the state-changing effects occur in engine methods. The
repository audit therefore needs to include the caller/receiver that maps
parsed payload types to these engine methods. The core engine API has no
single universal “voice changed” event today.

### Consequence for a safe refresh adapter

A future adapter should receive explicit change notifications with scope:
(1) stored voice entry replaced/edited, (2) performance part target changed,
(3) live single-mode instrument replaced, and (4) active mode/performance
changed. It should then resolve physical slots using the firmware OPZ
register map and the exact voice source selected by that mode. It must not
treat an edit-buffer load as an active voice change, nor assume a stored
voice-bank load also updates live single-mode snapshots.

No production M780E cache or audio-path wiring is introduced by this audit.


## MIDI SysEx receive and engine dispatch (2026-12-31)

The TX81Z SysEx path is present; it is not routed through the UI. The
receive path is:

1. USB, serial, AppleMIDI/RTP-MIDI, and UDP-MIDI device handlers deliver
   complete MIDI messages to `CMIDIDevice::MIDIMessageHandler`.
   The UDP/RTP device callbacks call that same handler directly; the
   transport layer does not interpret TX81Z payloads.
2. For a message beginning with `F0`, `MIDIMessageHandler` takes the
   SysEx branch and iterates the configured tone generators. For a TX81Z
   instance, routing is checked with `IsTX81ZSysExChannel`, which uses
   that instance's Yamaha Basic Receive Channel rather than the generic
   MiniDexed channel map.
3. The generic TX816/TX216 seven-byte parameter message is handled in
   `mididevice.cpp`. Other TX81Z messages reach
   `CMIDIDevice::HandleSystemExclusive`, which calls
   `CMiniDexed::checkSystemExclusive`.
4. `checkSystemExclusive` performs the Yamaha message parsing in
   `CTX81ZSysEx` and then calls the matching engine or per-TG state
   method. This is the actual bridge from MIDI reception to the typed
   SysEx parser and engine mutation APIs.

The currently confirmed dispatch includes:

- Effect Parameter Change -> `SetEffectParameter` (only if that effect
  memory has already been loaded).
- System Parameter Change -> runtime TX81Z system-parameter state; these
  short messages are accepted even when bulk SysEx reception is disabled.
- System Setup -> `ApplySystemSetup` and the corresponding per-TG
  receive/transmit/controller flags.
- Program Change Table (S1) -> the per-TG
  `TProgramChangeTable` object.
- EFG1..EFG4 effect bulk data -> `LoadEffectGroup`.
- User microtuning octave/full dumps -> per-TG retained microtuning data.
  The source explicitly notes that this data is not yet applied to note
  pitch.
- VMEM voice bank -> `LoadVoiceBank`; the receiver assigns the next
  internal voice-bank slot using `m_nTX81ZBankSlot[t]++` modulo the
  engine bank count.
- PMEM performance bank -> `LoadPerformanceBank`.
- Performance edit -> `LoadPerformanceEdit`.
- VCED, ACED, ACED2 and ACED3 -> the corresponding edit-buffer load
  methods, with VCED/ACED/ACED2 sequencing handled by
  `TVoiceEditSequence`.

Important scope limitations remain visible in the implementation:

- A five-byte Yamaha voice dump request is answered through
  `getSysExVoiceDump`. The corresponding five-byte bank dump request
  is explicitly logged as not implemented.
- A received VMEM bank is loaded into the next internal bank slot; this
  dispatch does not itself establish which bank the user intended to
  replace. Verify the bank-slot selection protocol before treating this
  as fully compatible bank addressing.
- Loading PMEM replaces the stored performance-bank contents; it does not
  itself select or activate a performance. Activation is a separate
  `SetPerformance` operation.
- VCED/ACED-family dumps update the edit buffer. They do not automatically
  store that edit buffer into a performance part's voice-bank entry.
- User microtuning dumps are retained but not yet connected to note pitch.
- The outer MIDI handler requires a minimum SysEx length of three bytes
  before reading the Yamaha device/channel byte. The transport callbacks
  shown above pass messages to the handler; a separate end-to-end test
  should still verify SysEx packet reassembly for each physical/virtual
  transport and large bulk dumps.

This confirms that SysEx dispatch is implemented for the listed message
families. It does not prove complete TX81Z/DX11 protocol coverage or
real-device interoperability. For M780E work, the relevant distinction is
that a received VMEM dump changes stored voice-bank entries, while VCED
and ACED-family messages change the edit buffer. The subsequent store,
performance-target, and live-instrument refresh paths must remain explicit
when invalidating the per-slot M780E source cache.

## Transport SysEx framing audit (2026-12-31)

The serial UART parser had a concrete boundary defect. It appended each byte
with a post-increment and only then tested whether the message had reached
`MAX_MIDI_MESSAGE`. A message that filled the 4104-byte buffer could
therefore write one byte past `m_SerialMessage`. The parser now checks
capacity before writing, drops an overlength SysEx through its terminating
`F7` (or a fresh `F0`), and still dispatches System Real-Time bytes
immediately while a SysEx is in progress. A non-realtime status other than
`F7` aborts the current serial SysEx. This is a bounds-safety correction;
it does not increase the supported maximum message size.

The AppleMIDI/RTP-MIDI parser recognizes first, middle, last, and
cancelled segmented SysEx packets. The initial implementation stripped
markers and forwarded each fragment separately, which could not satisfy
the common MIDI handler's complete-message contract. This was corrected
on 2026-12-31 with a bounded per-device reassembler; see the later
"RTP-MIDI segmented SysEx reassembly" section for framing details and test
coverage. Network interoperability and large-dump behavior still require
real RTP-MIDI endpoint testing.

The RTP-MIDI socket receive buffer is also finite
(`FRAME_BUFFER_SIZE`); packet-level size limits and the maximum legal
SysEx payload need a dedicated test. This audit does not change the network
transport implementation.

The USB MIDI path still needs a separate check of its USB-MIDI event packet
handling and SysEx continuation semantics. Do not infer transport parity
from the shared `MIDIMessageHandler` alone.

## USB host MIDI SysEx assembly audit (2026-12-31)

USB host MIDI input is handled by `CMIDIKeyboard::USBMIDIMessageHandler`
in `midikeyboard.cpp`; the USB gadget class is a separate device-mode
feature and is not the host-input path.

The previous host parser had two correctness gaps:

- The first USB event of a SysEx was copied wholesale without checking for
  `F7`. A complete short SysEx contained entirely in that first event
  could remain buffered and never be dispatched.
- On buffer exhaustion it reset the length and ignored only the remainder
  of the current USB event. Continuation events could then be mistaken for
  ordinary MIDI messages instead of being discarded through the end of the
  oversized SysEx.

The parser now processes the first and continuation events through one
bounded byte-state machine. It dispatches a complete message as soon as
`F7` arrives (including when start and end occur in the same event),
passes System Real-Time bytes immediately, aborts on an unexpected
non-realtime status, and discards an oversized message until `F7` or a
fresh `F0` restores synchronization. The buffer is checked before every
write.

This change is not yet covered by a dedicated host unit test because the
USB keyboard class depends on Circle's USB device interfaces. The CI host
suite does not establish USB packet-level correctness. A follow-up should
extract the byte assembler into a Circle-independent helper and test
single-event completion, multi-event completion, interleaved real-time
bytes, abort/resynchronization, exact-capacity messages, and oversized
messages.

The RTP-MIDI parser's middle-fragment length over-read was fixed by
centralizing segment decoding and passing exact payload bounds to the
reassembler. Host tests now exercise the decoded first/middle/last payload
lengths as well as the bounded reconstruction state machine. Real network
endpoint interoperability and maximum-size dump tests remain outstanding.

## USB MIDI SysEx assembler extraction and host tests (2026-12-31)

The USB host MIDI parser now delegates SysEx stream assembly to
`src/usbmidisysexassembler.h`, a Circle-independent bounded helper. The
keyboard class still forwards ordinary non-SysEx USB MIDI packets through
the existing common MIDI handler; while a SysEx stream is active, the helper
assembles it and sends completed SysEx and interleaved System Real-Time
messages through that same handler.

The standalone host test covers a complete SysEx within one packet,
multi-packet completion, real-time interleaving, ordinary packet pass-through,
exact-capacity completion, overflow discard and recovery, and malformed
status-byte abort followed by a fresh SysEx. These tests are included in
the aggregate host runner. The helper has no timeout because the USB callback
interface currently provides no reliable per-stream timing contract here.
The assembler is explicitly reset by the USB device-removed callback so a
partial or discarded message cannot leak across unplug/replug. RTP-MIDI fragment reassembly is now implemented and has separate host tests.

## RTP-MIDI segmented SysEx reassembly (2026-12-31)

The AppleMIDI parser now distinguishes complete SysEx messages from first,
middle, last, and cancelled RTP-MIDI SysEx segments. It passes only segment
payload bytes to the handler: first retains the initial F0 but removes its
segment-ending F0 marker; middle removes both F7/F0 delimiters; last removes
the leading F7 marker and lets the reassembler append the final F7. This also
fixes the previous middle-fragment callback length, which included two bytes
outside the fragment payload.

`CAppleMIDISysExReassembler` owns bounded per-message state (4104 bytes in
the UDP MIDI device), rejects out-of-order fragments, discards an
over-capacity message through its final fragment, resets on cancellation and
session connect/disconnect, and dispatches each completed F0...F7 message
independently. The 4104-byte capacity is a limit on one reassembled SysEx
message, not on a bulk transfer containing multiple messages. RTP-MIDI's
command-list parser processes successive MIDI commands in the same packet;
each complete SysEx is dispatched before the next command is parsed, and
fragmented messages return to an empty assembler after completion. Therefore
a voice-bank dump followed by microtuning and performance dumps is a sequence
of separate SysEx messages and its aggregate byte count is not constrained by
the per-message buffer.

Host tests cover first/middle/last reconstruction, invalid ordering,
cancellation, overflow discard, fresh-message recovery, overflow in the
last fragment, and two independently reassembled messages whose combined
size exceeds 4104 bytes. The latter verifies the reassembler's message
boundary behavior; the actual RTP-MIDI command-list parser still needs an
end-to-end packet fixture. These tests are included in the aggregate runner
and CI. No network interoperability or physical-device test has yet been
performed.


## M780E source-cache lifecycle audit (2026-12-31)

The firmware-derived M780E increment is sourced from VCED byte 0x37
(decimal 55, exposed as `BreathPitchBias`), but the value alone is not a
sufficient cache key. A cached per-slot value must be associated with the
voice image actually selected for that physical slot. The minimum identity
is therefore the resolved voice source/identity plus byte 55; a part number
alone is insufficient because different slots can retain different selected
voice images, and multiple parts can target the same stored voice.

The engine mutation paths have distinct effects:

| Mutation path | Stored/current source affected | M780E cache consequence |
| --- | --- | --- |
| `SetVoiceGlobalParameter(part, 23, value)` | Edits byte 55 in the stored voice currently targeted by that part; other parts may share it. Active notes using that voice are ended. | Invalidate every cache entry keyed to that stored voice identity. |
| `StoreEditBufferVoice(bank, voice)` | Replaces one stored voice-bank entry; active notes using that entry are ended. | Invalidate every entry keyed to that bank/voice identity. |
| `LoadVoiceBank(bank, VMEM)` | Replaces all 32 entries in one stored bank and clears active slots. | Invalidate all cached entries for that bank. |
| `SetPart`, `ProgramChangeVoiceTarget`, `ProgramChangeChannel`, `ProgramChangeIndividualChannel` | Changes one or more current PCED voice targets and releases affected notes when the target changes. | Re-resolve affected physical slots even if the newly selected voice has the same byte-55 value. |
| `SetPerformance`, `LoadPerformanceEdit` | Replaces the current PCED performance and clears active slots. | Rebuild the performance-mode slot-to-part/voice mapping; do not retain prior slot ownership. |
| `LoadVoiceEdit` and ACED-family edit-buffer loads | Modify the global edit buffer only; they do not store a performance-part voice. | Do not invalidate a performance-bank source unless a later operation explicitly selects/stores the edit buffer as that source. |
| `ProgramChangeCommonVoiceTarget` | Replaces the global edit buffer only. | No performance-slot invalidation. |
| `SetLiveInstrumentVoice` / `CloneLiveInstrumentVoice` | Replace a separate live-instrument voice snapshot. | Invalidate the corresponding single-mode live slot only. |
| `RefreshLiveInstrumentVoicesFromPerformance` | Atomically rebuilds all eight live-instrument snapshots from current PCED targets. | Rebuild the single-mode source map as one atomic operation. |

There is an important stale-copy boundary: stored voice-bank mutation does
not automatically rewrite the separate `m_LiveInstrumentVoice[]` snapshots.
Likewise, changing the current performance or an individual PCED part does
not itself call `RefreshLiveInstrumentVoicesFromPerformance`. Any future
single-mode cache refresh must follow the firmware's explicit live-instrument
reload path; it must not silently assume that the live snapshots always
mirror the current performance bank.

The current engine's `NoteOnUnlocked` resolves a performance part to its
stored voice-bank entry. The live-instrument snapshot APIs are presently
used by separate firmware/UI-state and OPZ-register preparation paths; this
audit does not establish that they are the active source for ordinary
performance note allocation. Consequently, the M780E cache resolver must
take the selected operating mode and actual note/slot voice source as inputs.
Do not select the edit buffer or live snapshot merely because it exists.

This is a source-lifecycle audit, not live scheduler integration. No M780E
per-slot cache has been wired into the audio path yet. Before doing so, add
tests for shared-voice invalidation, target changes with equal byte-55 values,
bank replacement, edit-buffer non-invalidation, and atomic live-snapshot
refresh. The existing pure helpers continue to model firmware history and
accumulator arithmetic independently.


## M780E source identity in the performance snapshot (2026-12-31)

The engine's BuildPerformanceDelayVoiceSnapshot() now publishes two source
fields for every allocated firmware slot:

- M780ESourceVoiceTarget: the absolute stored voice-bank target selected by
  that slot's PCED part.
- M780ESourceBreathPitchBias: VCED byte $37 (BreathPitchBias) from the exact
  decoded voice image used to build the slot's other voice-derived Delay tables.
- M780ESourceValidMask: slots for which both source fields were resolved.

The snapshot also carries M780EIncrement, calculated by the standalone
CTX81ZDelayM780E helper from that same byte. It is the exact 16-bit F_9CF5
result: subtract byte $37 from $63; derive the shift count as
7 - (($difference & $70) >> 4); form (($difference & $0F) | $10) << 1 in
the high byte of a 16-bit word; then perform that many logical 16-bit right
shifts. The helper rejects values outside the legal VCED range 0..99.

The source identity and raw parameter remain alongside the derived increment
so a future per-slot cache can be validated against both.

The engine builds the complete snapshot while holding its state lock. It
resolves each active PCED part to the current stored voice-bank entry, then
publishes the staged snapshot only after every active slot and table has
validated. This naturally refreshes the source data on the next snapshot
build after editing VCED byte $37 through a part (including other parts
sharing that voice), changing a part's voice target even when the replacement
has the same byte $37, replacing a voice bank, or committing the Common edit
buffer with StoreEditBufferVoice().

LoadVoiceEdit() and ProgramChangeCommonVoiceTarget() only change the global
edit buffer; they do not change the stored voice selected by a performance
part and therefore must not change these performance snapshot fields.
StoreEditBufferVoice() is the explicit boundary that commits that buffer to
a stored bank entry.

The source target is included alongside byte $37 so a future per-slot cache
cannot incorrectly treat two different voice-bank entries with equal
Breath Pitch Bias as the same source. There is no independent M780E cache
wired into the live audio path yet. The eight-slot performance snapshot is
still an explicit, caller-requested data build; single-mode live-instrument
source selection remains a separate path and is not inferred from these
performance-mode fields.

The F_A354 lookup uses the resolved physical slot, not necessarily the
incoming slot: M7846 selects the M7850/M7851 source for selector values 1/2,
with a negative source falling back to the input slot. ResolveM780EIncrement()
performs that source selection and reads the selected slot's 16-bit M780E
value. Crucially, F_A354 does not use that value as a new increment at this
point: it compares it with $1300. Exactly $1300 preserves the selected slot's
M7796/M77A6 accumulators; every other value clears both 16-bit accumulators.
ResolveM780EForNote() models this decision and rejects unavailable sources
without partially updating outputs.


## Chip-local live allocator snapshot adapter (2026-12-31)

`BuildChipDelayVoiceSnapshot(chipNumber, ...)` now provides the performance
snapshot from one actual eight-channel chip slice of the engine's shared
32-channel allocator. It examines `m_Slots[chipNumber * 8 + localSlot]` while
holding the engine lock. Inactive channels are marked unallocated; active
channels contribute their actual owning performance part and the exact
stored voice number captured by that allocated channel. The voice image is
resolved from that stored voice number, rather than re-derived from the
part's current PCED target.

This matters because allocator order is dynamic: a note from part 1 can take
chip 0/channel 0 before a note from part 0 takes channel 1, even though the
static firmware `MaxNotes` expansion would assign those channels in the
opposite order. The snapshot adapter now preserves that live order and its
voice identity. `M780ESourceVoiceTarget` therefore describes the actual
voice image selected for the slot, not merely the part's nominal target.

Each of the four chips has its own eight-channel snapshot. The new API is
still a data-preparation boundary: it does not write OPZ registers, schedule
refreshes, or replace the existing live voice programming. It currently
includes sounding active slots; pitch-envelope release-only slots are not
included because their Delay refresh lifecycle has not yet been established.
No live audio-path integration is claimed.

The $1300 preservation sentinel is reachable in ordinary voice data: the
F_9CF5 conversion produces exactly $1300 when VCED Breath Pitch Bias byte
$37 is zero. Thus the comparison is not an unreachable special case; it
changes whether a newly started note inherits or clears the selected slot's
existing M7796/M77A6 history.


## Exact F_8525 history initialization branches (2026-12-31)

The earlier `InitializeSlot()` helper only represented the primitive
conditional `$3FFF` write; it was not a complete translation of F_8525.
`InitializeFromF_8525()` now models the full branch structure from the HI-bank
assembly. For M7846 selector 1/2, it checks M782E at M7850/M7851 and, when
active, ORs `$10`/`$20` into M7852 for the firmware register write. It does
not reset the input slot's M7836 history on those branches. For selectors
0/3, it checks M782E[inputSlot] and conditionally resets that history word to
`$3FFF`. All branches then independently test M782E[0] and may reset slot
zero to `$3FFF`. Negative LFO source indices skip the source check, while
invalid nonnegative indices are rejected atomically by the host helper.

The helper returns the updated M7852 byte, whether firmware would write it,
and a mask of history words reset. It does not perform OPZ I/O. Tests cover
both selectors, both non-LFO selectors, negative and invalid source indices,
slot-zero's independent condition, and failure atomicity.


## M781E producer and M7836 history input (2026-12-31)

F_9B02 derives the per-slot M781E word from voice byte `$36` (hex offset
0x36, decimal 54), which the host voice model exposes as
`BreathControllerAmplitude`. The exact 100-word `D_9B6D` lookup is now
implemented in `CTX81ZDelayM781E` and exhaustively tested against a literal
copy of the firmware table. The performance voice snapshot now records both
the source byte and the derived `M781EIncrement` for each allocated slot.

Keep the two firmware values distinct: M781E is added to M7836 by F_AAF7 to
produce the history used for M77B6; M780E is separately accumulated into
M7796/M77A6 by F_A64D and participates in F_A354's `$1300` history-preserve
comparison. They are not interchangeable. F_9B02 also has a separate
M7846/$3B-dependent OPZ register write in its LFO branch; that register-write
side effect is not represented by the M781E lookup helper and remains a
separate integration item.


## F_9B02 OPZ register side effect (2026-12-31)

The LFO-selected branch of F_9B02 does more than derive M781E. It resolves
the source performance instrument index from M7846 bits 2..4, reads that
instrument voice's byte `$36` and special byte `$3B`, and calculates an OPZ register value.
`MUL_660` yields the high byte of `byte36 * 660`. When byte `$3B` equals 3,
that byte is written directly; otherwise the firmware indexes the exact
256-byte `D_A82B` curve and complements the selected value. Selector 1 writes
OPZ register `$18`; selector 2 writes `$16`. Selectors 0 and 3 do not perform
this register write. `CTX81ZDelayOPZRegister` implements this pure calculation
and the host test exhaustively checks all 256 input byte values for both
selectors and the special-mode bypass. Actual OPZ I/O and firmware timing are
still deliberately outside this helper.

The pure voice snapshot now carries the calculated F_9B02 write per routed
physical destination slot: destination register, byte value, selected source
instrument index, and source voice target, plus a validity mask. It resolves
the source through the PCED instrument table, independently of the active
chip-local allocator channel map. Host tests cover selector 1 and 2,
the `$3B == 3` bypass, stale-write invalidation after routing changes, and a
reversed allocator order where the source voice differs from the static slot
owner. This remains a prepared register-write snapshot. The performance-mode
engine integration now uses the configured eight-slot PCED map when its
voice budget fits the firmware map, and applies the resolved writes after
base global-LFO programming. The separate runtime 32-channel map is not
substituted for this firmware map.


## F_9B02 register-write ordering (2026-12-31)

The firmware voice-preparation path calls F_9A87, then iterates F_9B02
through F_92E3/F_9306 over the active physical slots, then calls F_9C35.
F_9B02 therefore performs per-slot writes to shared OPZ LFO registers
$18 (selector 1) and $16 (selector 2). If multiple slots target one
register, later slots overwrite earlier values; the final value is the write
from the highest-numbered active slot targeting that register. The snapshot
now exposes ResolveFinalLFOOverrides() to reproduce that ordered final state.

CTX81ZOPZDriver::ProgramFirmwareLFOOverrides() applies those resolved values
after ProgramGlobalLFO(), because the latter writes the base $18/$16 LFO
configuration. CTX81ZEngine::ProgramGlobalLFOUnlocked() now builds the
configured eight-slot performance snapshot from the current PCED and stored
voice bank, then applies the final overrides to each configured OPZ chip.
The integration runs on performance load/edit, part or voice-target changes,
and the first required global-LFO initialization. Host tests cover the engine
register output as well as last-slot-wins, missing overrides, invalid
destinations, and chronological write order.

The final-write resolver also retains the physical slot index of each register's last write. The driver emits the two final writes in that same relative slot order (rather than always writing `$16` before `$18`), so the resulting bus trace preserves the firmware's ordering even when the last LFO1 and LFO2 source slots occur in the opposite order.

## Firmware trigger boundaries for F_9B02 (2026-12-31)

The source call sites distinguish instrument preparation from note allocation:

- The reachable HI_CALL_0F path prepares the instrument map, calls
  F_9A87, invokes F_9B02 through F_92E3, then invokes F_9C35
  through F_92E3. F_9A87 writes register $1B; the following
  F_9B02 pass writes $16/$18; the subsequent F_9C35 pass builds
  the M780E table.
- C_C18F repeats the same F_9A87 -> F_9B02 -> F_9C35 sequence
  for the voice-edit path, before the remaining per-slot preparation
  routines.
- F_92E3 dispatches the supplied per-slot routine via F_9306.
  F_9306 starts M0076 at zero and increments it after each allocation
  entry, with M00F6 supplying the per-entry iteration count. Thus the
  writes are emitted in ascending physical allocation-slot order.
- The ordinary note-on engine path is not itself evidence of a new
  F_9B02 preparation pass. Do not trigger these shared-register writes
  merely because a note starts or ends. The engine integration point must
  correspond to the firmware instrument reload / voice-edit preparation
  operation and must use that operation's allocation map.

This is why the current implementation stops at a tested, ordered snapshot
and a driver write primitive. It intentionally does not call the primitive
from NoteOn/NoteOff or ProgramGlobalLFOUnlocked(): neither is a proven
equivalent of the firmware preparation sequence.

## Performance-mode F_9B02 engine integration (2026-12-31)

The engine now applies the F_9B02 register side effect as part of
ProgramGlobalLFOUnlocked(): base global LFO programming is completed first,
then the eight-slot performance snapshot is built from the current PCED
MaxNotes allocation and the selected stored voice images. ResolveFinalLFOOverrides
reduces the per-slot writes to the last value for each shared register while
retaining the final physical slot index. The driver then emits those final
writes in their firmware-relative order on every configured chip.

This intentionally uses the firmware's configured eight-slot map, not the
runtime 32-channel sounding-note map. The emulator supports four chips and
up to 32 shared allocator voices; when the configured MaxNotes total exceeds
eight, the engine keeps the base global-LFO programming and skips the
eight-slot override rather than failing an otherwise valid performance.
A correct per-chip mapping for that expanded allocator remains open work.
Single-mode live-instrument preparation also remains a separate integration
boundary; this change covers the performance-mode PCED path.

The engine host test loads two four-slot parts selecting LFO1 and LFO2,
checks the exact D_A82B-derived values on registers $18 and $16, and verifies
that the last LFO1 write precedes the last LFO2 write in physical slot order.


## Single-mode F_9B02 routing (2026-12-31)

The single-mode branch of HI_CALL_0F does not retain the performance-mode
M7846/M7850/M7851 routing. After constructing the initial part map, it
overwrites all eight M7846 bytes with selector 1, sets M7850 to slot zero,
and sets M7851 to $FF. This is true for ordinary single mode (eight slots on
instrument zero) and the two-instrument editor (four slots on each of the
first two instruments).

As a result, every allocated F_9B02 invocation resolves its source voice
through physical slot zero, writes OPZ register $18, and does not write
register $16. The final value is calculated from slot zero's VCED bytes $36
and $3B; later slots repeat the same source-derived value. The new pure
BuildSingleModeLFOOverrides() helper models this independently from the
performance-mode snapshot builder. Host tests cover both 8+0 and 4+4 slot
allocations, prove that instrument one's voice does not become the source in
the two-instrument editor, and verify failure atomicity for missing source
and invalid allocation maps.

This closes the single-mode routing calculation only. It does not claim that
the engine has identified every UI/voice-edit trigger for HI_CALL_0F or that
the resulting writes have been connected to a live single-mode preparation
path. The caller must supply the actual single-mode M00F6 allocation and the
live instrument-zero voice image.


## Single-mode F_9B02 driver integration (2026-12-31)

The engine now exposes ProgramSingleModeFirmwareLFOOverrides(bool
twoInstrumentEditor) as the explicit preparation-time F_9B02 operation. It
uses the live instrument records under the engine lock, builds the firmware
single-mode allocation (8+0 or 4+4), resolves the final shared-register
write, and sends it to each configured OPZ chip through
ProgramFirmwareLFOOverrides(). It does not call the performance-mode global
LFO initializer and is not invoked from note-on or note-off.

The method is intentionally explicit because the engine API does not itself
own the front-panel/UI transition that identifies completion of HI_CALL_0F.
The caller responsible for the single-mode instrument-load/edit preparation
must invoke it after the preceding base instrument setup, supplying the
two-instrument-editor predicate. Host engine tests verify the exact $18 write,
the absence of a $16 write, the 4+4 case continuing to use instrument zero as
the source, and failure without writes when instrument zero is unavailable.
Multi-chip delivery is performed by the same loop used by the engine's
configured OPZ drivers; physical hardware timing remains unverified.

## Runtime allocator to physical OPZ chip/channel routing (2026-12-31)

The live allocator stores sounding voices in one flat array of 32 entries.
The current engine topology defines four OPZ chips with eight channels each.
The physical destination for a flat allocator index is therefore:

- chip index = flat index / 8
- chip-local channel = flat index % 8

This is the runtime audio allocator mapping, not the firmware's eight-slot
performance allocation map and not a claim that firmware M7873 indices are
global chip/channel addresses. The engine already uses this division/remainder
pair for note programming, key-off, and per-chip Delay snapshots. In
particular, BuildChipDelayVoiceSnapshot() reads exactly the eight allocator
entries belonging to the requested chip and retains each active entry's
captured voice target.

A new multi-sink host regression fills chip 0 with eight notes, then allocates
a ninth note from another part. It verifies the first eight key-on writes are
sent to chip 0 channels 0..7, the ninth is sent to chip 1 channel 0, chips 2
and 3 receive no note writes, and chip 1's Delay snapshot exposes only local
channel zero. This validates software routing across the four independent
register sinks; it does not calibrate physical wiring, chip-select timing, or
the still-unresolved firmware Delay-table interpretation across multiple
physical chips.


## OP_ENABLE ownership audit (2026-12-31)

The firmware source confirms that OP_ENABLE is not a VMEM/VCED operator-enable
parameter and must not be inferred from the voice algorithm or the four
operator output levels.

F_A155 indexes the four-byte OP_ENABLE array through
D_OPERATOR_MAP={3,1,2,0}, then tests bit zero of the selected byte. The
operator editor updates this runtime array directly: C_B233 selects an
OP_ENABLE byte for an operator toggle, and the SysEx parameter handler for
parameter $5D clears all four bytes then unpacks the four enable bits from
SYSEX_B4 into OP_ENABLE[0..3]. The voice-reset / voice-reload paths
(C_B09E, HI_CALL_1B and the VCED bulk-load completion path F_D730)
explicitly initialize all four entries to 1.

Consequences for the emulator:

- A normal freshly loaded voice begins with all four operators enabled.
- The state is mutable editor/runtime state; the selected operator can be
  disabled without changing the voice's algorithm or VMEM operator records.
- The current CTX81ZVoice representation contains no OP_ENABLE field, so a
  snapshot cannot reconstruct the exact state after an operator toggle.
- The existing CalculateNoteSlot(operatorEnableMask, ...) parameter is
  therefore the correct boundary. The caller must pass a separately
  maintained four-bit live mask, in firmware operator order, with bit 0
  meaning enabled.
- Until the UI/editor state is represented in the engine and updated by the
  operator-enable SysEx/editor paths, the live Delay integration must not
  substitute an all-enabled mask except for a voice known to have just been
  reset/reloaded.

The SysEx unpack order is significant: the firmware shifts SYSEX_B4 right
and rotates the carry into OP_ENABLE[3], then [2], [1], [0]. The resulting
array order is therefore the same logical operator order consumed by
D_OPERATOR_MAP, not the raw four-bit field's apparent left-to-right order.

The two uses of the value 0x5D must not be conflated. F_D480 validates a
VCED bulk-dump payload length of 0x5D (93 bytes). Separately, F_D8DD routes
parameter address 0x5D to the OP_ENABLE unpacker in F_DA3F. That parameter
change is an independent message, not a field inside the VCED payload. The
VCED bulk receive completion path (F_D730, mode 0x03) resets OP_ENABLE to
all-enabled; HI_CALL_1B does the same after loading a stored voice. A sender
that needs a non-default operator-enable selection must therefore send the
separate parameter change after the VCED load.

There is also a format-length detail still requiring authoritative DX11
confirmation: F_D520 stores only offsets 0x00..0x56 (87 bytes) in the
firmware VCED buffer, although F_D480 accepts a 0x5D-byte transfer. The
emulator currently models bytes 87..92 as a six-byte PEG extension, but this
assembly path does not store those trailing bytes in VCED. Do not infer that
the six bytes are retained by the original firmware without further evidence.

This closes the source-identification question for OP_ENABLE, but not the
runtime-state plumbing. No live Delay note path was enabled by this audit.

### Manual cross-check: VCED payload versus parameter-change address

The TX81Z owner's manual (System Exclusive Data Format, pp. 68 and 71-72)
defines a 93-byte VCED bulk payload. Its bulk-data indices are 0..92:
parameters 0..86 contain the common TX81Z voice fields, 87..92 are explicitly
unused on TX81Z, and parameter-change address 93 is listed separately as
"Operator 4-1 On/Off" (four bits, 1=on). The parameter-change message format
has a parameter number and data byte; address 93 is therefore not a 94th
byte in the 93-byte bulk payload.

The DX11 service manual makes the distinction explicit. VCED bulk data is
still 93 bytes (indices 0..92); indices 87..92 are the six PEG fields
(PR1, PR2, PR3, PL1, PL2, PL3). Its table labels operator enable at parameter
number 93 under "*** parameter change only ***". Thus the DX11 PEG extension
occupies the six trailing bulk-data bytes, while operator enable is a separate
parameter-change operation.

The V50 owner's manual describes operator on/off as an editing convenience
and explicitly says voices cannot be stored with an operator off; stored
voices have all operators on. Its MIDI bulk-dump description says a V50
voice-edit transfer is a sequence of ACED3, ACED2, ACED, then VCED messages,
with approximately 100 ms between dumps. V50 therefore adds further voice
parameters through ACED3 rather than turning operator-enable into a stored
voice parameter. Its operator-enable UI state must be treated as transient.

Implementation consequence: keep the 93-byte VCED bulk representation at
indices 0..92. Decode/encode PEG bytes 87..92 for DX11-compatible VCED, and
leave them unused for TX81Z. Do not append operator-enable to VCED or VMEM.
Maintain the four-bit operator-enable selection as separate transient editor
state, initialized to all-enabled on voice load and changed via VCED
parameter-change address 93. Preserve it across a multi-message transfer only
when the sender explicitly follows the bulk voice dump with that parameter
change; a plain stored voice dump is expected to restore all operators on.


### PCED update-path findings and remaining live-switch uncertainty

The original firmware's PCED SysEx receive handler is
`RECV_SYSEX_PCED`. It computes the incoming byte offset from
`MIDI_RX_DATA_COUNT` and stores each received byte into
`PFM_EDIT_BUF`; its handler body updates the receive checksum/count and
returns. It does not itself call `HI_CALL_15`, `HI_CALL_16`,
`F_B805`, or a note-stop routine. This establishes that merely receiving
the PCED data bytes is not the effect-mode transition point.

The firmware's performance-load/application path is different. The standard
performance load routine `LO_CALL_04` loads the selected performance into
`PFM_EDIT_BUF`, then calls `HI_CALL_13` and `HI_CALL_14`.
`HI_CALL_13` sends/normalizes the PCED data, updates ranges and instrument
state, and calls `F_B805`; `F_B805` reloads all eight instruments, updates
ranges, runs `F_91FE`, then calls `HI_CALL_15` followed by
`HI_CALL_16`. Thus a full performance application does reselect and
initialize the effect mode after rebuilding the instrument state.

The front-panel editing dispatcher contains a `C_C155` path that invokes
`HI_CALL_00`, `HI_CALL_01`, then `HI_CALL_15` and `HI_CALL_16`,
but the current trace has not yet tied that dispatcher entry to the specific
PCED EffectSelect field edit. It is therefore not safe to conclude that
every live EffectSelect edit immediately runs this path. Nor does the
available trace prove that the firmware drains all sounding notes before
the selector changes.

Current evidence supports these bounded conclusions only:
- A complete performance load/application rebuilds instrument state before
  selecting and cleaning up the effect mode.
- PCED SysEx byte reception alone only writes the edit buffer.
- An editor update path can explicitly rerun effect selection and cleanup,
  but the precise EffectSelect-to-dispatch mapping and active-note behavior
  remain unresolved.

Do not infer a host live-switch policy from the performance-load path alone.
The next firmware audit should identify the front-panel parameter table or
edit callback that maps the PCED effect-select byte to `C_C155` (or another
dispatch path), and inspect whether its caller stops notes or allows them
to continue.


### Front-panel selector descriptor audit (still not a proven callback)

The original firmware UI string table identifies the front-panel item
`S_EFFECT_SEL` as the performance/global Effect Select display item. Its
display descriptor ends in token `$17`; the surrounding `T_STRINGS_1`
table places it at entry `#26`. This is a UI descriptor, not the PCED byte
offset: the actual PCED field remains `PFM_EDIT_EFFECT = PFM_EDIT_BUF + 98`.

The generic parameter-edit path stores a selected parameter identifier in
`M7774`, writes the changed byte through the active pointer `M7781`, then
dispatches through `F_B563` / `C_BF4F` (or the non-performance-mode
dispatch table). One performance-mode dispatch case reaches `C_C155`,
which refreshes general state and calls `HI_CALL_15` / `HI_CALL_16`.
However, the current source trace has not yet proven that the
`S_EFFECT_SEL` UI descriptor's token `$17` routes to that case, nor that
the edited pointer is `PFM_EDIT_EFFECT` at that point.

Consequently the live-switch question remains open. The existence of a
front-panel Effect Select item and a generic effect-refresh dispatch path
does not prove they are connected in the way required to model active-note
retirement. Do not implement a live mode transition on this evidence alone.


### Front-panel Effect Select pointer and dispatch cross-check (2027-01-01)

A deeper read of the parameter-editor setup narrows the remaining question but
does not close it:

- The editor stores the active parameter address in `M7781`. In the
  ordinary voice-parameter path, `C_B242` selects an entry from
  `D_B61E`, adds its offset to `GET_VOICE_PTR`, and stores that pointer
  in `M7781`. This is distinct from the performance/global path.
- The performance parameter dispatcher at `C_B339` routes selected
  identifiers through `C_B2D7` or `C_B30A`. `C_B2D7` reads
  `D_B672`, bases the pointer at `PFM_EDIT_BUF`, and for a negative
  high-byte selector adds `12 * M7786` to the low-byte offset.
- In particular, identifier `$35` selects `D_B672[13] = $8B01`;
  that path therefore points to `PFM_EDIT_BUF + 1 + 12*M7786`, not
  to the global Effect Select byte at `PFM_EDIT_BUF + 98`. This is
  direct evidence that the numeric editor identifier cannot simply be
  equated with the PCED global field.
- The generic performance update table does contain a `$35` case that
  reaches `C_C155`, while the separate `C_BF4F` table has no `$17`
  entry. But the editor has multiple dispatch tables selected by
  `M7788`; seeing `$35 -> C_C155` in one table does not prove that
  the Effect Select UI item uses that identifier or that pointer.
- The `S_EFFECT_SEL` descriptor's terminal `$17` is consumed by the
  display-string machinery. It is not, by itself, an edit callback or
  PCED offset.

Therefore the precise UI-item -> editor identifier -> `M7781` pointer ->
update-dispatch chain is still not established. Nor has the caller's
handling of sounding notes been proven. Keep the live mode transition
unimplemented until that chain and the note-stop/key-off behavior are
identified from the firmware caller. The existing host-side concern remains:
`SetGlobals()` can change the selector while voices remain allocated, so
the host must eventually model a safe transition, but its retirement policy
must not be guessed from the setup/load path.


### Dispatch-table index correction (2027-01-01)

The adjacent parameter setup and post-edit dispatch tables were re-read together.
This corrects an ambiguity in the preceding cross-check:

- In the `F_B1DD` performance pointer-setup table, identifier `$35`
  selects `C_B326`; it does not select `C_C155`. Its special
  `C_B326` path forms a PCED pointer from `PFM_EDIT_BUF`, the
  selected part index, and the fixed field offset used by that editor.
- In the separate post-edit table reached when `M7788 == 0`, identifier
  `$34` dispatches to `C_C155`. That routine calls `HI_CALL_00`,
  `HI_CALL_01`, then `HI_CALL_15` and `HI_CALL_16`.
- When `M7788 != 0`, the post-edit dispatch instead goes through
  `C_BF4F`; that table does not contain a `$34` or `$35` entry
  leading to `C_C155`.
- The pointer-setup table and post-edit table therefore cannot be treated
  as one mapping. In particular, seeing `$34 -> C_C155` in the
  `M7788 == 0` post-edit table does not prove that the front-panel
  `S_EFFECT_SEL` item selects identifier `$34`, nor that its
  active pointer is `PFM_EDIT_EFFECT` at `PFM_EDIT_BUF + 98`.

This correction narrows the candidate callback but leaves the decisive
mapping unresolved. The front-panel item-to-editor-identifier mapping and
the behavior of active notes during that edit still need direct evidence.
No live mode-transition policy should be implemented from the dispatch
table alone.


### Menu display routing for Effect Select (2027-01-01)

The low-ROM display router establishes how the label is selected:

- When `M7788 == 0`, `C_9F1A` dispatches on `M7774` through
  `GETSTR_T1`; table index 26 resolves to `S_EFFECT_SEL`.
- `T_STRINGS_1` entry 26 is explicitly `S_EFFECT_SEL`. Its trailing
  `$17` remains a display-string token.
- When `M7788 == 1`, display routing instead enters `C_9F75` and
  uses `T_STRINGS_2` (including per-subfield offsets derived from
  `M7789`). When `M7788 >= 2`, it uses the separate `C_9FAC`
  routing path.
- Thus the display path confirms the menu item index, but still does not
  establish the editor parameter identifier passed to `F_B1DD`, nor the
  pointer in `M7781` at the moment of value change. Display selection and
  edit dispatch are separate stages.

The next trace must follow the key/edit-entry path that sets up the active
parameter after `C_9F1A` displays index 26. In particular, record the
values of `M7774`, `M7775`, `M7788`, `M7789`, and `M778C`
at entry to `F_B1DD`, and determine whether `M7781` resolves to
`PFM_EDIT_EFFECT` (PCED offset 98). Until that is known, do not change
live mode transition behavior.

### Candidate function-index `$1A` editor setup (2027-01-01)

The editor setup path was traced one step further, but it still does not
identify a safe Effect Select callback:

- In the low-ROM display path, `M7788 == 0` and `M7774 == $1A`
  select `T_STRINGS_1[26]`, i.e. `S_EFFECT_SEL`.
- If that same `M7774 == $1A` is passed to `F_B1DD` with
  `M7788 == 0`, its pointer-setup table falls into the
  `$18..$1E` range handled by `C_B2B4`. That routine selects
  `T_PARAM_RANGE[1]` as the pointer source. The table entry is
  `M7570`, not `PFM_EDIT_EFFECT`.
- With `M7788 != 0`, `F_B1DD` instead enters `C_B339`, where
  identifier `$1A` dispatches to `C_B4F7`. That path's pointer
  selection depends on `M7789` and may use a different
  `T_PARAM_RANGE` entry; it is not enough to infer the PCED global
  field without the actual runtime subfield index.
- This reinforces that the visible menu index alone is not the complete
  edit identifier. The same numeric value can enter different pointer
  setup paths according to `M7788`, and the selected address is not
  necessarily the Effect Select byte.

Do not interpret the above as proof that the firmware writes `M7570`
when the user edits Effect Select; it is a conditional path observation.
The missing link is the key handler/caller that establishes the active
`M7788`, `M7789`, and `M7774` before `F_B1DD` is invoked from
that specific front-panel menu item. The PCED offset-98 pointer and the
sounding-note behavior remain unproven.
#### Correction to the `$1A` pointer calculation

A closer decode of the range-dispatch table corrects the conditional
pointer calculation above. For `M7788 == 0`, `M7774 == $1A` falls
through the `$18` entry to `C_B29D`, not `C_B2B4`. `C_B29D`
subtracts `$14`, so `C_B2BD` selects `T_PARAM_RANGE[6]`.
That entry is `SYS_PCINF`; it is not `M7570` and not
`PFM_EDIT_EFFECT`. `M7788 != 0` takes the separate `C_B339`
dispatch and remains dependent on the runtime `M7789` subfield.

This remains a conditional decode of the generic editor entry point,
not proof that the front-panel Effect Select action invokes it with
these exact values. The prior statement that `$1A` selected
`T_PARAM_RANGE[1]` was incorrect and is superseded by this correction.
#### Correction: the menu selector is not `$1A`

The low-ROM display router's range table was decoded more carefully.
`C_9F64` handles incoming `M7774 == $34` (hex; decimal 52) and loads
`B = 26` before calling `GETSTR_T1`. `T_STRINGS_1` entry 26 is
`S_EFFECT_SEL`. Therefore the relevant menu-function value for this
display route is `$34`, not `$1A`. `$1A` would be a different input
through the 20..30 range handler and does not select entry 26.

This also means the earlier candidate analysis of `F_B1DD` with
`M7774 == $1A` is not evidence about the Effect Select edit action.
It is retained only as a conditional generic-editor example, not as a
trace of this menu item.

For completeness, `F_B1DD` with `M7788 == 0` dispatches identifier
`$34` to `C_B30A`; that routine selects a `D_B672`-based parameter
pointer according to `M778C`, not directly to the global PCED field
at offset 98. This is another reason not to equate the display menu
function value with the edited parameter identity. The actual caller
and active pointer used when changing the displayed Effect Select value
remain to be found; no live transition or note-retirement policy is
justified by the current trace.
#### Edit-event route cross-check for menu function `$34`

The key/edit event dispatcher in `hi.asm` provides a useful cross-check:
one path clamps `M7774` through `F_8CA9`, then passes the resulting
identifier in B to `F_B1DD`. `F_B1DD` first runs `F_B6BB` (which
normalizes `M778C` according to `M7788` and the identifier), then
selects its pointer-setup table from `M7788`.

If that event reaches `F_B1DD` with identifier `$34` and
`M7788 == 0`, the pointer table routes `$34` directly to `C_B2D7`
(the adjacent `$33` entry, not `$34`, routes to `C_B30A`). In
`C_B2D7`, subtracting `$28` selects `D_B672[12]`, whose word is
`$6203`. The routine loads `PFM_EDIT_BUF`, transfers the high byte
`$62` into B, and adds it to the base: `$62` is decimal 98. Since
the table word's high byte is non-negative, the per-instrument
`12*M7786` adjustment is not taken. The resulting pointer is therefore
`PFM_EDIT_BUF + 98`, i.e. `PFM_EDIT_EFFECT`, independent of
`M778C` on this branch.

This is a conditional but exact pointer result for the `$34`,
`M7788 == 0` editor setup. The remaining caller trace must establish
that the front-panel Effect Select adjustment actually enters
`F_B1DD` in that state. Do not infer active-note behavior from the
pointer setup alone.

## Front-panel value-write and post-edit effect dispatch (2027-01-01 follow-up)

Firmware reference: `raybellis/TX81Z` commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`, primarily `hi.asm`.

The generic value-write path now has a firmer, but still conditional, trace:

- The value is stored through the active pointer in `M7781` (`STAA ,X`), then
  `F_B563` applies the parameter-specific range handling.
- With `M7788 == 0`, the post-write dispatch table at `hi.asm` around
  lines 8301-8386 selects a handler using `M7774`.
- Its `$34` entry selects handler 22, `C_C155`.
- `C_C155` calls `HI_CALL_00`, `HI_CALL_01`, disables the ECMI interrupt
  around `HI_CALL_15` and `HI_CALL_16`, restores ECMI, then returns through
  `C_C16F` (which marks `PFM_EDITED` and refreshes the display via
  `C_C0E4`).
- This establishes that a value write dispatched under `M7774 == $34` triggers
  effect re-evaluation and the corresponding old-mode cleanup. It is stronger
  evidence than the display descriptor alone.

The pointer question is now resolved for the generic editor setup
condition: with `M7774 == $34` and `M7788 == 0`, `F_B1DD` routes
to `C_B2D7`, which sets `M7781 = PFM_EDIT_BUF + 98`
(`PFM_EDIT_EFFECT`). The display route, pointer-setup route, and
post-write dispatch route remain distinct mechanisms, but their
`$34` paths are now consistent with editing the global Effect Select
byte. The remaining uncertainty is whether the actual front-panel menu
entry reaches this exact state before the value adjustment.

The two setup calls in `C_C155` have now been expanded:

- `HI_CALL_00` disables the OPZ IRQ while it reinitializes per-voice OPZ
  register state. Its `F_915E/F_9169` loop writes `$FE` to the four
  per-operator D1L/RR register groups for each of the eight OPZ voices, then
  restores selected DT2/D2R bits from the voice-register shadow. This is
  meaningful live voice reconfiguration, but is not itself a `NOTE_STOP`
  call.
- `HI_CALL_01` first calls `HI_CALL_16`, then clears several firmware
  working/state arrays, initializes their sentinel values, and calls
  `F_993C` and `F_995A`:
  - `F_993C` converts eight per-instrument controller/volume shadow values
    at `M7EE9` from their source bytes, then resets the eight
    `M7F08` instrument-controller values through `RESET_INST_CC`.
  - `F_995A` clears the `M7F89..M7F98` instrument/channel assignment bitmap,
    sets its rebuild flag, and reconstructs the bitmap from the active
    performance's eight 12-byte instrument records (or from the system
    receive channel outside performance mode). It does not call `NOTE_STOP`.

Thus the selector post-edit path does more than just change a dispatch flag:
it reinitializes OPZ voice register state and clears/rebuilds related runtime
state. Still, no explicit MIDI note-off or `NOTE_STOP` is visible in the
`C_C155` call sequence itself. Because the OPZ register rewrite changes operator D1L/RR settings, it would
be unsafe to infer that active notes are unaffected. Sounding-note behavior
cannot yet be classified as retained, released, or cut off.

No direct `NOTE_STOP` call appears in the body of `C_C155`. However, the OPZ register rewrite and runtime-state rebuild may affect active
voices indirectly, so this is not proof that no note-release behavior occurs. Sounding-note
retention/release semantics remain unproven. Do not implement a live host mode
transition based on this trace alone.

Host integration constraint: MiniTX81z retains the MiniDexed user interface,
including its display and physical buttons. TX81Z-specific editing and effect
selection must be presented through the MiniDexed menu/input framework; do not
recreate or require the original TX81Z front panel.

#### Exact correction: `$34` pointer-table entries and effect-byte mismatch

The `D_B672` table was re-read directly from the pinned firmware source. Its
zero-based entries are:

- `D_B672[12] = $6203`
- `D_B672[13] = $8B01`
- `D_B672[14] = $630B`

The earlier interpretation of the `$34` pointer path was wrong in two
ways: the `F_B1DD` table maps `$34` to `C_B2D7` (while `$33`
maps to `C_B30A`), and `D_B672[12] = $6203` encodes offset 98,
not offset 3. In `C_B2D7`, the high byte `$62` becomes the offset
added to `PFM_EDIT_BUF`; the low byte `$03` is stored as the
parameter range. The pointer is consequently
`PFM_EDIT_BUF + 98 = PFM_EDIT_EFFECT`. The alternate `C_B30A`
per-instrument mapping does not apply to identifier `$34`.

The separate post-write dispatch table around `hi.asm` lines 8301-8386 does
contain `$34 -> C_C155`, but only after the value has already been stored
through `M7781`. This does not prove that the global Effect Select byte was
the value written. In particular, the display router's `$34` label,
`F_B1DD`'s pointer setup, and the post-write handler table are separate
mechanisms. The current trace therefore does **not** establish the real
front-panel write route for global Effect Select.

The `F_B931` navigation/post-edit table is a fourth, separate table: its
entries include `$3C -> C_BA10` and `$3D -> C_BA19`, but it has no `$34`
entry. Do not cite that table as the `$34 -> C_C155` post-write dispatch;
that mapping belongs to the table at `F_B563`'s caller around lines
8301-8386.

The remaining menu-entry trace must establish the caller's runtime
state before value adjustment, particularly whether it enters
`F_B1DD` with `M7774 = $34` and `M7788 = 0`. Under exactly those
conditions, the pointer calculation is now verified as
`M7781 = PFM_EDIT_BUF + 98 = PFM_EDIT_EFFECT`. The caller and
sounding-note behavior remain to be established; the pointer result alone
does not justify a live mode transition or note-retirement policy.

#### Display token and verified pointer route

The low-ROM display path identifies the label. `S_EFFECT_SEL` carries
display token `$17`, which selects `SHOW_FX_TYPE` in `T_SHOW_FUNCS`.
`SHOW_FX_TYPE` calls `PUT_EQ_LOOKUP_PTR`, which reads the byte at
`M7781`, then uses that byte to index `T_FX_TYPE`
(`Off`, `Delay`, `Pan`, `Chord`). The renderer therefore reads
through the active pointer rather than directly addressing the global field.

The pointer calculation is no longer unresolved: the generic
`F_B1DD` `$34` route with `M7788 == 0` resolves to global PCED
offset 98, as detailed in the verified correction below. What remains
unproven is whether the physical front-panel selector enters that exact
editor state when its value is changed.

Also note that `HI_CALL_15` is the only direct `PFM_EDIT_EFFECT` read
found in the high-ROM source search so far; the display code reads
indirectly through `M7781`. This is not proof that no other bank or
indirect address calculation accesses the field.

### Verified Effect Select pointer calculation correction (2027-01-01)

The pinned `hi.asm` pointer table at `F_B1DD` maps identifier
`$34` to `C_B2D7` when `M7788 == 0`. The adjacent identifier
`$33` maps to `C_B30A`; earlier notes conflated these two entries.

For the `$34` path, `C_B2D7` subtracts `$28`, selects
`D_B672[12] = $6203`, stores the low byte `$03` as the range
value, then uses the high byte `$62` (decimal 98) as the offset
from `PFM_EDIT_BUF`. The high byte is non-negative, so the
per-instrument `12*M7786` adjustment is skipped. Thus, whenever
`F_B1DD` is entered with `B = $34` and `M7788 = 0`,
`M7781` is set to `PFM_EDIT_BUF + 98`, exactly
`PFM_EDIT_EFFECT`, irrespective of `M778C`.

This resolves the pointer calculation, not the complete menu-entry
trace: the remaining check is to prove that the physical front-panel
Effect Select adjustment invokes `F_B1DD` with those state values.
The post-write `$34 -> C_C155` path then follows after the byte is
written. The active-note outcome remains unproven: `C_C155` has no
direct `NOTE_STOP` call in its body, but its OPZ register rewrite and
runtime-state rebuild make it unsafe to claim that sounding notes are
retained or released. No live host mode-transition policy should be
implemented until the note/key-off semantics are established.


### Physical key-handler route to the Effect Select editor (2027-01-01)

The pinned firmware's front-panel switch handler in `hi.asm` provides
a concrete route into the generic performance editor:

- `F_89F9` calls `READ_SWITCHES`; `F_8A08` dispatches the returned
  switch code according to the current operating mode (`M7772`).
- In the `C_8ACA` key-dispatch table, the event branch labelled 26
  enters the range-adjustment path at `hi.asm` lines 1653-1661.
- That path sets the permitted identifier range to `$28..$35`,
  passes the current `M7774` through `F_8CA9`, then calls
  `F_8D1D` and `F_B1DD`. The resulting identifier is therefore
  supplied to the editor pointer setup, not merely to the display router.
- For the Effect Select identifier `$34`, `F_B1DD` with
  `M7788 == 0` selects `C_B2D7`. As established above,
  `C_B2D7` sets `M7781 = PFM_EDIT_BUF + 98 =
  PFM_EDIT_EFFECT`.
- The separate value-write path stores the edited byte through the
  active `M7781` pointer, calls `F_B563`, then dispatches on
  `M7774`. In the `M7788 == 0` table, `$34` selects
  `C_C155`, which runs `HI_CALL_00`, `HI_CALL_01`,
  `HI_CALL_15`, and `HI_CALL_16`.

This closes the main UI/editor identity gap: the front-panel key
handler has a path that selects the `$28..$35` editor range, and the
`$34` member resolves to the global PCED Effect Select byte. The
firmware's display route independently renders `S_EFFECT_SEL` for
the corresponding menu item. The path is still conditional on the
performance/global editor state (`M7788 == 0)); the route does not
justify treating unrelated editor modes as equivalent.

#### Sounding-note result — verified key-off (2027-01-01)

The pinned firmware source resolves the previously open question. The
statement above that no direct key-off operation had been established is
superseded by the trace below.

C_C155 calls HI_CALL_00 before rebuilding runtime state. In hi.asm:

- HI_CALL_00 calls F_915E, then writes values 0..7 to OPZ register $08
  (see lines 2461-2475).
- OPZ register $08 is the channel key-on register: its low three bits
  select one of eight channels and its operator-enable bits occupy the
  upper portion. With values 0..7, all operator-enable bits are zero.
  Each write therefore keys off the selected channel; the loop keys off
  all eight OPZ channels.
- Only after that all-channel key-off does HI_CALL_00 re-enable the
  OPZ IRQ and return. C_C155 then calls HI_CALL_01, followed by
  HI_CALL_15 and HI_CALL_16.

This is not a normal per-note release path. NOTE_STOP performs
instrument/note ownership lookup and clears the selected voice's key
state; HI_CALL_00 instead sends key-off for every OPZ channel without
filtering by note or instrument. Therefore changing the global Effect
Select through the verified $34 -> C_C155 path interrupts all notes
currently sounding on the eight OPZ channels. Do not model this as
preserving voices or merely releasing the affected effect's voices.

For the host implementation, this establishes the original transition's
observable note behavior: an Effect Select change causes a global
all-channel key-off before effect reinitialization. It does not establish
that every host runtime mode should reproduce this disruptive behavior
without regard to its own voice allocator; any implementation must make
the transition atomic with respect to note ownership and must not leave
stale host voices marked active after issuing the equivalent key-offs.

### Host Effect Select transition and allocator ownership (2027-01-01)

The firmware key-off finding is now reflected in the host engine. In
`CTX81ZEngine::SetGlobals`, a changed `EffectSelect` invokes
`KeyOffAllChannelsForEffectChangeUnlocked` before committing the updated
performance globals.

- The host sends OPZ register `$08` key-off values `0..7` to every channel
  on every installed chip (one chip for the original TX81Z configuration;
  all four chips for the expanded 32-channel host pool).
- Only after every write succeeds does `ResetSlotOwnershipUnlocked` clear
  allocator slots, mono-note ownership, Delay scheduler events, and Delay
  source tracking.
- If any key-off write fails, the selector is not committed and the host
  ownership state is retained for a retry. Some earlier channels may
  already have received key-off; the retry safely repeats the complete
  all-channel sequence.
- A change to `AssignMode` without an Effect Select change continues to
  use the existing `ClearSlotsUnlocked` path.

Regression coverage verifies the eight writes and their channel values,
active-note retirement and Note Off invalidation, retry after an injected
bus failure (including unchanged selector/ownership), and all 32 writes
across the four-chip configuration.

Host CI passed both push and pull-request runs for commit
`acc02e015a6a4eb42c218f142feca436e6168de1`.

Earlier statements in this document that the host live transition must
remain unimplemented are superseded for the `SetGlobals` Effect Select
path by this implementation. This does not claim that every possible UI,
SysEx, or future effect-selection entry point is already wired to this
setter; those call paths still need auditing.
#### MiniDexed UI route to the host transition (2027-01-01)

The active MiniDexed menu code is connected to the corrected engine setter:

- `src/uimenu.cpp` handles `MenuEventStepDown` / `MenuEventStepUp` for the
  TX81Z performance-global editor. Parameter index 2 changes
  `globals.EffectSelect` and calls `CMiniDexed::SetTX81ZGlobals`.
- `src/minidexed.cpp` implements `SetTX81ZGlobals` by forwarding to the
  selected tone generator's `CTX81ZEngine::SetGlobals`.
- Therefore the existing MiniDexed menu edit path now invokes the
  all-channel key-off and ownership-reset transition. No replacement
  TX81Z front-panel UI or alternate button/display model is introduced.

This audit confirms the menu setter route. It does not imply that loading a
performance SysEx dump uses the same setter: the receive path loads a full
performance edit through `LoadPerformanceEdit`, which already clears slots
before replacing the performance.
#### Additional performance-loading routes (2027-01-01)

The Effect Select transition is also applied when a complete active
performance is replaced through the engine's other two activation paths:

- `LoadPerformanceEdit` parses the incoming PCED and compares its
  `EffectSelect` with the current performance. If changed, it performs
  the all-channel key-off before installing the new PCED; otherwise it
  retains the existing active-slot cleanup path. This covers the
  MiniDexed SysEx receive route in `CMiniDexed::processSysEx`.
- `SetPerformance` performs the same comparison when activating an entry
  from the already-loaded performance bank. A changed selector invokes
  all-channel key-off before the new performance becomes current.
- `LoadPerformanceBank` itself only stages the bank and does not activate
  a performance, so it does not change the active selector or voices.
- Part/voice edits that do not change the global Effect Select retain
  their existing targeted slot-release behavior.

Regression tests cover the PCED-load route (including key-off failure and
retry while preserving the previous selector and voice ownership) and
stored-performance activation (eight channel key-off writes before the
new performance is active). The push host-test workflow passed for
`0a5bb5be3f70e459e599915c1dc86e6a053c75a7`; the corresponding PR run was
still in progress when this note was prepared.
## Native record lifecycle and interrupt ordering (2027-01-01)

The HI-bank source was also rechecked at the actual record/timer entry points.
These routines establish the event contract that the live engine must preserve:

- F_EA0E is called for the selected first performance instrument before
  NOTE_START. It first checks M776B & $10 and the source note against the
  part's performance key range through F_8831. It then selects the first
  free record in M7751..M7754; if all four are occupied it clears record
  zero and calls F_E821 to stop the instrument's existing notes before
  reusing that record. The initial record level is derived from EF1L,
  M00F1 (the note-indexed D_VELOCITY_MAP value), and the firmware's
  saturating threshold $78. MIDI NOTE_VELOCITY is not the input to this
  initial calculation.
- The record stores the source note, initial feedback accumulator, echo count
  one, stop count zero, and an echo countdown of EF1T + 1. It enables the
  timer service through M776B bit zero.
- F_EA9B is called on source Note Off. It checks the same selected
  performance instrument and note range, finds the first record whose source
  note matches and whose stop flag is clear, sets the stop flag, and sets an
  independent stop countdown to EF1T + 1. It does not cancel the record's
  pending echo recurrence.
- F_EAE6 is reached from the Timer 1 Output Compare interrupt only when
  M776B bit zero is set. It clears that bit while servicing all four
  records, re-enables it when an active record remains, and processes each
  record's echo countdown before its stop countdown. Echo and stop are
  separate event streams and can both become due during one service call.
- F_EB28 advances the source pitch by EF1P - 24 once for each echo index,
  folding the result by octaves into the firmware's valid note range. It
  selects the M0058 instrument selector from the echo index, calls NOTE_START
  using the stored feedback accumulator as M00F1, increments the echo count,
  and advances feedback by the D_EBA9 step selected by EF1F. The record is
  retired when that recurrence overflows or reaches $78.
- F_EBB1 uses the independent stop count to calculate the corresponding
  generated note, selects the same M0058 echo-index code, and calls NOTE_STOP.
  It clears the source-note field only when the final stop has completed and
  feedback recurrence has already ended; otherwise it reloads the stop countdown.

The firmware timer is not equivalent to a wall-clock queue that emits one
velocity-scaled note. A live adapter must preserve the four record identities,
both countdowns, record-specific feedback and echo index, and the exact
generated-note ownership. If an OPZ write fails, it must retry that specific
event without committing the associated countdown or discarding the record.

This section records source-level semantics only. The current live engine still
uses the provisional scheduler; it does not yet route these native events
through the per-chip F_A155 operator-level path.
## Reset-time seed values verified from RESET (2027-01-01)

The previously open question about the initial CMI/refresh seed can be
narrowed from the firmware reset path. RESET explicitly clears CPU RAM
$0040..$00FF with a 0xC0-byte zeroing loop before SYS_INIT and the
performance/effect initialization calls. Therefore the CPU-RAM phase byte
M006D starts at zero. The system-RAM Delay fields are also initialized by
the effect-mode setup path; however, the source's RESET loop does not cover
system RAM, so system-RAM state must be traced through those setup calls
rather than assumed cleared by this loop.

For the specific refresh scheduler bytes in system RAM, the HI-bank source
shows no explicit write to M0091 before F_A68F first toggles it, and no
explicit write to M7767 before the first Delay Note On tests it. The reset
and setup call graph therefore still needs to establish their initial values
before those are used as live seeds. Do not infer their initial values from
the CPU-RAM clearing loop.

The CMI phase implication is exact once M006D=0 is established: the first
CMI executes COM M006D and enters the negative branch; the next CMI enters
the nonnegative branch that contains the Delay M7767 gate. This matches
the scheduler's distinction between the next eligible and ineligible CMI
branch, but the initial per-chip extension policy still needs to define
how the single-chip firmware phase is replicated across four independent
OPZs.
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
  `$07`, through the eight-value scale table `D_9D89`. It is laid out
  with an eight-byte part stride and four operator entries.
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
   `M7753[part]` table contribution and saturate again.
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
   set. The output register selector is `0x60 + M0097`, not `M0090`.
   This operation is implemented separately as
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

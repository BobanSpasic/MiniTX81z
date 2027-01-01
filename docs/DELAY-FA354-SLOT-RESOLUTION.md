# DX11 Delay slot routing: F_A354, M7846, M7850 and M7851

## Scope and source

This note records the slot-routing state used by the firmware's per-note
operator-level routine. It is based on
`raybellis/TX81Z/hi.asm` at commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`, especially
`HI_CALL_0F`, `F_A354`, `F_8525`, and `F_9D91`.

This is a source audit, not a claim that the live MiniTX81z Delay voice path
uses these values. The existing pure `ResolveF_A354Slot` helper reproduces
the final redirection rule, but the performance snapshot does not yet build
the three arrays from the same firmware inputs.

## How HI_CALL_0F builds the state

In performance-edit mode (`M7772 & 0x04`), `HI_CALL_0F` first expands
the eight `M00F6` allocation counts into the physical-slot owner map
`M793B`. It then performs two distinct scans:

1. It scans the eight `M00F6` entries by **performance instrument index**
   (0..7). The first two nonzero entries are stored as instrument indices in
   `M784E` and `M784F`. These are not physical OPZ channel numbers.
2. It scans the eight physical slots in ascending order. For each slot it
   reads `M793B[slot]`; a negative owner produces `M7846[slot] = 0`.
   Otherwise it reads the owning part's LFO Select value from
   `PFM_EDIT_BUF[part * 12 + $0A]`.

LFO Select 0 produces `M7846[slot] = 0`. Select 1 or 2 is encoded with
the corresponding **instrument index** from `M784E` or `M784F`:
`(instrumentIndex * 4) + select`, provided that instrument exists.
Select 3 is stored as 3.

After these entries are prepared, `M7850` and `M7851` are initialized
to `0xFF`. A second ascending physical-slot scan finds the first slot whose
`M7846[slot] & 3` is 1 and stores that physical slot in `M7850`; it
similarly stores the first selector-2 slot in `M7851`. Thus the high bits
of `M7846` identify a performance instrument voice, while `M7850` and
`M7851` identify physical channels that consume the shared LFO routes.

The source voice identity comes from the performance instrument allocation;
the shared physical-channel source used by `F_A354` comes from the
per-slot routing scan. These are separate mappings and must not be
substituted for one another.

### Special two-instrument editor override

The LFO routing derivation above is performed after the allocation map is
built. It is not itself gated by `M7772 & 0x04`.

There is a later special-case override when the performance-edit bit is
clear and the UI state is `M7774 == 0x1A` with `M7788 != 0`. That branch
fills `M793B` with the editor's special ownership value, fills all eight
`M7846` entries with selector 1, and sets `M7850 = 0`,
`M7851 = 0xFF`. Other non-performance UI paths continue through
`F_C7FF`; they must not be assumed to use this two-instrument override.

The host snapshot builder models the ordinary performance-derived routing
from PCED LFO Select values and MaxNotes allocation counts. The special
two-instrument editor override remains outside that builder until its
UI-state predicates and ownership semantics are represented by an explicit
API input.

## How F_A354 consumes it

`F_A354` receives the incoming physical slot in B:

1. Read `M7846[inputSlot] & 3`.
2. Selector 0 or 3 keeps the incoming slot.
3. Selector 1 selects `M7850`; selector 2 selects `M7851`.
4. If the selected shared source byte has its sign bit set (normally
   `0xFF`, meaning unavailable), fall back to the incoming slot.
5. Otherwise use the selected source slot as `M0084`.

The resulting `M0084` is the firmware slot used by the remainder of
`F_A155`. It can differ from the original incoming slot. The same
`M7846` selector and shared-source state are also consulted by other
firmware paths, including `F_8525` and `F_9D91`; these values are not
exclusive to Delay.

## M7873 lifecycle and timing boundary

`M7873` is not built once from a voice or performance. The second phase of
`F_A68F` refreshes its 32 entries from the current dynamic operator state:
`M7853`, the `M7D23` values, the per-slot `M7913` branch flags, and,
for selected branches, `M7D2B`. The refreshed value is stored at
`M7873[M0090]` and is immediately combined with `M78A3[M0090]` for
the OPZ register write.

The note-start path `F_A155` also reads the current `M7873` value when it
writes the note's operator level. Thus the table is shared, mutable firmware
state whose value depends on the CMI/effect refresh lifecycle. A static
per-note reconstruction from VCED/PCED alone would be incorrect.

The existing host helpers correctly separate the base `M78A3` calculation
from the dynamic `M7873` addition. They are not yet connected to a
firmware-equivalent refresh scheduler or shared live table.

## Host integration decision

The final redirection rule is implemented by
`CTX81ZDelayVoiceSnapshot::ResolveF_A354Slot`. The snapshot builder now constructs `M784E`/`M784F` from the first two
nonzero PCED MaxNotes instrument indices. It constructs each `M7846`
entry from the owning part's LFO Select value and encodes the selected
instrument index in bits 2..4. The first physical slot using each selector
becomes the corresponding shared source in `M7850`/`M7851`. Tests
exercise a two-slot LFO1 source and a separate LFO2 source, as well as
unallocated-slot defaults.

The special two-instrument editor override remains unmodeled because its
UI-state predicates are not currently an input to the snapshot builder.
Keep that distinction explicit rather than silently applying the override
to all non-performance-edit states.

Do not connect the live Delay voice path until the `M7873` shared-state
lifecycle and its CMI refresh ordering are also represented. No hardware
or audible DX11 comparison has been performed.

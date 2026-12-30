# DX11 Delay dynamic operator table: M7873 refresh lifecycle

## Source scope

This note records the firmware update cadence and consumers of the 32-byte
`M7873` dynamic operator table. Source is
`raybellis/TX81Z/hi.asm` at commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad`, particularly the CMI handler,
`F_A68F`, `F_A155`, and the post-note-start polling path.

This is a software-source audit. It does not claim that the current host
Delay implementation has the same timer phase, interrupt cadence, or
audible output.

## What F_A68F does

Each call to `F_A68F` performs two related refresh phases:

1. It refreshes the eight controller-side values (`M7D23`, `M7D2B`,
   and `M7893`) for the selected four-slot half.
2. It refreshes the corresponding 16 `M7873` entries and writes their
   combined output with `M78A3`.

The two halves cover all 32 operator/physical-slot entries. The destination
is `M0090`, the complete operator-major table index 0..31; the dynamic
value is stored at `M7873[M0090]`. The write uses register
`0x60 + M0090`.

The table is mutable shared state. It is not a function of VCED/PCED alone:
it also depends on the current controller-derived `M7D23`/`M7D2B`,
`M7913`, effect flags, and per-part effect contribution `M7753`.

## CMI refresh cadence

The CMI handler toggles `M006D` on every CMI entry. Only one of the two
alternating branches runs the periodic Delay refresh gate.

On the branch that reaches the gate:

- If `M776B & 0x02` is clear, the firmware calls `F_ECFE` and then
  `F_A68F` on that CMI.
- If the bit is set and `M7767` is nonzero, it decrements `M7767` and
  skips `F_A68F` for that visit.
- If the bit is set and `M7767` is zero, it calls `F_ECFE` and then
  `F_A68F`.

The other alternating CMI branch does not run this gate; it executes the
other effect/voice maintenance routines and then rejoins at `F_A94B`.
Consequently, the decrement is not performed on every CMI. The exact wall
clock refresh interval depends on the CMI period and the phase of
`M006D`; it must not be inferred from the Timer 2 divisor alone.

## Note-start refresh burst

After processing a Note On, the main polling path checks `M776B & 0x02`.
If the bit is set and `M7767 == 0`, it sets `M7767 = 3`. If `EF2D`
is zero it first calls `F_ECFE`; it then calls `F_A68F` twice
consecutively.

This is a separate refresh trigger from the alternating CMI gate. The
counter value of three then causes the periodic branch to skip its next
three eligible visits while decrementing the counter. The following
eligible visit performs the normal `F_ECFE` + `F_A68F` refresh.

When the Delay effect bit is clear, the note-start burst does not run.

## Note-start consumer

`F_A155` calls `F_A354` to resolve the physical slot, calculates the
note-specific base level `M78A3`, then adds the current
`M7873[M0080]` unless the base is the `0xFF` disabled-operator
sentinel. It saturates, halves, and writes the operator register.

Therefore the note-start result depends on whichever `M7873` state was
most recently produced by the CMI refresh or note-start refresh burst.
Reconstructing a fresh dynamic value solely from the incoming note and
voice parameters would not reproduce this stateful dependency.

## Host implementation boundary

The existing `CTX81ZDelayFirmwareRefresh::UpdateHalf` models the ordered
arithmetic and register writes for one half-refresh when supplied with a
coherent input snapshot. `CTX81ZDelayVoiceSnapshot::CalculateNoteSlot`
consumes a caller-supplied 32-byte dynamic table.

The host does not yet own a firmware-equivalent `M006D` phase,
`M7767` countdown, note-start burst coordinator, or shared persistent
`M7873` table. Those pieces must be represented and tested before wiring
the refresh into live Delay note handling. In particular, do not replace
the current explicit dynamic-table input with a static value derived from
the voice snapshot.

No hardware or audible DX11 comparison has been performed.

# DX11 effect groups and EFSEL mapping

## Scope and primary source

This note records the DX11/V2-specific effect-memory format. The primary
reference is the Yamaha DX11 Service Manual, MIDI Data Format section and
appended parameter tables:

- MIDI effect parameter change and group numbers: section 3.1.5.
- System setup bulk dump and EFG1..EFG4 transfer: section 3.4.
- EFG bulk identifiers and 55-byte payload size: appended table, system setup
  data (LM 8976S2 through LM 8976S5).
- PCED parameter 98 and EFSEL encoding: appended table, additional
  performance parameters and note 1.

Reference copy:
https://analogpolyphonic.com/public/files/yamaha-dx11-service-manual.pdf

The DX11 service manual identifies four independent effect groups:
EFG1, EFG2, EFG3 and EFG4. Each group contains its own Delay, Pan and Chord
data. This is not four copies of one effect type; each 55-byte group contains
the seven Delay/Pan bytes followed by 48 chord bytes.

## Bulk SysEx group identity

The four universal bulk messages use format 7E, payload length 65 (10-byte
LM identifier plus 55 effect bytes), and these identifiers:

| Host group index | Yamaha group | LM identifier |
|---:|---|---|
| 0 | EFG1 | LM  8976S2 |
| 1 | EFG2 | LM  8976S3 |
| 2 | EFG3 | LM  8976S4 |
| 3 | EFG4 | LM  8976S5 |

The existing `ParseEffectGroup`, `BuildEffectGroup` and
`TEffectMemoryBank` implementation follows this mapping. The memory-bank
index is zero-based; it is not the PCED EFSEL value.

The DX11 single-parameter Effect Parameter Change message selects a group
through its parameter-number byte:

| Parameter number | Yamaha group | Host group index |
|---:|---|---:|
| 124 | EFG1 | 0 |
| 120 | EFG2 | 1 |
| 121 | EFG3 | 2 |
| 122 | EFG4 | 3 |

The parser and outbound builder use the same four-group mapping. The
outbound `BuildEffectParameterChange` helper emits the appropriate selector
byte and the complete 8-byte checksum-free message. Both parsing and building
validate the parameter-specific value range: Delay time 0..127, pitch 0..48,
feedback 0..7, level 0..99; Pan source 0..2, direction 0..1, range 0..99;
and each chord-note byte 0..49.

The bulk `BuildEffectGroup` path now applies those same semantic limits to
all 55 payload bytes before constructing the Yamaha universal bulk message.
This prevents the host from generating a syntactically valid dump that its
own effect-memory loader would reject. Regression tests cover all four
selector bytes, round-trip parsing, and invalid boundary values in
`tests/tx81zsysex_test.cpp`.

## PCED EFSEL and PMEM packing

PCED parameter 98 is EFSEL, with valid values 0..12:

- 0 = off.
- For each group, values select Delay, Pan, Chord in that order.
- Formula: `EFSEL = (EFSEL2 * 3) + EFSEL1`, where EFSEL2 is the
  zero-based group number 0..3 and EFSEL1 is 0 (off), 1 (Delay), 2 (Pan),
  or 3 (Chord).

The resulting selection table is:

| PCED EFSEL | Selected function |
|---:|---|
| 0 | Off |
| 1–3 | Delay1 / Pan1 / Chord1 |
| 4–6 | Delay2 / Pan2 / Chord2 |
| 7–9 | Delay3 / Pan3 / Chord3 |
| 10–12 | Delay4 / Pan4 / Chord4 |

In the 76-byte PMEM performance-memory representation:

- Byte 64 bits 4..5 carry EFSEL2 (group index); bits 0..3 carry MTTBL.
- Byte 65 bits 1..2 carry EFSEL1; bits 3..6 carry KEY; bit 0 carries
  ASMODE.
- A nonzero EFSEL2 with EFSEL1 equal to zero is normalized to Off.

The current `CTX81ZPerformance::LoadPMEM` and `ExportPMEM` conversion
implements this packing, and the performance regression test round-trips all
13 PCED EFSEL values. The factory-performance fixtures also exercise each of
the four Chord groups.

## Important firmware-source boundary

The available `raybellis/TX81Z` firmware source is TX81Z firmware, not a
complete DX11 firmware implementation. Its RAM map defines one active
55-byte `EFFECTS_PARAMS` image, and its `HI_CALL_15` routine reads the
TX81Z-compatible `PFM_EDIT_EFFECT` selector as 1 (Delay), 2 (Pan), or
3 (Chord). The DX11 service manual explicitly documents the compatibility
reduction when DX11 PMEM/PCED data is transferred to a TX81Z: the four
Delay groups collapse to Delay, the four Pan groups to Pan, and the four
Chord groups to Chord; for PCED compatibility, selections 2..4 groups are
reduced to Chord.

Consequently, the TX81Z firmware's one active image and three-way selector
cannot establish the DX11 runtime's four-bank selection/copy lifecycle.
It is valid evidence for the TX81Z compatibility path only. Do not use
`HI_CALL_15` or the single `EFFECTS_PARAMS` RAM block as proof that DX11
EFSEL values 1..12 are equivalent to firmware selector values 1..3.

## Multi-chip Pan LFO host-policy regression

The host regression suite now exercises active Pan voices on both the first and
second OPZ chips. It verifies that the current implementation reads the LFO
sample from chip 0 once per audio update and applies the resulting extreme-pan
gain to voices on both chips. Center-return/non-compounding behavior is covered
by a separate single-chip regression. These are tests of the implementation's
present host-side policy, not evidence that a real four-chip DX11 uses a chip-0
master LFO or phase-coherent LFOs. The hardware topology remains unresolved;
retain that distinction in any future compatibility claims.

## Current native Pan runtime boundary

The host engine currently implements the non-LFO Pan sources during note
allocation. For LFO Pan, it samples the primary LFO exposed by driver/chip 0
once per audio update and applies that same position to active voices on all
chips. The implementation rebuilds each part's base volume from its PCED
volume and live Volume/Expression controller state before applying the Pan
gain, so repeated LFO updates do not compound attenuation.

This is an explicit host-side common-modulator policy, not a verified
reconstruction of the DX11 firmware's internal Pan modulation topology.
The available TX81Z firmware source does not document the DX11 Pan LFO path,
and the current engine regression test exercises the single-chip case only.
In particular, it does not establish whether a four-chip DX11 implementation
uses one phase-coherent shared LFO, one chip's LFO as a master, or independent
per-chip LFO samples. Keep the current policy visible and covered by tests,
but do not describe multi-chip Pan phase behavior as hardware-verified until
DX11-specific firmware evidence or a real-hardware capture is available.

## Integration decision

Keep these concepts separate until DX11-specific runtime evidence is found:

1. Four stored DX11 EFG images, loaded by S2..S5 SysEx.
2. PCED EFSEL 0..12, which identifies both effect type and group.
3. The TX81Z-compatible active 55-byte `EFFECTS_PARAMS` image and
   three-way `PFM_EDIT_EFFECT` selector.
4. The host engine's currently selected effect abstraction.

The current four-memory parser and PMEM mapping are supported by the DX11
service manual. The exact DX11 runtime operation that selects/copies an EFG
into the active effect image remains unproven by the available TX81Z firmware
source. Keep the Delay runtime disconnected from any inferred adapter until
that lifecycle is established from DX11-specific firmware or a verified
hardware trace.

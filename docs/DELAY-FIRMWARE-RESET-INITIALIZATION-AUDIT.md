# DX11 Delay firmware reset and first-refresh initialization audit

## Source

This audit is based on the TX81Z firmware source at
`raybellis/TX81Z`, revision
`0e79f4c32c78cc1a2602a201be62350299cad5ad`, principally `hi.asm`
and `inc/ram.asm`.

## Reset path established

The reset routine disables interrupts, initializes the OPZ, and clears CPU
RAM `$0040-$00FF` before calling:

1. `MIDI_INIT`
2. `SYS_INIT`
3. `F_C548`
4. optionally `LOAD_INSTRUMENTS` and `SET_ALL_RANGES` when performance
   mode is selected
5. `HI_CALL_00`
6. `HI_CALL_01`
7. `F_91FE`

The clear loop does **not** cover the system RAM region containing
`M7873`, `M78A3`, `M0091`'s separate CPU-RAM address, or the
per-operator state at `M7D1B`. More precisely, `M0091` is in the cleared
CPU RAM range and therefore starts at zero after reset. The system-RAM
objects do not receive a blanket zero from that loop.

`HI_CALL_01` clears and seeds voice-slot and note bookkeeping regions
(`M7CE3` onward and `M7F29` onward); it does not initialize
`M7873` or `M78A3`. `F_C548` initializes editor/system settings and
clamps `M776D), but does not establish the full Delay dynamic table.

`F_91FE` calls `HI_CALL_0F` and then performs the firmware's voice/
operator setup sequence. The traced startup path does not itself provide a
documented explicit initial 32-byte `M7873` image.

## First refresh and live writes

- CMI toggles `M006D`. On the eligible phase, when the Delay countdown
  does not defer the refresh, the firmware calls `F_ECFE` and then
  `F_A68F`.
- A Delay Note On with `M776B & 2` set and `M7767 == 0` sets
  `M7767=3`; it calls `F_ECFE` when `EF2D == 0`, then calls
  `F_A68F` twice consecutively.
- `F_A68F` reads the half selector `M0091`, refreshes four
  `M7893` controller/intermediate records, toggles `M0091`, and updates
  the corresponding 16 entries in `M7873`. It emits the associated OPZ
  register writes during the routine.
- `M78A3` is written by the `F_A155` note-start calculation and then
  consumed by `F_A68F` when producing the corresponding output value.
  It is therefore live per-slot/operator state, not a constant table.
- The `M7D1B` block and offsets `M7D23`, `M7D2B`, and `M7D33`
  are used by the refresh calculation. Their exact startup contents and
  full initialization lifecycle are not established by the reset sequence
  inspected here.

## Consequence for the host implementation

Do not initialize the host `M7873`, `M78A3`, or controller-record
state to arbitrary zeroes and describe that as firmware-equivalent. The
evidence establishes that `M0091` starts at zero due to CPU-RAM clearing,
but it does not establish a deterministic startup value for the system-RAM
tables consumed by the first `F_A68F` call.

The next required research step is to trace every writer and caller of
`M7D1B` and the related controller tables through `HI_CALL_0F`,
`F_91FE`, performance load, and the relevant setup routines, and determine
whether the hardware startup path guarantees valid values before the first
Delay refresh. Until that is proven, live refresh integration must remain
blocked rather than inventing an initial image.

## Scope boundary

This is a firmware initialization audit only. It does not change live Delay
behavior, the 32-note allocator, SysEx formats, or Pi build configuration.

## Follow-up: parameter-derived controller/operator records

The additional trace confirms that the firmware has explicit writers for
parts of the `M7D1B` state:

- `F_A100` reads the selected live VCED parameter at offset `$43`,
  applies `MUL_660`, and passes the resulting value to `F_9AD2` with
  `DPTR=M7D1B`.
- `F_A110` similarly reads VCED offset `$4C`, applies `MUL_660`,
  and writes through `F_9AD2` with `DPTR=M7D33`.
- `F_9AD2` is a bounded byte-copy loop: it writes the value in A to
  `DPTR + M0076`, increments the destination index, and repeats for
  `M007B` bytes.

This shows that the state is parameter-derived and that at least some of
its bytes are refreshed by the voice-parameter update path. It does not yet
prove that all required records are populated before the first Delay
refresh after cold reset, nor does it prove that a single current voice
image is sufficient to reconstruct the historical runtime/controller
records. The host must not synthesize the complete block from these two
writers alone.

The startup setup path `HI_CALL_0F` builds the eight-slot owner map
(`M793B`) and related note allocation tables, but the inspected routine
does not directly write `M7D1B`, `M7D23`, or `M7D2B`. The remaining
initialization question is therefore specifically about the complete set
of voice-parameter and controller-state writers reached before the first
Delay CMI/Note On refresh.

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

## Follow-up: complete writer set and program-change path

A full symbol-reference scan of `hi.asm` finds the following code references
to the relevant operator/controller blocks (excluding their EQU declarations):

- `M7D1B`: writer `F_A100`; reader in `F_A68F`.
- `M7D33`: writer `F_A110`; reader through the `M7D33` operator-depth
  field in `F_A68F`'s dynamic-table phase.
- `M7D13`, `M7D15`, `M7D17`, `M7D19`, and `M7D3B` are populated
  by `F_9C76`; their values are subsequently consumed by the refresh
  calculation and `F_A94B`/related output paths.
- `M7D23` and `M7D2B` are read by `F_A68F`; this source file has no
  direct code write to either address. They are part of the per-operator
  record layout, but their writer is not identified in this module.
- `M7873` is written only by `F_A68F` in this source. `M78A3` is
  written by `F_A155` and read by `F_A68F`.

The important new call-graph evidence is that the voice/performance
initialization/update sequences invoke these writers:

- The full parameter refresh sequence around lines 2620-2675 calls
  `F_9C76`, then `F_A100` and `F_A110` (alongside other per-voice
  parameter converters).
- The related shorter refresh sequence around lines 2965-3023 also calls
  `F_9C76`, `F_A100`, and `F_A110`.
- The performance edit path `C_C18F` calls `F_9C76` after refreshing
  other voice/operator parameters.
- The dedicated edit path `C_C237` invokes `F_A100` and `F_A110`.
- The periodic CMI path calls `F_A68F` after `F_ECFE`; the Delay Note
  On path calls `F_ECFE` conditionally and then invokes `F_A68F` twice.

This demonstrates that the firmware does not rely solely on an unspecified
cold-start RAM image: normal voice/performance parameter refresh paths
explicitly derive and populate several of the records before/when voices
are loaded or edited. It also establishes that some fields (`M7D23`,
`M7D2B`) are not written anywhere in this source module, so their
initialization or ownership must be traced outside these routines (or
through the firmware's external memory/voice data mapping) before a host
snapshot can safely reconstruct them.

### Revised implementation conclusion

The earlier conclusion that the first-refresh input state is wholly
unestablished was too broad. We now have direct evidence for the writers
and call sites of `M7D13` through `M7D1B`, `M7D33`, and `M7D3B`.
However, the required complete state is still not reconstructible from the
current evidence because the writers for `M7D23` and `M7D2B` have not
been found, and the precise ordering of all parameter refreshes relative
to first CMI/Delay activation still needs to be proven. Do not initialize
these two fields by guesswork.


## Follow-up: indirect writers for M7D23 and M7D2B resolved

The apparent missing writers for `M7D23` and `M7D2B` are explained by the
shared indexed copy routine `F_9AD2`; a direct-symbol scan alone was
insufficient.

The full call chain is:

1. `F_9306` initializes `M0076` to zero and iterates the eight entries
   in `M00F6`. For each part it loads that entry into `M007B`, then
   dispatches the configured parameter-refresh routine through `M0079`.
   The loop advances `M0076` by one part and stops after eight parts.
2. The parameter-refresh sequence includes `F_A100`. That routine reads
   VCED offset `$43` through `F_A121`, applies `MUL_660`, sets
   `DPTR=M7D1B`, and tail-calls `F_9AD2`.
3. `F_9AD2` writes the converted byte to `DPTR + M0076`, then increments
   `M0076` and repeats `M007B` times.

Therefore `F_A100` does not merely write the byte at `M7D1B`: across
the part loop it expands each part's value according to its `M00F6`
allocation count into the complete 24-byte region `M7D1B..M7D32`.
The bytes at `M7D23` and `M7D2B` are populated by this indexed,
indirect write path when the corresponding expanded physical-slot indices
are reached. Their values are not unexplained external RAM inputs.

The same mechanism applies to `F_A110`: it reads VCED offset `$4C`,
converts it, and writes through `F_9AD2` from `M7D33`, with the same
part-index and allocation-count loop state. The previous audit correctly
identified the base pointer but understated the extent of the indirect
write.

### Updated host-side implication

The host must reproduce the firmware expansion order, not simply broadcast
a part value to arbitrary live slots. In the original one-chip firmware,
the expansion is driven by `M00F6` (the per-part slot count) and the
ascending `M0076` destination index. For the host's shared 32-channel
allocator, any adaptation must use the coherent per-chip local-slot owner
map and per-slot voice identity already captured by the live snapshot
builder. It must not reuse the original static `MaxNotes` partition when
the runtime allocator has assigned different owners.

This resolves the missing-writer question for `M7D23` and `M7D2B`, but
does not by itself complete live integration: the controller history,
effective `INST_VOLUME`, `M7753` ownership asymmetry, physical-slot
release lifetime, initial persistent `M7873` table, and transactional
per-chip OPZ write/acknowledgement lifecycle remain separate requirements.
No runtime code or SysEx format was changed by this audit.

## Follow-up: live allocator voice image to VCED parameter expansion

The live allocator stores each selected voice as a `CTX81ZVoice` VMEM
image. The firmware routines `F_A100` and `F_A110` read VCED parameter
offsets `$43` and `$4C`, respectively, before applying `MUL_660` and
expanding the values through `F_9AD2`. A VMEM byte pointer is therefore
not a valid direct input to a helper that expects VCED offsets.

The new `CTX81ZDelayVoiceSnapshot::BuildInstrumentParameterArraysFromVoices`
adapter closes this representation boundary explicitly:

1. It receives the exact voice pointer captured for each active allocator
   slot, together with that slot's runtime part owner.
2. It calls `CTX81ZVoice::ExportVCED` for each active slot, producing the
   native 93-byte VCED image from the VMEM object.
3. It passes the exported images and exact slot-owner map to
   `BuildInstrumentParameterArraysFromSlots`, which applies the firmware
   `MUL_660` conversion for offsets `$43` and `$4C`.
4. It rejects active slots without a voice and inactive slots with stale
   voice pointers. Output arrays are only published after the complete
   mapping succeeds.

A regression test uses distinct VMEM values in two slots owned by the same
performance part, checks the values after VCED export and scaling, checks
unused-slot zeroing, and verifies atomic rejection of inconsistent maps.

This makes the per-slot parameter-array preparation safe to call from a
future live adapter. It does **not** yet connect the result to
`CTX81ZEngine`, establish the remaining controller-history/effect inputs,
initialize the persistent `M7873` table, or perform OPZ writes. Live Delay
integration remains incomplete.

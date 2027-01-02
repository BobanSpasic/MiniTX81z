# Native DX11 Delay: live integration boundary

This document records the verified boundary between the firmware-derived Delay
primitives and the current live voice engine. It is intentionally conservative:
no firmware runtime byte is synthesized from a convenient MIDI approximation.

## Current live path

The engine's live NoteOnUnlocked() path still schedules the provisional
velocity-derived event through CTX81ZDelayScheduler. That path is not the
native firmware recurrence and must not be described as a completed native
Delay implementation.

The firmware-derived work is currently split into independently testable
components:

- CTX81ZDelayVoiceSnapshot builds voice/part-derived arrays from the actual
  allocator and exact voice image held by each physical slot.
- CTX81ZDelayControllerAdapter maps those arrays and explicitly supplied
  runtime state into the eight F_A68F controller-refresh inputs.
- CTX81ZDelayRefreshBank owns one CPU-global M006D/M7767 scheduler and
  fans each F_A68F action out to all four OPZs. M7873 dynamic tables and M0091
  half selection remain per-chip, with independent write acknowledgements.
- CTX81ZDelayEffectState models the mutually exclusive phase-effect RAM
  overlay and its M775B/M775C/M7753 modulation state.
- CTX81ZDelayRecordBank models the four firmware Delay records, feedback
  recurrence, echo/stop countdowns, record identities, and source ownership.
- CTX81ZDelayGeneratedNotes and CalculateEchoOperatorLevels() provide the
  firmware-generated note and operator-level calculation adapters.
- CTX81ZOPZDriver::SetOperatorLevelOverrides() writes already-calculated
  logical operator output levels without reapplying MIDI velocity scaling.

These are not yet composed into one live runtime owner. Keeping the layers
separate is deliberate until their state ownership and event ordering match
the original firmware.

## Required live runtime inputs

The live path cannot safely call F_A68F using only a voice snapshot. A coherent
refresh needs all of the following at the same logical instant:

1. The exact eight local allocator slots for one physical chip, including
   active part, actual voice image/target, and transient OP_ENABLE mask.
2. The voice-derived M7853/M78D3/M7943 arrays and exact slot-to-part
   relationship. Do not rebuild slot ownership from static PCED MaxNotes
   when the shared allocator has stolen or redistributed voices.
3. The effective firmware INST_VOLUME values. PCED volume establishes a
   baseline, while live MIDI CC7 overwrites the addressed part; raw PCED
   volume is not a substitute for the effective runtime byte.
4. Per-part breath, foot, and controller state plus previous per-entry
   M7893/M7D23/M7D2B intermediates required by the controller adapter.
5. Current M7753/M775B/M775C and M776B/EF2D/EF2R/EF2S state, including
   note-event modulation counters and firmware event ordering.
6. Per-chip M7873 and M0091 state, plus an acknowledged OPZ-write transaction
   before committing the calculated half-table.
7. One CPU-global firmware M006D/M7767 CMI scheduler phase and exact
   CMI/Note-On trigger order; each resulting F_A68F pass fans out to all chips.
8. Four-record Delay bank state and source-note ownership, including correct
   EchoStart/EchoStop ordering and hardware key-off acknowledgement.

Inputs marked as previous/runtime state must be owned by the runtime and
updated at the firmware-equivalent transition. They must not be reconstructed
from the current voice image or guessed from MIDI velocity.

## RAM overlay and mode ownership

The original firmware reuses RAM addresses between native Delay and the
phase effect. HI_CALL_15 enables one effect path and clears mutually exclusive
flags for the other. The host models are separate logical state machines,
not simultaneous independent effects. The eventual runtime owner must
transition/clear the correct overlay state when Effect Select changes.

Effect Select transitions already perform all-channel key-off before
ownership reset in SetGlobals(), LoadPerformanceEdit(), and SetPerformance().
This prevents voices or pending Delay events from crossing into a different
global effect mode. The MiniDexed menu/button path reaches SetGlobals()
through SetTX81ZGlobals().

## Integration order

1. Introduce one explicit runtime owner for the four-record bank, phase-effect
   overlay, effective instrument-volume image, and per-chip refresh banks.
2. Define and test firmware-equivalent initialization/reset transitions for
   performance activation, Effect Select changes, CC7, controller changes,
   note-on/off, sustain, and CMI ticks.
3. Connect each chip's refresh plan to actual OPZ writes. Commit M7873/M0091
   only after every write in that plan is acknowledged; preserve retry and
   chip-isolation guarantees.
4. On source Note On, prepare the four-record allocation and generated-note
   event transaction. Do not commit the record until any required replacement
   voice has been successfully keyed off.
5. On EchoStart, resolve the actual allocated voice and chip-local dynamic
   table, calculate all four operator levels, program the voice, and key it
   on. On EchoStop, key off the exact owned generated voice before committing
   the record countdown/ownership change.
6. Remove the provisional velocity-based scheduler only after the complete
   live path and its failure/retry tests replace it.

## Explicit non-goals for this phase

- Do not infer missing CMI state from static voice parameters.
- Do not convert firmware attenuation/feedback accumulators into MIDI velocity.
- Do not run the phase-effect and Delay RAM overlays simultaneously.
- Do not validate Raspberry Pi builds until immediately before PR merge;
  intermediate checks remain host tests only.
- Do not expand the deferred VCED/VMEM/AMEM/ACED/ACED2/combined SysEx backlog
  during native-effects integration.
## Explicit runtime owner (host-tested)

`src/tx81zdelayruntime.h` now provides `CTX81ZDelayRuntime`, a composition
owner for the existing firmware-derived layers:

- one four-chip `CTX81ZDelayRefreshBank` with a single CPU-global
  M006D/M7767 scheduler and per-chip M7873/M0091 state;
- one performance-global effective `CTX81ZInstrumentVolumeState`;
- one four-record `CTX81ZDelayRecordBank` and source-ownership tracker;
- one performance-global phase-effect overlay (M775B/M775C/M7753) and shared
  per-part controller inputs;
- independent per-chip previous-entry controller intermediates
  (M7893/M7D23/M7D2B), alongside each chip's M0091/M7873 state.

Initialization requires one explicit CPU-global M006D/M7767 seed in
`TGlobalSeed`, plus explicit per-chip M0091/M7873 and controller-history
seeds in `TChipSeed`. No power-on phase, dynamic table, or previous
controller value is invented.

`ChangeEffectSelect()` stages all four replacement chip states before
committing. A malformed seed leaves the old selector and ownership ledgers
unchanged. A successful transition resets the old Delay records/source
ownership while preserving the performance-global effective volume image.
PCED volume initialization and live MIDI CC7 updates share the same owned
volume state, so CC7 overrides are not lost by rebuilding from PCED.

This is a host-tested state owner, not yet wired into `CTX81ZEngine`'s live
Note On/CMI/OPZ path. The engine still uses its provisional scheduler until
the firmware event-order inputs and acknowledged OPZ write integration are
connected. The new regression test is run by the `TX81Z host tests` workflow.
## Firmware phase semantics confirmed

The original `CMI` handler toggles M006D on every interrupt before testing
its sign. The two alternating branches are not interchangeable: one runs
F_A390/F_AAF7/F_AA1A/F_A538, while the other runs F_A64D and then either
decrements M7767 (when the Delay flag is set and the counter is nonzero) or
executes F_ECFE followed by F_A68F. Therefore `NextCMIRefreshEligible` in
`TChipSeed` means the branch reached after the handler's M006D toggle, not
the raw pre-interrupt byte.

F_A68F selects its first or second four-slot half from M0091 at entry and
toggles M0091 after completing that pass. `NextHalf` is the next selected
half (0 when M0091 is clear, 1 when set). A note-on with Delay enabled and
M7767 equal to zero primes it to three; if EF2D is zero it first executes
F_ECFE, then performs two immediate F_A68F passes. CMI countdown decrement
occurs only on the eligible alternating branch.

These ordering details are reflected in the runtime seed comments and
existing refresh scheduler/coordinator tests. They do not establish the
initial RAM contents for every boot or effect-mode transition; those seed
values remain explicit until the complete firmware initialization path is
transcribed and tested.
Effect-mode transitions also refuse to replace the per-chip refresh bank
while any chip has an outstanding CMI/Note-On refresh plan. The caller must
finish the ordered F_ECFE/F_A68F acknowledgements first; this prevents an
old prepared OPZ batch from being silently discarded during a mode change.
The runtime-owner regression test covers both this busy-plan guard and the
all-or-nothing seed validation.


## Firmware write-site audit: runtime seeds remain explicit

A write-site audit of the original TX81Z HI-bank firmware at
`raybellis/TX81Z` commit
`0e79f4c32c78cc1a2602a201be62350299cad5ad` narrows the initialization
question:

- `F_A68F` is the only HI-bank routine found writing the eight-byte
  `M7873` dynamic table. It writes the currently selected four-slot half
  (selected by `M0091`) and toggles `M0091` only after the pass completes.
  The voice-table setup sequence (`F_9D68`, including `F_9FEC`) prepares
  the static voice-derived tables; it does not initialize `M7873`.
- The CMI handler toggles `M006D`. On its eligible branch it either
  decrements `M7767`, or runs `F_ECFE` and `F_A68F`. The note-start path
  primes `M7767` to three when Delay is active and the counter is zero;
  when `EF2D` is zero it runs `F_ECFE` and two `F_A68F` passes. This
  is a runtime event sequence, not a power-on seed.
- `HI_CALL_16` leaving Delay clears the four source-note bytes
  `M7751..M7754` and clears bit 0 of `M776B`; the phase-effect branch
  instead clears `M7766`. It does not initialize `M7873`, `M0091`,
  `M7767`, or `M006D`.
- `F_E963` clears the stop/countdown words at `M775D..M7764` before
  rebuilding stop flags from the current instrument/part configuration.
  It is not a general reset of the Delay dynamic table or CMI phase.

Consequently, an engine-side runtime constructor must not assume zero for
these bytes merely because a performance or voice has just been loaded.
The current explicit seed contract remains necessary. A safe live integration
must either obtain these values from a fully modeled firmware-equivalent
transition sequence or defer native Delay activation until the relevant
state has been established. No provisional velocity-derived value is a
substitute for these firmware-owned bytes.

## Controller volume ownership: PCED and MIDI CC7

The firmware-facing Delay refresh input `INST_VOLUME[part]` is an effective runtime byte, not the raw PCED volume and not a multiplicative CC7 factor. The host-side `CTX81ZInstrumentVolumeState` models the firmware operations:

- `ApplyF_C7FF(true, performanceVolumes)` and `ApplyPerformanceVolume(part, value)` convert the PCED 0..99 volume into the firmware byte using the firmware scaling routine.
- `ApplyMidiCC7(part, value)` converts MIDI CC7 (0..127) and overwrites only that part's effective byte, matching `RX_CC_VOLUME`.
- A later PCED recalculation replaces the effective value from the performance data; a later CC7 replaces it from the MIDI controller. The state therefore represents last-writer ownership, not a persistent PCED value multiplied by a CC7 value.

This must remain distinct from the current ordinary OPZ note-level path in `CTX81ZEngine`, which combines the PCED `TPart::Volume`, the host CC7 state, and Expression when programming active voices. That existing path is not a valid source for native Delay's `INST_VOLUME` input: feeding it into `CTX81ZDelayControllerAdapter::TGlobalRuntimeState::Volume` would apply the wrong representation and potentially double-scale the controller.

The native live integration must therefore initialize the effective-volume state from all eight current PCED part volumes at the same firmware lifecycle point as the Delay runtime seed, apply each received CC7 to its addressed part, and pass the resulting firmware byte unchanged to the per-chip controller adapter. It must also refresh from PCED when a performance is loaded or a part's volume is edited. Until those transitions are wired and tested, the live engine must not claim that its native Delay controller-volume input is complete.


## Firmware timer-source correction (2027-01-02)

The YM2414-LLE `o_irq_pull` signal is **not** the TX81Z firmware CMI clock
and must not be used to advance the native Delay runtime. The firmware has
three distinct interrupt sources:

1. **CPU Timer 2 counter-match interrupt (CMI):** RESET writes 72 to
   `TCONR`, selects `E/128` with `CKS10`, and enables `ECMI|T2E`.
   The CMI handler toggles `M006D` and performs the alternating controller /
   `F_A68F` refresh work. With the TX81Z 7.15909 MHz CPU crystal and the
   HD63B03 divide-by-four E clock, this is one event per
   `72 * 128 = 9216` E-clock cycles (about 5.1493 ms).
2. **CPU Timer 1 output-compare interrupt (OCI):** the `OCI` handler
   advances `OCR1` from `FRCH` by 14139 E-clock cycles. When
   `M776B & 1` is set, it calls `F_EAE6`, which services the four native
   Delay records. Its nominal interval is 14139 E-clock cycles (about
   7.8999 ms). This is the native echo/stop countdown service; it is not CMI.
3. **OPZ IRQ1 input:** the separate `IRQ1` handler reads `OPZ_DATA`
   status and handles the YM2414 interrupt line. This is what a chip-level
   `o_irq_pull` observation represents. It is not the CPU Timer 2 CMI and
   does not replace Timer 1 OCI.

Timer 1 OCI is not an unconditional free-running host tick. Note On/Off
paths arm `EOCI1`; the OCI handler advances `OCR1` to `FRCH + 14139` and
re-arms the interrupt only while `M776B & 1` remains set. When no native
Delay record remains, the recurring interrupt stops. The RESET path clears
`TCSR1` but does not explicitly write `OCR1`, so the first compare edge
must use the MCU's documented reset/retained compare state; the 14,139-cycle
interval is proven for subsequent OCI events, not necessarily the first.

The firmware masks the other interrupt sources while entering CMI/OCI
service, so a host implementation must serialize their effects in firmware
order rather than treating them as independent concurrent callbacks.

Sources inspected:
- `raybellis/TX81Z/hi.asm`: RESET timer setup (TCONR=72 and TCSR3 E/128),
  `CMI` handler, `OCI` handler, and separate `IRQ1` handler.
- Yamaha TX81Z service manual: CPU crystal CR1 = 7.15909 MHz.
- Hitachi HD63B03X data book: E clock is one fourth of the crystal input;
  Timer 2 supports E/128 and Timer 1 FRC is clocked from E.

The temporary YM2414-IRQ-to-CMI forwarding interface has been removed.
The remaining live-integration requirement is an engine-owned, sample-rate
independent rational clock for both CPU timer domains, followed by ordered
dispatch into the firmware CMI refresh and OCI Delay-record transactions.
No timer seed or runtime RAM state should be inferred from YM2414 IRQs.


## Four-chip scheduler ownership correction (2027-01-02)

The firmware source has one CPU Timer 2 and one `M006D` byte at CPU RAM
`$006D`, plus one `M7767` countdown byte. The current four-chip refresh
prototype incorrectly embeds both values in every chip's scheduler state.
This would toggle four independent CMI phases and decrement four countdowns
for one physical CPU interrupt.

Before live integration, split the runtime ownership:

- One global CMI scheduler advances `M006D` and `M7767` exactly once
  per CPU Timer 2 event.
- The global scheduler produces one ordered action plan. F_ECFE is executed
  once for the shared effect overlay.
- Each requested F_A68F pass is then prepared and acknowledged separately
  for each installed OPZ chip, using chip-local M0091/M7873 and controller
  history. A failed chip write must retain that chip's pending transaction
  without advancing the global CMI phase a second time or re-running the
  already-completed global F_ECFE.
- Note On primes the global M7767 once; its one or two F_A68F passes fan
  out to all chips.

The existing per-chip scheduler tests are not evidence of correct four-chip
firmware timing. The scheduler/bank API and its tests must be revised before
the CPU timer clocks are connected to the runtime.


## Four-chip global scheduler implementation (2027-01-02)

The refresh bank has been refactored to reflect the single TX81Z CPU:

- `InitializeScheduler()` accepts one M006D branch phase and one M7767
  countdown for the entire performance.
- `BeginCMI()` and `BeginNoteOn()` advance/prime that scheduler once; they
  no longer accept a chip index.
- `CompleteECFE()` acknowledges the one shared overlay update once.
- Each planned F_A68F pass is prepared separately for chips 0..3. Every
  chip's M7873/M0091 state commits only after its own OPZ batch succeeds.
  The global plan does not advance until all four chips acknowledge the pass.
- A failed chip batch can be retried from its stored pending result without
  re-running F_ECFE, re-advancing M006D/M7767, or recalculating already
  committed chips.

The runtime seeds now place `NextCMIRefreshEligible` and `M7767` in
`TGlobalSeed`; `TChipSeed` contains only per-chip `NextHalf`,
`DynamicTable`, and controller history. Regression tests cover global
Note-On priming, one CMI phase/countdown, four-chip fan-out, independent
M0091 state, and per-chip pending-write acknowledgements.

This corrects scheduler ownership in the host-tested runtime prototype. It
does **not** yet connect the runtime to the engine's actual CPU timer phases
or live Note On/Off/OPZ write path.

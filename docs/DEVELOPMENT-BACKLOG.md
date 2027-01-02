# MiniTX81z development backlog

Last updated: 2027-01-02

This file is the hand-off point for the next development session. The active
workstream is native DX11 effects, with native Delay live integration as the
current priority. Do not merge PR #3 without explicit user authorization.

## Current checkpoint

- Active branch: `feature/audio-effects-correctness`
- Pull request: [#3](https://github.com/BobanSpasic/MiniTX81z/pull/3), targeting
  `DX11`; keep it open and unmerged.
- Latest recorded branch head before this backlog entry:
  `4bbb0423ab20c185f846742f3a4017a58b85f8e6`.
- The host-test workflow completed successfully:
  [TX81Z host tests, run 53254584659](https://github.com/BobanSpasic/MiniTX81z/actions/runs/53254584659).
  All listed host-test steps passed, including the firmware CPU timer clock
  tests and the existing engine, LLE, performance-effect, Delay runtime,
  refresh-bank, controller-adapter, and generated-note ownership tests.
- This is host-test evidence only. It is not a Raspberry Pi build result and
  not physical-synth validation.
- Preserve the MiniDexed display/menu and physical-button interface. Keep
  hardware configuration in INI; do not put synth patch/engine parameters in
  INI. Synth parameters are loaded from SysEx or edited in the UI.

## Completed in the current checkpoint

- Added `CTX81ZFirmwareTimerClock` with exact rational conversion from audio
  frames to HD63B03 E-clock cycles:
  `7,159,090 / (4 * sampleRate)`, retaining fractional phase across blocks.
- CMI recurring interval is 9,216 E clocks; OCI recurring interval is 14,139
  E clocks after an explicitly supplied first compare distance.
- The clock reports due events in chronological order and reports coincident
  CMI/OCI deadlines together; it does not invent MCU interrupt tie-breaking.
- OCI can be explicitly armed/disarmed. It is disarmed by default.
- Added host regression tests and the host CI workflow step.
- The CPU timer clock is still a standalone primitive, not connected to
  `CTX81ZEngine` or the native Delay runtime.
- Firmware-derived Delay state remains deliberately gated when the external
  RAM value `M7767` is unknown. Do not assume that it powers up as zero.
- The live engine still uses the provisional velocity-derived
  `CTX81ZDelayScheduler`; it has not yet been replaced by native firmware
  record processing.

## Next work, in order

1. **Resolve and document initial timer phases and interrupt semantics.**
   Reconcile the HD63B03 reset/compare behavior with the firmware's actual
   timer setup. Establish the first CMI event phase and first OCI compare
   behavior from documented hardware semantics and source-level evidence.
   Preserve explicit seed inputs until those values are proven; do not guess.
   Serialize simultaneous CMI/OCI service according to the MCU's interrupt
   masking/priority behavior.

2. **Resolve the firmware-owned global Delay seed.**
   Continue tracing the external/system RAM initialization path for
   `M7767`. If its initial value cannot be established, keep native Delay
   activation gated until a proven firmware transition initializes it.
   Do not mark `M7767Known` true merely because a caller supplied a byte.
   The reset-derived `M006D` phase is separately established: RESET clears
   CPU RAM at `$006D`, and the first CMI toggles it before branch selection.

3. **Add an engine-owned timer/runtime integration boundary.**
   Once the required seed contract is sound, make `CTX81ZEngine` own the
   timer clock and the composed `CTX81ZDelayRuntime`. Advance the single
   CPU-global timer stream exactly once; dispatch CMI to the global refresh
   scheduler and OCI to the four-record Delay lifecycle. Keep OPZ IRQ1
   separate from CPU CMI/OCI.

4. **Connect refresh transactions to live OPZ writes.**
   Build each chip's refresh input from its actual eight allocator slots,
   current voice images, OP_ENABLE mask, effective firmware INST_VOLUME,
   controller state/history, and chip-local M7873/M0091 state. Commit
   per-chip refresh state only after the corresponding OPZ write batch is
   acknowledged. Preserve retry behavior and do not replay already
   acknowledged global actions.

5. **Connect source Note On/Off and generated echoes to live voice ownership.**
   Use the four firmware Delay records and exact source ownership tokens.
   A replacement record must not commit until any evicted generated voice has
   been successfully keyed off. EchoStart must resolve the actual allocated
   voice, calculate the four logical operator levels from firmware state,
   program it, and key it on. EchoStop must key off that exact generated
   voice before committing the stop/ownership transition.

6. **Retire the provisional scheduler only after native parity is integrated.**
   Keep the velocity-derived scheduler as a fallback until the native
   Note On/Off, CMI, OCI, OPZ-write, allocation, retry, sustain, and failure
   paths are connected and covered by regression tests. Do not replace native
   operator-level calculations with MIDI velocity approximations.

7. **Run host regression tests throughout.** Do not spend time checking
   Raspberry Pi build workflows during intermediate development. Perform the
   correct Raspberry Pi 4 build and its verification immediately before PR
   merge, as previously requested. Do not merge without explicit approval.

## Deferred work / constraints

- Broad SysEx backlog remains deferred: VCED, VMEM, AMEM, ACED, ACED2,
  combined dumps, and related Yamaha memory formats/conversions.
- Do not expand the SysEx work until native DX11 effects integration is
  completed and the Pi 4 build is checked immediately before merge.
- Do not use YM2414 IRQ edges or audio-block boundaries as substitutes for
  CPU Timer 2 CMI or Timer 1 OCI.
- Do not invent unknown firmware RAM seeds, timer phases, or hardware results.
- Keep the MiniDexed display, menus, buttons, MIDI/audio platform, and
  configuration conventions intact.

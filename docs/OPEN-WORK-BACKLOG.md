# Open development backlog

**Branch:** `feature/audio-effects-correctness`  
**Base PR:** [#3 — Implement native DX11 performance effects (Chord, Pan, Delay)](https://github.com/BobanSpasic/MiniTX81z/pull/3)  
**Last reconciled:** 2026-12-31  
**Policy:** keep PR #3 open and unmerged unless the repository owner explicitly requests a merge. Host tests are the current software gate; Raspberry Pi builds are intentionally not a development gate. No physical-instrument validation is claimed.

This file records unfinished work found in the current branch, the PR description, and the sound-engine / firmware audit documents. A helper being unit-tested does not mean it is integrated into the live audio path.

## P0 — Native DX11 Delay: complete the live firmware event lifecycle

- [x] Four-record native Delay state model is implemented in `src/tx81zperformanceeffects.h` (`CTX81ZDelayRecordBank`) and regression-tested in `tests/tx81zperformanceeffects_test.cpp`: source identity, independent echo/stop counters, feedback termination, owner-qualified Note Off, and firmware record-zero replacement are covered. The separate `CTX81ZDelayScheduler` remains a 32-entry provisional live queue.
- [x] Add the bounded `CTX81ZDelaySourceTracker` helper: it retains source-key ownership (part/instrument/voice/generation token) independently of a physical allocator slot, matches overlapping same-pitch keys oldest-first, distinguishes sustained keys, and supports token removal/part cleanup. Regression tests cover same-pitch ownership, duplicate-token rejection, capacity, sustain matching, and reuse after removal.
- [x] Connect source-key registration to successful live Delay Note On and owner-qualified matching to Note Off. If the original allocator slot was stolen, the live engine cancels only the pending scheduler group carrying that key's generation token. Sustain retains the source identity until pedal release; All Notes Off/Sound Off and slot reset clear the corresponding tracker state.
- [ ] Extend owner tracking through scheduler overflow/eviction and replace the provisional scheduler with the four-record native lifecycle. Validate repeated same-pitch keys under allocator stealing and sustain with engine-level regression tests.
- [x] Make provisional scheduling conditional on successful source-ledger registration. If the bounded ledger is full, the new source note still sounds normally but does not schedule an echo; Note Off never falls back to cancelling an arbitrary same-pitch scheduler group. Pedal-up also clears sustained ledger entries whose physical source slot was previously stolen.
- [ ] Route native record echo-start and echo-stop events through the actual voice allocator and OPZ key/release path. Preserve source part/instrument/voice and a generation-safe source token, and identify each generated echo across its matching start/stop. Handle allocator stealing without allowing a stale stop to release a replacement voice.
- [ ] Implement firmware Note Off semantics in the native record model and live engine: match the source key's ownership identity, select the correct active record, and start its independent delayed-stop countdown. The provisional path still cancels queued events by source group rather than starting the native record's independent stop countdown.
- [ ] Implement the firmware four-record-full behavior: replace record zero and perform the corresponding selected-instrument voice stop. Do not substitute oldest-record eviction.
- [ ] Calibrate the Timer 1/Timer 2 interrupt-to-delay-tick relationship. The current nominal `DelayTimerTickMs` is adjustable and is not a proven firmware clock conversion.
- [ ] Integrate the exact feedback accumulator recurrence into repeated live echo creation. The recurrence helper and record-bank model exist, but the current live engine emits only the first echo.
- [x] Add a tested OPZ-driver boundary for four independent per-operator attenuation values, applied after normal voice/velocity/part-volume/EBS terms with 7-bit saturation. This is an input interface only; it is not yet fed by native Delay tables.
- [ ] Connect the internal Delay level accumulator to the per-operator output-level path through that boundary. It is not MIDI velocity. Complete/validate the F_9F00 M7943 table construction and live M7873 controller/EG-bias state before claiming exact attenuation.
- [ ] Resolve live Delay operator state per physical OPZ chip and actual allocator slot ownership; do not map 32 software voices onto one static eight-slot table.
- [ ] Add end-to-end host tests for multi-echo timing, feedback termination, delayed Note Off stops, record-zero replacement, allocator stealing, sustain, All Notes Off/Sound Off, and multi-chip routing.

**Evidence/status:** The pure four-record model and its helper-level tests already exist in `tx81zperformanceeffects.h` / `tx81zperformanceeffects_test.cpp`. `CTX81ZDelaySourceTracker` now provides a tested bounded key-ownership ledger and is connected to the provisional live Delay Note On/Note Off path, including stolen-slot cancellation and sustain bookkeeping. Echo scheduling is suppressed if ledger registration fails, and pedal-up removes sustained entries even if their original allocator slots were stolen. The checked-in live engine still uses `CTX81ZDelayScheduler` and provisional first-echo velocity scaling; no claim of live four-record integration is made. See `docs/sound-engine-correctness-audit.md` and `docs/DELAY-FA68F-REFERENCE.md`.

## P1 — Firmware Delay state and refresh integration

- [ ] Integrate M780E/M781E source refresh into the real firmware-equivalent voice-preparation and edit lifecycle, preserving voice-bank identity and cache invalidation rules.
- [ ] Connect M7836 note history, M7796/M77A6 accumulators, M77B6 contribution, and M7D73 depth to the actual per-chip update path only after the producer and cadence of M7796 are established.
- [ ] Resolve the missing/indirect producer for M7796 from a complete firmware image or a hardware RAM trace. Do not infer a nonzero increment or invent a sample-rate cadence.
- [ ] Implement the F_A68F consumer using the correct M793B owner-selector indexing, not the writer's raw scan index.
- [ ] Model the M776B/M7767 gating, the three-step refresh countdown, and the separate 60-tick F_EC17 refresh with the firmware's interrupt cadence.
- [ ] Finish the per-chip runtime slot mapping for eight physical OPZ slots per chip and up to 32 emulator voices; verify M7846/M7850/M7851 routing and shared-register write order.
- [ ] Confirm the source-trigger lifecycle for F_9B02 on all relevant voice-preparation paths. The single-mode calculation/API exists, but its call from the actual `HI_CALL_0F`/live-instrument preparation trigger must be verified; it must not be called merely on every note unless firmware does so.
- [ ] Keep base global-LFO initialization successful when an auxiliary firmware snapshot is unavailable; test that optional F_9B02 state cannot make an otherwise valid part unplayable.

## P1 — Dedicated software VIB and LFO delay

- [ ] Connect the exact 100-entry `D_9B6D` software-VIB phase increment to the per-instrument runtime state.
- [ ] Reconstruct and implement the complete triangular VIB waveform, M7D73 depth scaling, M77A6 envelope scaling, sign extension, and pitch-offset contribution in the live pitch path.
- [ ] Establish the true CMI/Timer 2 cadence and phase ordering from firmware/hardware evidence. Do not use an assumed 96 Hz or audio sample-rate approximation.
- [ ] Resolve M7796's producer before implementing the time-varying LFO-delay envelope.
- [ ] Verify software VIB source ownership, restart behavior, per-part depth, and coexistence with pitch bend/portamento/PEG using host tests and reference traces.

**Current status:** LFO speed mapping and controller PMD/AMD contribution work are present. LFO Select 3 no longer incorrectly borrows hardware LFO1, but audible dedicated VIB is not implemented. See `docs/sound-engine-correctness-audit.md`.

## P1 — Performance Pan and native LFO verification

- [ ] Capture DX11 reference data for the velocity/note Pan transfer curve and replace the current linear approximation only when supported by measurements.
- [ ] Validate LLE primary-LFO waveform normalization, phase, polarity, and Pan direction/range against a DX11 capture or instrument.
- [ ] Verify output-I/output-II gain law and all output assignment cases against the reference instrument.
- [ ] Add captured-reference regression fixtures so later changes preserve measured transfer behavior.

**Current status:** live LFO-driven Pan and output-I/output-II balance are implemented; the exact Yamaha curves and mapping remain reasoned software approximations.

## P1 — Sound-engine numerical models needing reference validation

- [ ] Measure DX11 PEG rate endpoints/intermediate settings and pitch-level span; replace provisional quadratic timing/log-level assumptions only with measured or authoritative data.
- [ ] Measure portamento time at multiple settings and intervals, both directions, including mono/full-time behavior; current duration and trajectory law are provisional.
- [ ] Expand KVS and key-level scaling validation around interpolation boundaries and edge notes/velocities; preserve measurement provenance.
- [ ] Validate LFO waveform, phase, speed curve, PMD/AMD depth, and controller ownership against reference register traces or controlled audio captures.
- [ ] Distinguish deterministic host correctness from hardware equivalence in documentation and test names.

See `docs/sound-engine-correctness-audit.md`.

## P2 — MIDI transport and SysEx robustness

- [ ] Add a true packet-level RTP-MIDI test for fragmented SysEx First/Middle/Last framing, cancellation, malformed fragments, and recovery, including multiple independent SysEx messages in one command list.
- [ ] Expand RFC 6295 command-list tests for running-status transitions across channel messages, system-common status clearing, real-time interleaving, delta-time boundaries, short/long headers, and malformed/truncated lists.
- [ ] Verify that each SysEx message is bounded independently while a bulk transfer can contain many messages (voice banks, microtuning, performances, etc.). The 4,104-byte limit is per individual message, not an aggregate transfer limit.
- [ ] Validate USB, serial, and RTP-MIDI behavior against actual endpoint/network traffic when hardware is available.

**Current status:** bounded USB/serial SysEx handling, segmented RTP-MIDI reassembly, multiple-message aggregate tests, and a standalone command-list parser are implemented. Running-status status-byte reconstruction already has a regression test. Network interoperability remains unverified.

## P2 — Test/CI and repository hygiene

- [ ] Keep `tests/run_tx81z_tests.sh` and `.github/workflows/tx81z-host-tests.yml` synchronized with every new helper and integration regression.
- [ ] Add a host integration test that exercises Delay record-bank events through the engine/allocator/driver boundary, not only helper-level tests.
- [ ] Track host CI separately from Pi builds; do not make Pi builds a gate unless requested.
- [ ] Re-run host CI after each meaningful integration change and record the exact tested commit.
- [ ] Keep PR #3 open until the native Delay lifecycle and known acceptance criteria are addressed or explicitly accepted as limitations.

## P3 — Physical/reference validation (requires user instrument)

- [ ] Compare generated audio and register writes against a real Yamaha TX81Z and/or DX11 for PEG, portamento, LFO/VIB, Pan, and Delay.
- [ ] Capture register traces for Delay timer cadence, M7796 producer/state, operator attenuation, and multi-echo Note Off behavior.
- [ ] Verify MIDI SysEx bank + microtuning + performance package transfers end-to-end on the intended hardware.
- [ ] Record firmware version, setup, test patch/performance, MIDI sequence, expected observation, and measured result for every hardware test.

## Explicitly out of scope for this branch

- DreamDexed integration.
- Raspberry Pi build work as a routine development gate.
- Physical OPZ bus/controller adapter work.
- Merging PR #3 without explicit owner approval.
- Putting synth patch/voice parameters in INI; INI remains hardware/application configuration only.

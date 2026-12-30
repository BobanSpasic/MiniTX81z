# Current continuation checkpoint — software sound and effects (2026-12-30)

Repository: https://github.com/BobanSpasic/MiniTX81z  
Active integration target: `DX11`  
Work branch: `feature/audio-effects-correctness`  
Pull request: [#3](https://github.com/BobanSpasic/MiniTX81z/pull/3) — open, base `DX11`; do not merge without explicit approval.  
Base head: `d0ff1e1c6c2f06afc196403379f3fdadb3157f35`  
Work head: `e05c3e38a26061f8e05842fee989b852b248279a`
Latest exact-head host workflow: queued (run 52644289654); latest exact-head Pi build: queued (run 52644289604). Host tests passed on selector-resolution commit `4bc2aa3f65f546aced0135ba4e60ccf8b88edb29` (run 52644128461). Full Pi build workflow passed on earlier code head `befa298c16c055166b6521a2be20746918f8d50e` (run 52643335676), including Pi 4 64-bit. The newer selector and chord-decoding changes still require exact-head host and Pi validation.

## Architecture clarification

MiniTX81z is a software emulator. The real OPZ GPIO/register bus adapter is not required and is not part of the implementation roadmap. The engine's register sink is connected to software YM2414 emulation.

The runtime currently constructs four `CTX81ZLLEChip` instances per tone generator and passes them to `CTX81ZEngine`. The separate `CTX81ZOPZChip` wrapper around ymfm is compiled but is not the runtime backend selected in `CMiniDexed`. Keep this distinction explicit when evaluating sound quality, CPU cost and emulator fidelity.

## Effects defects addressed in PR #3

- `AudioEffectPlateReverb::doReverb()` returned immediately on bypass without writing its wet output buffers. The audio mixer still adds those buffers to the dry mix, so bypass could inject uninitialized stack contents. The bypass path now clears both wet output buffers.
- The plate reverb's LFO phase increment used `(UINT32_MAX + 1)` in 32-bit unsigned arithmetic, which wrapped to zero. The first correction exposed a second issue: the increment formula was inverted. It now uses `2^32 * LFO_frequency / sample_rate`, calculated in double precision before conversion to `uint32_t`.
- Cosine-table interpolation for both LFOs used the 8-bit table index as the interpolation fraction. It now uses the lower 24 bits of the phase accumulator, matching the sine interpolation path.
- Added host regression coverage for zero wet output on bypass and exact nonzero LFO phase increments at 48 kHz; the new test is included in the host-test workflow.
- PR #3 CI was pending when this checkpoint was written. Do not mark the change validated until the host test and Raspberry Pi 4 build for the PR head have completed successfully.

## Stereo sound path work in PR #3

- The original LLE wrapper already exposed two output streams through `Generate(left, right)`; the runtime had discarded them by calling `GenerateMono()`.
- Added per-tone-generator left/right render buffers for the Raspberry Pi multi-core runtime. Four virtual OPZ cores are rendered separately and summed with the existing active-core loudness compensation.
- The standard stereo output and reverb-send paths now consume the stereo buffers instead of the mono fold-down.
- Added `AudioStereoMixer::doAddMixStereo()`. For stereo material, pan acts as balance: centre is neutral, hard-left/right attenuates only the opposite channel. The old mono panner remains unchanged for existing callers.
- The mono fold-down remains available for the legacy 8-channel DAC path and non-multi-core fallback.
- The LLE reset sequence already writes OPZ mode register `0x15=0x01` and `0x0A=0x04`, the stereo-capable configuration described by reverse-engineering notes. The register programmer's per-channel output assignment is retained. Exact SH1/SH2 polarity and final instrument behaviour still need reference capture validation.
- Added host regression tests for centre balance and hard-left/right routing. Host tests passed on code commit `e5a6d5221fdd141e5c5bcf0e02dc6cc0c128f533`; Pi 4 build was still running at the time of this checkpoint.

## DX11 performance effect selector resolution — 2026-12-30

The engine now exposes the current PCED effect selection as a typed TSelectedEffect through GetSelectedEffect():
- EFSEL 0 resolves to Off.
- EFSEL 1..12 resolve in groups of three: Delay, Pan, Chord for EFG1, then EFG2, EFG3 and EFG4.
- The result carries the selected memory index and an explicit MemoryLoaded flag. An unloaded memory is not treated as a valid zero-filled effect; the selector is still reported so the runtime can distinguish “selected but not received” from “off”.
- When loaded, the effect parameters are copied into the result while holding the engine lock, so callers receive a consistent snapshot.
- Regression coverage checks all 13 selectors, all four memory indices, loaded/unloaded distinction and null output rejection.

This is selection/data plumbing only. It does not yet process audio or implement Delay/Pan/Chord playback. In particular, the next algorithm work must account for the DX11 manual's description of Delay as voice retriggering, Pan as routing between output I/II, and Chord as a single key mapped to up to four notes. The Delay and Chord effects act only on the first instrument; Pan's modulation source may be LFO, velocity or note number. These semantics are documented in the DX11 owner's/service material and should drive the next runtime design.

Source commits:
- 72eb995e56f7e23d86db78a7069987651733ea4e — expose resolved performance effect type/memory.
- 7fd1bff6695ee2e04d4ee5a1b9b35c880be828f2 — implement lock-consistent selector resolution.
- cc069d350544e1d9229f817a56f1c514c61c7bb9 — test all selector values and memory-loaded states.

## DX11 chord table pitch decoding — 2026-12-30

Added TEffectMemoryBank::GetChordInterval(). The 48 chord bytes are stored as 12 key-class rows × four chord tones; the decoded interval is the stored value minus 24 semitones.

Evidence: the candidate factory EFG1 dump #1939 contains the C3 row bytes 0x10, 0x13, 0x18, 0x31 (decimal 16, 19, 24, 49). Olaf Dietrich's transcription of that dump identifies the corresponding notes as E2, G2, C3 and C#5. Relative to C3 these are -8, -5, 0 and +25 semitones, confirming the bias of 24 and demonstrating that 49 is a used +25 interval in this factory data. The dump's uploader warns that user files are not verified, and the transcription is presented as a candidate factory preset, so retain the provenance caveat rather than calling it guaranteed factory-original data.

Regression tests verify all four intervals and reject unloaded memories, out-of-range key/note indices and null output pointers. This only decodes the table; it does not yet generate chord voices or decide how out-of-range MIDI pitches are handled.

References:
- DX11 EFG factory dump #1939, hex view and checksum-valid message boundaries: https://www.sysexdb.com/sysex/1939
- Olaf Dietrich's transcription and provenance notes: https://dtrx.de/od/dx11/factory_presets.html

Source commits:
- 18c3e6505df55a26a5c42853aeb10d9871dbbfde — declare chord interval accessor.
- f46161be25ce342b1b9566b9bc9d302c898ad6dd — implement 24-biased interval decoding.
- 671f6b145b504b1866046125fc3c007b2f14012c — add factory-data regression case.

## Native DX11 Chord runtime — 2026-12-30

The first runtime Chord implementation is now present in `CTX81ZEngine::NoteOnUnlocked` / `NoteOffUnlocked`:
- A selected, loaded Chord effect on performance part 0 expands an input note into the four pitches decoded from the selected EFG memory.
- Generated notes bypass the part's input key-range check after the original input note has passed it.
- Out-of-range MIDI pitches are rejected; they are not wrapped.
- Every generated slot stores the original source note and a shared chord-group age. Note-off finds the oldest matching input-note group and releases or sustains all remaining chord members in that group.
- Repeated identical input notes therefore have independent groups. A failed partial chord allocation is rolled back.
- The implementation uses the existing per-part note budget and shared allocator. It does not yet override the DX11 eight-note total hardware polyphony or otherwise reserve four voices.
- Mono/alternate assign modes are not chord-expanded. Chord behaviour in those modes still needs hardware/reference validation.

Regression coverage exercises two overlapping same-note chords, four voices per chord, one-group-at-a-time note-off, and draining PR3 release trajectories before subsequent register-order assertions.

Validation:
- Host tests passed on exact commit `3d29983e0fc1138df105273856860b09425fed75` (run 52648803370).
- Raspberry Pi 4 32-bit and 64-bit build workflow for that exact commit was still in progress when this section was added (run 52648803342); refresh its status before claiming full validation.
- Earlier commit `892a0bc5c9c4d2eff3d648c24a796d8653b3261f` passed both Pi build targets but had a host regression assertion failure caused by leftover PEG release writes; the test was corrected on `3d29983`.

## Pan and Delay algorithm constraints from the DX11 owner manual

Pan is not a generic per-voice stereo panner. Yamaha describes it as varying the balance of two performance instruments assigned separately to output I and output II; instruments assigned to both outputs are excluded. The two parts should normally use the same voice. Its source is LFO, velocity, or MIDI note; direction reverses I→II / II→I, and range 0..99 controls depth. Therefore the runtime must identify the eligible output-I/output-II instrument pair and adjust their relative levels, not simply overwrite one part's stereo pan. LFO mode additionally needs the correct performance LFO source and phase.

Delay is also not an audio-buffer echo. The owner manual says it creates additional notes by reducing operator output, supports up to four simultaneous delayed notes, and turns off the oldest delayed note when a fifth is played. Delay time is 10 ms..1.28 s; each echo is transposed by the configured -24..+24 semitones; feedback 0..7 controls velocity decay; effect level 0..99 sets first-echo velocity. Pitch outside the DX11's roughly eight-octave range is folded back. The exact feedback-to-velocity recurrence and note lifecycle still need to be established before coding the scheduler.

References:
- Yamaha DX11 Owner's Manual, Effects section: https://manuals.plus/m/36bc3f742694b33d9cd38a765e1d4627178b879f12fc604751f3dccd2131755e.pdf
- Yamaha DX11 Operating Manual Pan explanation: https://www.manualslib.com/manual/3359855/Yamaha-Dx11.html?page=24
- Yamaha DX11 Service Manual, EFG parameter ranges: https://analogpolyphonic.com/public/files/yamaha-dx11-service-manual.pdf

## Next sound/effects work

1. Verify the latest Pi 4 build for the stereo-routing changes; fix any compile/runtime issues before proceeding.
2. DX11 EFG1..EFG4 bulk SysEx now decodes into a typed four-memory model and is retained per tone generator. Effect Parameter Change messages (selectors 124, 120, 121, 122) now update loaded memories transactionally. Remaining: consume EFSEL to select the effect, establish chord-value pitch semantics and note-off/voice-allocation behavior, then implement Pan modulation and transposed Delay repeats. These native effects remain distinct from MiniDexed's host plate reverb.
3. Validate SH1/SH2 channel order and polarity and the four output-assignment values against a DX11 or trusted register/audio capture.
4. Compare the LLE backend against the separately available ymfm backend using deterministic register sequences and rendered sample metrics. Do not switch runtime backend without evidence of better DX11 fidelity and acceptable Pi 4 performance.
5. Continue sound-engine validation for PEG, portamento, LFO, operator level scaling, KVS/KLS and controller modulation; distinguish implemented approximations from verified DX11 behaviour.
6. Audit the MiniDexed compressor toggle: its current `ParameterCompressorEnable` handler is empty. Do not invent compressor parameters or claim this is a DX11 onboard effect; establish the intended host-effect behaviour before implementing it.

The older continuation log below is historical research and may contain superseded branch, PR and CI status. This checkpoint is the current session entry point; refresh branch and workflow state before continuing.

---

# MiniTX81z development continuation log

Last updated: 2026-12-29 (resume after OPZ upper-clamp test correction)  
Repository: https://github.com/BobanSpasic/MiniTX81z  
Working branch: `research/three-reference-improvements`  
Latest code commit: `f2f4b4d13626f685c6207aec999384ae9b3ffac9` (Basic Receive Channel routing and MIDI System UI correction); previous documentation checkpoint: `11befcea390b930e505b7981a059b4905b2b8c4d`
Pull request: [#2](https://github.com/BobanSpasic/MiniTX81z/pull/2), targeting `DX11`. Do not merge or retarget without the user's explicit approval.

This file is the restart point after any pause. Refresh the branch HEAD and CI state before continuing; do not assume the state below is still current.

## Current session — pitch-conversion regression audit

### Changes made

Added exhaustive register-level regression coverage to `tests/tx81zopzdriver_test.cpp`:

- Every YM2414 key-code semitone from 0 through 95.
- All four output-assignment combinations and the corresponding fractional-register flag.
- Low and high note clamping.
- Positive and negative half-semitone pitch bend.
- Asymmetric MIDI pitch-bend input limits, including out-of-range caller values.
- All 15 performance detune settings (0..14), including the neutral centre.
- Independent voice transpose and part note-shift combinations, including upper-range clamping.

No synthesis implementation was changed in this step. The tests intentionally establish current register-conversion behaviour before changing any mapping. They are register-programming regression tests, not proof that the current conversion is physically correct; the expected mapping still needs comparison with Yamaha documentation/register captures or the user's TX81Z.

Commits:
- `4859e9945415c1a6f437f4a721d73b03364fddab` — Add exhaustive OPZ pitch conversion regression tests.
- `10a233a4c8787177aef939504cb1a65229c71b78` — Clamp transpose regression expectations to YM2414 range.

### CI and failure investigation (2026-12-29)

- Host workflow [52406908314](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52406908314) on code HEAD `1f442495041ff6a3e5644b54abe85af2b2012cff`: **failed** in `OPZ register-driver tests`; SysEx, voice, extended-voice and performance test executables passed. Exact failure: `tests/tx81zopzdriver_test.cpp:387`, `FindWrite(transposeSink, 0x30) == 1`.
- Root cause: the transpose test expected a neutral fractional register for every case, including the upper-clamped case. `SetPitch()` clamps an over-range pitch to `95 * 128 + 127`, so the maximum fractional-register value for output assignment 3 is `0xfd`, not `0x01`. The key-code expectation was already clamped to key 95. This is a test-expectation correction; no synthesis mapping was changed.
- Corrected test in commit `ab95337cde0205c8d2fcb74784b28983dc7e8176` (`Correct fractional pitch expectation at upper clamp`): expect `0xfd` only when the clamped note is 95, otherwise `0x01`.
- Fresh host workflow [52407212021](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52407212021) for `ab95337cde0205c8d2fcb74784b28983dc7e8176`: queued at last check; result pending.
- Pi build workflow [52406908417](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52406908417), code HEAD `1f442495041ff6a3e5644b54abe85af2b2012cff`: 64-bit and 32-bit jobs were still in progress at last check. This build does not include the test-only correction commit; it does include the same engine implementation.

Do not claim the corrected host test or Pi build passed until their exact workflow results are checked. The log-only commit may trigger another host run; always refresh branch HEAD and select CI for the current SHA.

## Next actions — resume in this order

1. **Check current branch and CI**
   - Fetch `research/three-reference-improvements` branch metadata.
   - Check PR #2 head/base; base is expected to remain `DX11`.
   - Check host test and Pi build runs for the latest HEAD.
   - If the host test fails, inspect the job log and correct the regression expectations or implementation only where evidence supports it.
   - Keep Pi builds as milestone/platform validation; ordinary engine iteration should prioritize host tests.

2. **Complete pitch-conversion audit**
   - First inspect host run `52407212021` (and any newer run for the current HEAD); correct further failures only with evidence.
   - Then add missing edge cases revealed by the tests.
   - Review the current formula in `src/tx81zopzdriver.cpp`, especially note-code/fraction encoding and the treatment of output-assignment bits.
   - Trace Yamaha transpose, part note-shift, detune and pitch-bend ranges from primary documentation or register-level captures. Do not alter offsets based only on a plausible MIDI convention.
   - Explicitly determine whether fixed-frequency operators are unaffected by channel key-code changes at the YM2414 register/engine level; test the correct hardware semantics rather than merely testing that the driver emits a channel pitch.
   - Keep the 64-entry TX81Z ratio map, DET-to-DT1 map and fixed-frequency CRS tests intact.

3. **KVS/KLS accuracy**
   - Current implementation in `src/tx81zopzdriver.cpp` uses 17 velocity anchor rows for KVS and five LS anchor rows for KLS.
   - Replace compact interpolation only when the full measured source data and its provenance can be established and used lawfully. The nornand reverse-engineering page has no clearly declared reusable source-code/data license; do not copy tables wholesale without resolving provenance/licensing.
   - Prefer independently transcribed/derived data with source notes, full boundary tests, monotonicity/range tests, and comparisons at every available source row.
   - Investigate EGBiasSensitivity separately; do not conflate it with KVS or KLS.

4. **PEG and portamento**
   - PEG is already integrated into the audio-chunk update path. Its PR timing and pitch range remain approximate; review the DeicsOnze-derived pitch span and the rate-to-duration curve.
   - Portamento uses logarithmic pitch tracking, but its duration curve is provisional and its interactions with mono note priority, sustain, retrigger and stealing remain incomplete.
   - Check lock duration and worst-case register-write cost before expanding per-frame register updates.
   - Do not change the PEG or portamento curves without a reference-backed test.

5. **Note-state and allocation**
   - Mono note-priority stack is implemented as an initial five-entry history; sustain and Fingered eligibility policies are still not hardware-verified.
   - Keep physical key-down, sustain-latched, PEG release and amplitude-envelope release-tail state distinct.
   - Voice allocation currently uses the existing OldestActive policy. ReleaseTailFirst, WaitForFree, pending-note handling and EG Forced Damp are backlog items, not completed features.
   - Never treat software PEG release completion as proof that the YM2414 amplitude envelope has finished.

6. **LFO and initialization**
   - Audit LFO speed/depth/waveform conversion and reset/power-on register values.
   - Compare to DeicsOnze, Patchwerk FM-DX and authoritative Yamaha material, recording disagreements and limitations.

7. **Hardware comparison**
   - Do not ask the user for hardware testing until they indicate their TX81Z is available.
   - Prepare a repeatable patch and MIDI-event checklist for pitch, bend, transpose, detune, KVS/KLS, PEG, portamento, sustain and mono note priority.
   - Host tests and successful Pi builds do not establish sound equivalence.

## Reference boundaries and project constraints

- DeicsOnze: reference for DX11/TX81Z synthesis behaviour; not a runtime dependency.
- Synth_Dexed: reference for logarithmic portamento trajectories; do not copy DX7-specific assumptions or its known incomplete mode handling.
- Patchwerk FM-DX: relevant independent YM2414/TX81Z comparison, but its own author notes limitations (velocity, envelope bias and pitch EG not played; level scaling/LFO not hardware-verified).
- `iflyhigh/ym2414b`: do not copy code until its license is clarified.
- M-VAVE CZ ring/noise features belong to MiniCZ1 research, not MiniTX81z.
- Preserve MiniDexed/Circle hardware, display, MIDI/audio and INI configuration infrastructure.
- INI is for hardware/runtime configuration. Voice, performance and synthesis patch parameters remain in SysEx/edit buffers and UI; do not put synth patch parameters in INI.
- Keep the Yamaha FB-01, MiniRefaceDX and MiniCZ1 outside this project's compatibility scope.
- Do not merge PR #2 or change branch targets without user approval.

## Backlog status snapshot

| Area | Status | Next gate |
|---|---|---|
| OPZ pitch conversion | Exhaustive tests committed; one upper-clamp fraction expectation corrected in `ab95337`; fresh CI pending | Verify current-head host CI, then validate against Yamaha evidence |
| TX81Z ratio / DET / CRS | Implemented with regression tests | Preserve and expand only if evidence requires |
| KVS / KLS | Compact measured-anchor interpolation | Full measured data, provenance, exhaustive tests |
| EGBiasSensitivity | Incomplete | Establish TX81Z mapping and test independently |
| PEG | Implemented; timing/range approximate | Reference and hardware validation |
| Portamento | Initial logarithmic trajectory implemented; timing approximate | Mode/note-state integration and validation |
| Mono note priority | Initial five-note stack implemented | Sustain/portamento edge cases and hardware validation |
| Voice allocation | OldestActive baseline | Release-tail model, pending queue, optional policies |
| LFO / initialization | Partial audit | Register-level comparison |
| Hardware equivalence | Not established | User's TX81Z comparison report |

## Session completion record

At the end of every substantial development session, update this file with:
- exact branch HEAD SHA;
- commits made and their purpose;
- tests actually run and exact results (including CI run URLs);
- files changed;
- unresolved failures or questions;
- the next single concrete action.

Never write "tests passed" based on a queued/in-progress workflow or an unrun local command.


## Resume addendum — 2026-12-29

- Current implementation/test commit before this log update: `ab95337cde0205c8d2fcb74784b28983dc7e8176`.
- Files changed in that code commit: `tests/tx81zopzdriver_test.cpp` only.
- No driver implementation changes; upper-clamp test now checks the maximum fractional register value (`0xfd`) when pitch clamps to key-code 95.
- Host CI: run `52407212021` queued for the corrected commit; inspect result before proceeding.
- Pi CI: run `52406908417` still in progress for the same engine code, but pre-dates the test correction. Check its 64-bit and 32-bit job results; a new Pi build is not required for this test-only change unless a platform issue appears.
- PR #2 remains open and targets `DX11`; no merge or retarget action taken.
- Host run `52407255233` for the log-only HEAD `78c120b81a71617d0dfa9fe156461639367fba70`: **success**. The corrected pitch-conversion suite passed.
- Fixed-frequency audit: pinned MiniTX81z submodule commit `YM2414-LLE` = `8f41d04858a008dae4ac09d99cdfae28d187b6ba`. In `opz_lle.c`, `pg_fix` is decoded from the operator register bit (around line 1582); the fixed path selects `FNUM=1200` and uses the operator range field (`pg_dt1`) for its shift (around lines 1670-1673), whereas normal mode uses channel-derived `freq_fnum` and `pg_block`. This supports the conclusion that **operator pitch generation** in fixed mode does not follow channel key-code pitch. Important distinction: channel key-code still feeds the envelope key-code path (`eg_kcode`), so do not claim all note-dependent behaviour is disabled.
- Added a driver-register regression in commit `c57af955a9f7d8be1fd6af2c8df215f16704691d`: fixed-mode OP1 coarse/fine operator register writes remain identical at MIDI notes 24 and 84, while channel key-code writes differ. This tests driver programming, not audible output; the LLE source is the evidence for the frequency-generator semantics.
- Host runs [52407372906](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52407372906) and [52407364137](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52407364137) for `c57af955a9f7d8be1fd6af2c8df215f16704691d`: queued at last check. Pi build [52407372920](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52407372920): queued at last check. Earlier Pi builds remain in progress; do not report a build as passed until a run for the current code SHA completes.
- The fixed-frequency host tests for `c57af955a9f7d8be1fd6af2c8df215f16704691d` completed successfully in runs `52407364137` and `52407372906`. See the fixed-frequency audit and Yamaha pitch parameter audit below for current status.


## Fixed-frequency pitch audit — 2026-12-29

- Evidence source: pinned `YM2414-LLE` submodule revision `8f41d04858a008dae4ac09d99cdfae28d187b6ba`, file `opz_lle.c`. The fixed-frequency branch uses a fixed FNUM and operator range field instead of channel-derived FNUM/block for the operator frequency generator. The channel key-code still feeds envelope key-code processing; frequency independence must not be generalized to every note-dependent subsystem.
- Test change: `tests/tx81zopzdriver_test.cpp` compares fixed OP1 operator coarse/fine register values at MIDI notes 24 and 84 and confirms the channel key-code changes. Commit: `c57af955a9f7d8be1fd6af2c8df215f16704691d` (`Test fixed-frequency pitch independence`).
- CI for this exact code commit is pending: host runs `52407372906` / `52407364137`; Pi build `52407372920`.
- No synthesis implementation changed. No Yamaha transpose/detune/pitch-bend range has been changed or declared hardware-correct.


## Yamaha pitch parameter range audit — 2026-12-29

Primary references reviewed:
- Yamaha TX81Z Owner's Manual, Function parameters (printed page 21), Performance Edit (printed page 39), and System Exclusive Data Format (printed pages 71–73): https://audioschematics.dk/wp-content/uploads/media/manuals/instruments/tx_81z_manual.pdf
- Yamaha TX81Z Service Manual, Voice Edit Parameters (VCED) and Performance Edit Parameters (PCED), printed pages 19–20: https://mgregory22.me/tx81z/files/Yamaha_TX81Z_ServiceManual.pdf

Confirmed parameter ranges and centres:
- Voice Transpose / “Middle C =”: VCED 0..48, centre 24.
- Voice Pitch Bend Range: VCED 0..12 semitones; the owner manual states 12 gives one octave up/down and 0 disables pitch bend.
- Performance Instrument Detune: PCED raw 0..14, centre 7; owner manual describes the display range as -7..+7 and says each instrument can be tuned independently.
- Performance Note Shift: PCED raw 0..48, centre 24; owner manual explicitly says it shifts in semitone steps and ±24 represents ±2 octaves.
- Operator DET is a separate VCED parameter, raw 0..6 with centre 3. Do not conflate operator DET with performance Instrument Detune.

What remains unverified:
- The Yamaha manuals do not specify the cents-per-step scale for Performance Instrument Detune. The current driver adds 8 units in its 1/128-semitone pitch representation per raw step (1/16 semitone, 6.25 cents); keep this as a provisional mapping, not a manual-confirmed fact.
- The manuals define voice transpose and performance note shift independently, but do not explicitly describe their combined arithmetic. The driver currently adds both offsets; retain the register-level regression coverage but do not claim the combination is hardware-verified.
- The manual confirms the pitch-bend range in semitones, but the exact conversion to YM2414 fractional-register values remains a driver/register mapping test, not proof of audible equivalence.

Regression extension:
- Commit `f9aeefe551e4a686272173186ed46851a22d84d1` adds tests for every pitch-bend range 0..12 at both MIDI endpoints, every voice-transpose value 0..48, every performance note-shift value 0..48, and combined low/high pitch clamps.
- No synthesis implementation was changed.
- Exact-head CI for this test commit: host run `52407568950` and Raspberry Pi build `52407568941`, both queued when recorded. Do not report either as passed until completed.

Next action: verify both workflows for `f9aeefe551e4a686272173186ed46851a22d84d1`. If host tests pass, continue with KVS/KLS accuracy and EGBiasSensitivity as specified above, keeping the performance-detune step scale open pending better evidence or a real TX81Z comparison.


## Operator output sensitivity audit — 2026-12-29

Primary Yamaha documentation:
- TX81Z Owner's Manual, printed page 16: EBS is per-operator 0..7; it changes output level in response to EG Bias. KVS is per-operator 0..7 and changes output level with MIDI note velocity. Carriers affect volume; modulators affect timbre. https://audioschematics.dk/wp-content/uploads/media/manuals/instruments/tx_81z_manual.pdf
- Same manual, printed page 20: Level Scaling is 0..99; it reduces operator output level as notes rise, with the curve starting around C1 and LS=99 reaching zero by G6. The manual explains the purpose but does not publish the full transfer curve.
- VCED SysEx table confirms LS 0..99, EBS 0..7 and KVS 0..7. BC EG Bias is a global voice parameter 0..99.

Independent TX81Z hardware-analysis reference:
- Nornand's 2020-11-21 Output Level analysis describes the TL attenuation sum as master volume + algorithm + output level + level scaling + key velocity sensitivity + EG bias sensitivity. It publishes full measured KLS and KVS tables and notes that the exact formula is unknown.
- Nornand's 2020-11-24 Breath Control analysis says EG-bias attenuation depends on BC EG Bias (global 0..99), per-operator EBS (0..7), and MIDI CC#2 breath (0..127). It reports a note-on TL write without bit 7 and breath-driven TL writes with bit 7 at roughly 48 updates per second. The article publishes a full measurement table but explicitly says the formula is unknown.
- These are independent measurements, not Yamaha-published formulas. The articles do not state a reusable data/code license; do not copy their full tables into the repository without resolving permission/provenance. Existing compact KVS/KLS anchor data remains unchanged.

YM2414-LLE cross-check:
- At pinned revision `8f41d04858a008dae4ac09d99cdfae28d187b6ba`, `opz_lle.c` captures the full TL register byte and uses bit 7 to select the ramped TL update path (around lines 1759–1784). This is consistent with the measured breath-update writes, but does not provide the TX81Z-side EBS attenuation formula.

Current implementation gap:
- `CTX81ZVoice::GetOperator` already decodes `EGBiasSensitivity`; `GetGlobalParameters` already decodes `BreathEGBias`.
- `CalculateTotalLevel` currently sums output level, carrier volume, algorithm offset, KVS and KLS only. It does not include EBS.
- `SetController` handles mod-wheel/breath/foot/aftertouch LFO modulation but does not update operator TL from BC EG Bias. It has no cached per-channel note/velocity/part state needed to recompute the complete TL attenuation safely.
- Therefore EBS is parsed but not synthesized. Implementing it requires a deliberate per-channel state/update design and a verified EBS mapping; do not add a guessed curve.
- Potential KLS note-range discrepancy to resolve: the owner manual describes the curve as beginning around C1 and reaching zero by G6, while the measurement table uses MIDI-note groups 30..108. The code follows the measured table's note groups; compare Yamaha octave naming and actual hardware before changing it.

Next action: investigate the TX81Z firmware's EBS attenuation/update routine (or obtain independent real-hardware captures) to establish the mapping and TL bit-7 update timing. Keep KVS/KLS compact anchors unchanged until data reuse permission or independent measurements are available. No EBS implementation change was made in this audit.


### Firmware-memory-map leads and independent emulator comparison

The Nornand 2023-06-26 TX81Z memory-map analysis provides concrete addresses for the next clean-room investigation:
- SRAM `$7853-$7872`: 32 bytes of per-channel/operator EBS values, populated from ROM routine/table around `$9D7E`.
- SRAM `$78D3-$78F2` and `$78F3-$7912`: two 32-byte KVS tables, sourced around ROM `$A00E` and `$A010`.
- SRAM `$7943-$7CE2`: per-channel LS tables (29 × 4 × 8 bytes).
- SRAM `$7D33-$7D3A`: per-channel BC EG Bias values.
- ROM `$9D89-$9D90`: EBS scale lookup `00 25 49 6E 92 B7 DB FF`, i.e. EBS 0..7 mapped approximately linearly to 0..255. This is a sensitivity scale, not the complete breath-to-TL attenuation function.
- ROM `$9FBC-$9FD8`: 29-byte Level Scaling attenuation parameter table.
- ROM `$A0E4-$A0F0`: Pitch Bend Range lookup table.

The likely next reverse-engineering target is the routine around `$9D7E` that populates the per-operator EBS values, followed by the code that combines those values with per-channel BC EG Bias and CC#2 breath. Nornand's call-graph article identifies the Timer2 handler at `$8018` as the periodic path for pitch bend/portamento/PMD/AMD; its role in the EBS update still needs confirmation.

Independent DeicsOnze comparison (user's `BobanSpasic/deicsonze` GPL-2.0-or-later fork):
- Its KVS implementation uses `exp(-ln(2)*KVS)` blended linearly with normalized velocity.
- Its KLS implementation uses a simple exponential note curve with threshold MIDI note 24.
- It parses and stores EBS and BC EG Bias but does not apply them in the operator amplitude calculation. It is therefore a useful independent approximation, not a hardware-accurate EBS reference; do not replace MiniTX81z's measured KVS/KLS anchors with these formulas.

References:
- Nornand memory map: https://nornand.hatenablog.com/entry/2023/06/26/115707
- Nornand call graph: https://nornand.hatenablog.com/entry/2023/05/30/175551
- User's DeicsOnze fork: https://github.com/BobanSpasic/deicsonze/blob/master/src/deicsonze/deicsonze.cpp


### Aftertouch-to-breath routing

The TX81Z Programmer documentation's System Editor section states that the system setting **AT -> BC** makes aftertouch messages act like breath-controller messages. Its EG Bias documentation also describes BC as the overall EG-bias control and EBS as the per-operator amount. This means a complete EBS implementation must account for the system-level AT->BC route, not just CC#2:
- https://github.com/mgregory22/tx81z-programmer/blob/08dd21c3e15bd664e82cb1c48685135a475c2978/doc/res/egbias.html
- https://github.com/mgregory22/tx81z-programmer/blob/08dd21c3e15bd664e82cb1c48685135a475c2978/doc/res/system_editor.html

The current MiniTX81z driver receives breath and aftertouch values but has no AT->BC system-setting state. Treat this as a required dependency for a complete controller implementation; do not silently combine breath and aftertouch or assume precedence until verified.


### BC/EG Bias parser regression

- Commit `6a179397631d04e62ba8b949308ea2de3dce2116` adds assertions that VMEM and VCED decoding preserve BC pitch, BC amplitude, BC pitch bias, and BC EG Bias values. This locks down the global input parameter before EBS implementation.
- Host test run `52408278123` was queued for this commit when recorded.
- Raspberry Pi 1/2/3/4/5 kernel builds for the prior test-only pitch-range commit `f9aeefe551e4a686272173186ed46851a22d84d1` all completed successfully; artifact-combination step was still queued.


### CI checkpoint and future hardware EBS capture

- Host tests for parser assertion commit `6a179397631d04e62ba8b949308ea2de3dce2116` completed successfully in run `52408278123`.
- The full Raspberry Pi kernel matrix for the preceding pitch-range test commit `f9aeefe551e4a686272173186ed46851a22d84d1` passed: Pi 1/2 (32-bit) and Pi 3/4/5 (64-bit). Artifact-combination was still running at the last poll. The intervening commit only changes test assertions, not production source.
- Current PR base remains `DX11`; no merge or retargeting performed.

Future EBS hardware capture, if/when a logic-analyzer test is available:
1. Use a simple single-carrier patch, neutral KVS/KLS, and fixed velocity so only EG Bias changes.
2. Record YM2414 TL writes for the active operator while sweeping CC#2 through 0, 32, 64, 96 and 127 with BC EG Bias high and EBS 7.
3. Repeat with EBS 0, BC EG Bias 0, and with AT->BC enabled/disabled to establish routing and precedence.
4. Capture the TL data byte including bit 7 and update cadence; compare against the measured ~48 Hz behaviour before implementing the software update path.
5. Keep the complete measured table out of source until reuse permission is resolved; derive an independent formula or obtain a separately captured dataset.

Next action remains firmware EBS mapping investigation around ROM `$9D7E` and the per-channel BC EG Bias update path. Do not add an estimated EBS attenuation curve.


## High-priority DX11 data-format conformance finding — 2026-12-29

Primary source: Yamaha DX11 Service Manual, MIDI Data Format, printed pages 48–50:
https://analogpolyphonic.com/public/files/yamaha-dx11-service-manual.pdf

Confirmed by the Yamaha table:
- DX11 VCED KVS parameter 9 is **0..7**. TX81Z owner/service manuals also specify KVS 0..7.
- DX11 ACED2 is 10 bytes. Parameters 0–3 are AT Pitch, AT Amplitude, AT Pitch Bias and AT EG Bias. Bytes 4–9 are explicitly **reserved**.
- DX11 ACED2 is sent before ACED and VCED in a combined voice-edit dump. Yamaha documents distinct reception cases: VCED-only resets ACED and ACED2; ACED-only resets ACED2; ACED+VCED resets ACED2; ACED2+ACED+VCED retains all three.
- DX11's manual defines ACED2 AT EG Bias, so its EBS implementation must account for the direct aftertouch EG-bias path. Do not assume the TX81Z-only system setting A.Touch→BC is the DX11 routing model.
- ACED3 is not defined in this DX11 service manual; the current code already labels ACED3 as V50-family.

Current code has a model-family leakage risk:
- `CTX81ZVoice::LoadVCED` accepts KVS values 8..14 and encodes a negative-KVS sign in VMEM byte 9 bit 5. `GetOperator` interprets byte 9 bits 5/6 as negative KVS/negative LS. Those bits are reserved in the DX11/TX81Z VMEM layout; do not treat them as DX11 features.
- `CTX81ZVoiceExt::LoadACED2` maps ACED2 bytes 4..7 to per-operator FixedFrequencyRangeMode and byte 8 to LevelScalingNegative. Yamaha defines all six bytes as reserved for DX11. Preserve these bytes as opaque reserved data in the DX11 profile; do not map them into sound-engine fields.
- `GetOperatorExtension` reads the reserved bit 6 as FixedFrequencyRangeMode. This interpretation must be disabled for DX11.
- The existing negative-KVS/negative-LS and ACED2 extension tests currently encode assumptions beyond the DX11 specification. They need to be split into explicit DX11 and optional V50-profile tests rather than treated as DX11 conformance tests.
- The code's current low-level LoadVCED/LoadACED/LoadACED2 methods preserve independently loaded groups. This is useful for the documented ACED2→ACED→VCED sequence, but the MIDI receive layer must also implement Yamaha's reset rules for standalone and partial sequences. Audit the actual receive call path before changing these methods; do not simply clear extensions in LoadVCED, because that would erase ACED2 when the final VCED arrives in a complete sequence.

Recommended correction:
1. Make DX11/TX81Z the explicit default profile.
2. For DX11, validate KVS as 0..7; treat VMEM byte 9 bits 5/6 as reserved; treat ACED2 bytes 4..9 as opaque reserved bytes; do not activate ACED3/V50-only behaviour.
3. Preserve the raw reserved bytes for lossless round-trip where the SysEx format requires it.
4. Keep V50-only signed KVS/LS and ACED2/ACED3 extensions behind a separate future V50 profile. Do not discard that research; just stop applying it to DX11 by default.
5. Add tests for each Yamaha reception case (VCED-only, ACED-only, ACED+VCED, ACED2+ACED+VCED) at the SysEx/engine integration boundary.

This finding takes priority over the EBS implementation. First separate DX11-defined data from V50-only extensions; then implement DX11 EBS using the documented BC and AT EG Bias controls.


### DX11 reserved-field correction — implementation checkpoint

Code changes on `research/three-reference-improvements`:
- `10f5b4ca4c83048fdbf50a4c766baf56cd4ee7d5`: `TACED2` now models bytes 4..9 as six reserved bytes.
- `247b7ea480f2e79fe91e6bfb1d35b5f7a26a251b`: ACED2 load/export preserves all ten bytes and no longer maps reserved bytes into operator flags.
- `b3ccc3792e4526efa060dbebb163483727fc9e17`: DX11 voice decode rejects reserved VMEM byte-9 bits, decodes KVS as 0..7, and stops interpreting reserved ACED bit 6 as FixedFrequencyRangeMode.
- `1fdffc0e84b12f1528cf45ec92b9a1791ee4e7c4`, `10a7e83264026507a65340cd822ce9b99b8b0c3e`, `a0806e0a2a5a7a220f11cc3c849d14872340fd68`: tests updated for ACED2 reserved-byte round-trip, KVS 0..7, and rejection of DX11 reserved sign bits.

CI for exact code head `a0806e0a2a5a7a220f11cc3c849d14872340fd68`:
- Host run `52409346440`: completed successfully.
- Raspberry Pi build run `52409346385`: 32-bit and 64-bit jobs are both in progress at submodule checkout; no kernel result yet.
- Do not report this correction as passing until both workflows finish.

Previous baseline remains green: host tests for `6a179397631d04e62ba8b949308ea2de3dce2116` passed; the Pi 1/2/3/4/5 kernel matrix for `f9aeefe551e4a686272173186ed46851a22d84d1` passed.

Next action: verify CI for `a0806e0a2a5a7a220f11cc3c849d14872340fd68`. If green, audit and implement Yamaha's SysEx partial-group reset semantics at the MIDI receive boundary, then proceed with DX11 EBS using both BC EG Bias and ACED2 AT EG Bias. Keep V50-only fields separate from the DX11 default profile.


CI update after the last checkpoint: host run `52409346440` completed successfully for code commit `a0806e0a2a5a7a220f11cc3c849d14872340fd68`. Raspberry Pi run `52409346385` remains active; both 32-bit and 64-bit jobs are still resolving pinned submodule commits, so the target build is not yet verified.

## Yamaha layered voice format and receive semantics — 2026-12-29

Parameter-lineage correction based on the user's clarification and primary Yamaha manuals:
- VCED is the DX21/27/100-compatible base layer; it remains active in TX81Z and DX11 and must not be treated as superseded by ACED.
- TX81Z ACED adds operator fixed-frequency/range/fine-frequency, waveform and EG-shift controls plus global reverb-rate and foot-controller controls. These complement base VCED values; they do not replace the entire VCED operator record.
- DX11 ACED2 adds direct aftertouch pitch/amplitude/pitch-bias/EG-bias controls. It complements VCED breath-control parameters; the synthesis combination of BC and direct AT EG-bias remains unverified.
- TX81Z VCED parameter 68 (sustain) is marked as an added parameter; TX81Z leaves VCED 87–92 unused. DX11 uses VCED 87–92 for PEG stages. ACED2 is a separate 10-byte group; it is not the container for the DX11 PEG.
- DX11 ACED2 bytes 0–3 are defined; bytes 4–9 are reserved. ACED3 is outside the DX11 profile and remains a V50-family lead.

Yamaha receive-state implementation on research/three-reference-improvements:
- Added CTX81ZSysEx::TVoiceEditSequence to track consecutive ACED2 → ACED → VCED groups independently per tone generator.
- Added transactional engine entry points LoadVoiceEditWithReset and LoadAdditionalVoiceEditWithReset. They stage a copy of the edit buffer, apply validated data and requested ACED/ACED2 resets, then commit under the engine lock. Existing low-level methods remain extension-preserving.
- CMiniDexed::checkSystemExclusive now applies Yamaha's DX11 rules: ACED alone resets ACED2; ACED2→ACED preserves ACED2; VCED alone resets ACED and ACED2; ACED→VCED preserves ACED but clears ACED2; ACED2→ACED→VCED preserves all three. Unrelated recognized or unrecognized SysEx messages break the pending sequence. ACED3 remains outside this DX11 reset matrix.
- Corrected the stale LoadVCED comment: the low-level decoder preserves extension bytes; reset semantics belong at the receive boundary.
- Added state-transition tests in tests/tx81zsysex_test.cpp and transactional extension-reset tests in tests/tx81zengine_test.cpp.

Validation still required for this new code: run the complete host test workflow and Pi 1/2/3/4/5 build matrix against the resulting branch HEAD. Do not treat the prior successful run as validation of these changes.

Next action after CI: inspect the exact code diff and host/Pi results, then continue the parameter-level ACED mapping and investigate the DX11 BC-vs-AT EG-bias path without inventing an attenuation formula.

## VCED CRS + ACED FIN (RATIO) mapping checkpoint — 2026-12-29

The parameter-level review has identified a concrete coarse/fine pair:
- VCED operator CRS is the base 0..63 frequency/ratio code. The TX81Z encoding is mapped through the existing 64-entry ratio table to the YM2414 coarse multiplier/detune representation.
- TX81Z ACED adds FIN (RATIO), a four-bit additional ratio component. It is not a replacement for CRS. `CTX81ZOPZDriver::ProgramVoice` sends the coarse value and the banked fine value separately; the pinned YM2414-LLE revision `8f41d04858a008dae4ac09d99cdfae28d187b6ba` captures them in `reg_op40_l` / `reg_op40new_l` and consumes them as `pg_multi1` / `pg_multi2`.
- Existing code already transfers both fields, but there was no exhaustive driver-level regression for the complete CRS × FIN space. Added a test sweep over all 64 CRS values and all 16 FIN values, checking both writes to the operator-frequency register.
- Remaining research: determine whether FIN (RATIO) is ignored or repurposed in fixed-frequency mode, and verify the full coarse/fine interpretation against the Yamaha service manual and/or a hardware capture. Do not assume the ratio-mode interpretation automatically applies to fixed mode.

Validation for the new regression test is pending; host workflow should be checked on the latest branch HEAD. The production receive-state implementation's host suite passed on commit `84b961e2a706e4ca4559e724f5bec323946db3fa` (run `52410967585`). The Raspberry Pi build matrix for that code commit is still running as workflow `52410970739`.

## TX81Z firmware EBS reverse-engineering checkpoint — 2026-12-29

New primary reverse-engineering lead: https://github.com/raybellis/TX81Z (public TX81Z firmware disassembly, `hi.asm`). Do not copy its assembly or ROM lookup tables verbatim; use it to derive and test the behavior.

Important findings:
- `F_9D68` uses the EBS parameter to index the eight-value `D_9D89` sensitivity map and stores per-operator values in SRAM `$7853`.
- `F_A110` reads VCED offset `$4C` (BC EG Bias range, parameter 76), applies `MUL_660`, and writes per-channel range values to `$7D33`.
- `F_A100` separately loads VCED offset `$43` (Foot Controller Volume, parameter 67) into `$7D1B`.
- `F_A68F` computes dynamic TL updates from `INST_BREATH`, BC EG Bias range, per-operator EBS sensitivity and nonlinear curve `D_A82B`; it also combines the result with existing per-operator level values and a separate controller-volume contribution. It is called from the periodic update path and during note-on.
- `F_A155` is the base KVS/KLS note-on TL calculation. EBS is a separate dynamic update path, confirming that the current MiniTX81z implementation is incomplete when it only computes OUT/KVS/KLS.
- `RX_AFTERTOUCH` routes aftertouch into `INST_BREATH` when `SYS_AT` is enabled; `RX_CC_BREATH` ignores CC#2 in that mode. TX81Z aftertouch-to-breath selects the source feeding the same BC/EBS path.
- `D_A82B` is a 256-entry nonlinear curve with a logarithmic shape. A simple log2 expression is close but not exact; keep the exact mapping open until derived or measured.
- DX11 ACED2 direct AT EG Bias is not represented in this TX81Z firmware. It must remain a separate DX11 path until its combination with BC EG Bias is verified.

Next EBS work: label `$7D23` / `$7D2B` and the sign/algorithm branches in `F_A68F`; determine the exact `D_A82B` mapping without copying the ROM table; then add EBS to the dynamic total-level path and refresh active notes on breath/aftertouch changes. Host tests should cover EBS 0/7, BC EG Bias 0/99, zero/full breath, foot-volume interaction and live controller changes.

## Validation checkpoint for the receive-state and frequency work

- Production receive-state implementation commit: `84b961e2a706e4ca4559e724f5bec323946db3fa`.
- Latest code/test branch head before this documentation-only checkpoint: `213b5ec68b84486014b980c15e08eefc7750583f`.
- Host test workflows `52410967585`, `52411207085` and `52411214614`: success. The latest PR host run includes the full CRS × FIN regression.
- Latest Pi matrix workflow `52411214667` for code/test head `213b5ec68b84486014b980c15e08eefc7750583f`: all five kernel builds passed (Pi 1/2 32-bit; Pi 3/4/5 64-bit). The two build jobs completed successfully; combined-artifact packaging was queued at last check. The later head change `8ed7aca50f2c5a4fa0f128ff65fc851b729644bf` only updated documentation. A duplicate Pi matrix for that docs-only head is running as workflow `52411821072`.
- A prior host run exposed an accidental removal of the `memcpy(m_Data, temp, DataSize)` commit in `LoadVCED` while updating its comment. The copy was restored in commit `2ed314d5672661f557c4fecb326728c3d847549c`; the subsequent full host run passed. Preserve that final copy operation.
- The PR remains open and draft, targeting `DX11`; do not merge or retarget without explicit user approval.
## TX81Z EBS implementation checkpoint — 2026-12-29

Implemented the first firmware-derived dynamic EBS total-level path on `research/three-reference-improvements`:
- `src/tx81zopzdriver.h/.cpp`: `SetLevel` now accepts live breath and foot values. EBS sensitivity maps through Yamaha's 8-step map; BC EG Bias and Foot Controller Volume use the firmware's `MUL_660` scale; the remaining BC range is multiplied by operator EBS sensitivity and passed through a deterministic integer logarithmic attenuation curve.
- The 256-byte `D_A82B` ROM curve was not copied. It is described by `floor(256 - 32*log2(x))` for x>=2, with x=0/1 returning 255 and eleven one-step exceptions. A Q24 repeated-squaring integer log routine reproduces the derived function without floating-point math.
- Foot Controller Volume adds attenuation to carrier operators only. The algorithm mapping agrees with the existing `IsCarrier` mapping and tests cover algorithms 0 and 4.
- `src/tx81zengine.cpp`: initial EBS TL is applied before key-on; active notes are refreshed on breath CC#2, foot CC#4, channel volume CC#7 and expression CC#11 changes.
- `tests/tx81zopzdriver_test.cpp`: breath 0/64/127, foot-volume and algorithm/carrier tests.
- `tests/tx81zengine_test.cpp`: live EBS updates on active notes as breath and foot controllers change.

Important accuracy caveats:
- Current final conversion rounds the half-TL dynamic offset up. Original firmware's RORA carry is state-dependent on output/effect flags and M7767; exact conditions remain to be decoded.
- Firmware periodically calls F_A68F and includes a D_A92B change-rate curve. Current implementation updates immediately on MIDI controller changes; smoothing/ramp timing is not yet implemented.
- Firmware reset writes `$FE` into INST_FOOT (the doubled CC#4 value 254, corresponding to MIDI foot value 127). Both engine constructors now initialise `Foot=127` to match this. The test explicitly sends CC#4=0 before its first note to isolate the BC EGBias path. Whether firmware repeats this reset on every program/part change remains open.
- TX81Z A.Touch→BC is a system setting that routes aftertouch into the same breath input. The current project still needs a setting for this; don't unconditionally map aftertouch to breath.
- DX11 ACED2 direct AT EG Bias is separate and remains unimplemented pending DX11-specific evidence.

Validation update for the EBS implementation:
- Host workflow `52413707138` passed all host test groups for code/test head `8ab29ba633449a027659eb8daefb9c0f41063ac5`, including driver EBS tests and live engine CC#2/CC#4 integration.
- Earlier engine test failures were useful: debug showed the voice's BC EGBias=99, FC Volume=99 and OP1 EBS sensitivity=7, but the polyphonic note-on still programmed base TL only. The first integration patch had added EBS to the mono-note start path but missed the ordinary polyphonic path. Commit `8ab29ba...` adds the same pre-key-on SetLevel call to the polyphonic path; the full host suite then passed.
- The test fixture uses Yamaha's actual VMEM operator order `{30,10,20,0}`; a previous fixture incorrectly assumed a simple reverse order and has been corrected.
- Latest Pi matrix workflow `52413712680` for head `8ab29ba...` is running; both 32-bit and 64-bit jobs were still resolving pinned submodules at last check. Do not call the EBS implementation Pi-verified until all Pi 1/2/3/4/5 kernel builds and artifact packaging complete.
- The additional PR host run `52413712711` is queued; the push host run is already green.

Next action: check host and Pi CI. If green, decode the F_A68F D_A92B smoothing and final rounding state, investigate `$FE` foot initialization, and add the explicit TX81Z A.Touch→BC configuration path before attempting DX11 direct AT EGBias.

## Foot-controller reset alignment — 2026-12-29

The firmware routine `F_C832` resets `INST_FOOT` to `$FE` (the controller value is doubled, so this represents CC#4 value 127). Both `CTX81ZEngine` constructors now initialise each part's `Foot` controller to 127. This removes the known power-on default mismatch. The exact reset triggers during program/part changes remain to be confirmed. Validation update:
- Host workflow `52414032559` passed all test groups for test head `6fa51df34e791fc16794a600b0917520f162e200`, including the explicit firmware-default-foot assertion and live EBS controller tests.
- The code commit containing the foot-default change is `f41bd02af6a5769b52f72ffb7697dc1fb19cdbda`; the later commit `6fa51df...` adds tests only.
- Pi matrix workflow `52413914272` for code head `f41bd02...` is still running. Pi 1/2 32-bit and Pi 3/4/5 64-bit results are not final yet; check all five builds and artifact packaging.


## EBS integration validation — 2026-12-29

The host test suite is green after fixing the polyphonic note-on path and aligning the default foot controller:
- Host workflow `52414032559` passed all groups on test head `6fa51df34e791fc16794a600b0917520f162e200`.
- The test now verifies the default foot value of 127 (firmware `$FE` doubled representation), then explicitly moves CC#4 to zero and checks the independent BC EGBias response to CC#2.
- Both mono and poly note-on paths apply EBS before key-on. Live CC#2/CC#4 changes update active notes. CC#7/CC#11 recompute the base+EBS total level.
- Pi matrix `52413914272` is still in progress for code head `f41bd02af6a5769b52f72ffb7697dc1fb19cdbda`; do not mark Pi verified until Pi1/2/3/4/5 and artifact combination succeed.


## TX81Z MIDI system-control settings research — 2026-12-29

The owner manual's Utility section (page 25) specifies two global MIDI controls relevant to the remaining aftertouch work:
- Cont. Change: `off`, `norm`, or `G1–G16`. `norm` receives controllers per instrument/channel; `G1–G16` selects a global MIDI channel whose CCs affect all instruments in Performance mode; `off` ignores controller changes (sustain remains received).
- A.Touch→BC: `off/on`. When on, channel aftertouch is treated as Breath Controller CC#2; firmware `RX_AFTERTOUCH` gates this with `SYS_AT` and `SYS_COINF`, while `RX_CC_BREATH` ignores CC#2 when `SYS_AT` is enabled.

This is not the DX11 ACED2 direct AT EG Bias parameter. Keep the two pathways separate. The engine currently has per-part channel routing but no runtime system-level Cont. Change mode/global controller channel/A.Touch→BC settings. Add these through a runtime system-settings API and the synth UI, not the hardware INI configuration. Owner manual reference: https://www.thesnowfields.com/manuals/Yamaha%20TX81Z.pdf#page=26.

The EBS implementation and host tests are green (host workflow `52414032559`, test head `6fa51df34e791fc16794a600b0917520f162e200`). Pi matrix `52413914272` for code head `f41bd02af6a5769b52f72ffb7697dc1fb19cdbda` is still running; check all five kernel targets and artifact packaging before marking Pi validation complete.


Additional F_A68F trace detail: the final RORA carry is selected by `M776B` bit 1 and `M7767`. The timer path decrements the three-step `M7767` countdown and skips `F_A68F` while it is nonzero; the exact controller/voice conditions that arm this state still need tracing. Treat current round-up behavior as a deliberate approximation, not a hardware-exact result.


## Pi 1–5 validation / artifact packaging status — 2026-12-29

- In workflow `52413914272`, all five kernel compile steps passed: Pi 1 and Pi 2 (32-bit), Pi 3, Pi 4 and Pi 5 (64-bit).
- The 32-bit job completed and uploaded its artifacts successfully.
- The 64-bit job failed after all three kernels had compiled, during `Prepare SD card content for 64-bit`: Circle's boot firmware Makefile returned error 8 while downloading/assembling boot firmware. The 64-bit artifact upload and combine job were skipped. This is an SD-card/boot-firmware packaging failure, not a kernel compile failure.
- The failed 64-bit job was re-run using GitHub Actions job retry. Retry job ID `162134867542` is in progress at last check; it is rebuilding the 64-bit images and retrying packaging. Verify upload and artifact combination before calling the full Pi validation successful.
- Host workflow `52414032559` passed all groups on test head `6fa51df34e791fc16794a600b0917520f162e200`.


## TX81Z system controller routing implementation — 2026-12-29

The engine now exposes runtime APIs for the TX81Z Utility settings documented in the owner's manual:

- `CTX81ZEngine::SetControllerChangeMode()` accepts `ControllerChangeOff`, `ControllerChangeNormal`, or `ControllerChangeGlobal`, plus the selected global MIDI channel (0..15).
- `ControllerChangeOff` ignores ordinary Control Change messages but continues to receive sustain CC#64, matching the manual's explicit exception.
- `ControllerChangeNormal` routes controller messages to Performance parts by each part's receive channel (including omni receive channel 16).
- `ControllerChangeGlobal` retains normal per-part routing and additionally broadcasts messages received on the configured global channel to every enabled Performance part, regardless of its receive-channel assignment.
- `CTX81ZEngine::SetAftertouchToBreath()` implements TX81Z A.Touch→BC. When enabled, channel pressure (internal event ID `0xD0`) is converted to the same breath-controller CC#2 state and dynamic EBS update path. Ordinary CC#2 is suppressed while the option is enabled.
- Defaults preserve the pre-existing engine behaviour: normal controller routing, global channel 1 (stored as MIDI channel 0 but unused in Normal mode), and A.Touch→BC disabled.

Implementation files:
- `src/tx81zengine.h`: runtime setting enums, setters and state.
- `src/tx81zengine.cpp`: controller filtering, normal/global routing, aftertouch source substitution, and sustain exception.
- `tests/tx81zengine_test.cpp`: two-part routing tests for global-channel broadcast, per-part normal routing, A.Touch→BC/CC#2 suppression, Off-mode sustain reception, and invalid-setting rejection.

These are engine runtime settings only. They are deliberately not added to `MiniTX81z.ini`; hardware INI configuration remains separate from synthesizer system settings. A user-facing menu/UI and a TX81Z System SysEx read/write profile are not yet wired to these setters.

Commits:
- `85f9d6856a6ba5d70941b22cd791a2ab8624360e` — declare runtime controller-routing settings.
- `ccc451a81e2b44f6fa85611baa6aafb3a3313d85` — implement TX81Z controller change and aftertouch routing.
- `ca06bc9e6c4f9cc08889040d20a4ba9767a03e87` — add engine routing regression tests.

Validation:
- Exact-head host workflow `52415170788` was queued at the last check for `ca06bc9e6c4f9cc08889040d20a4ba9767a03e87`; do not claim it passed until completed.
- Intermediate host workflows for the header and engine commits were running while the final test commit was pushed. The exact final-head run is the acceptance gate.
- Raspberry Pi packaging retry `52413914272`, attempt job `162134867542`, has moved past submodule checkout and was compiling the Pi 4 64-bit kernel at the last check. The 32-bit job is successful; Pi 3 64-bit, SD-card preparation and 64-bit artifact upload remain pending.

Next:
1. Verify host workflow `52415170788` for the exact final code/test head; inspect logs and correct any test or compile failures before continuing.
2. Recheck Pi retry `52413914272`; confirm Pi 3/4/5 64-bit builds, SD-card packaging and artifact upload. If packaging succeeds, record the complete platform result.
3. Add menu/UI and Yamaha System SysEx integration for the new runtime settings only after confirming the engine semantics and locating the existing system-setting/UI integration point. Do not put these values in the hardware INI.
4. Resume firmware trace of `F_A68F` periodic update/ramp and the `M776B/M7767` rounding state. Keep DX11 ACED2 direct AT EG Bias as a separate implementation track.


## TX81Z firmware update timing and YM2414 TL ramp-bit trace — 2026-12-29

Additional primary-source trace completed from `raybellis/TX81Z/hi.asm` and the pinned `nukeykt/YM2414-LLE/opz_lle.c` submodule revision `8f41d04858a008dae4ac09d99cdfae28d187b6ba`.

### Timer/update gating

- In the TX81Z Timer-2 counter-match interrupt handler `CMI` (hi.asm around source lines 2182–2193), firmware tests `M776B & 0x02`. If the EBS-update flag is set and `M7767` is nonzero, it decrements the countdown and skips both `F_ECFE` and `F_A68F` for that interrupt.
- When the countdown is zero, the interrupt calls `F_ECFE` and then `F_A68F`.
- The MIDI/poll path around source lines 10134–10145 checks the same EBS flag; when `M7767` is zero it sets the countdown to 3, optionally calls `F_ECFE` depending on `EF2D`, and calls `F_A68F` twice. This establishes a three-interrupt settling/cooldown window around the immediate event update. It is not evidence of a three-stage TL amplitude interpolation.
- `F_E963` sets bit 1 of `M776B` when at least one enabled operator has active EBS sensitivity. The bit is therefore an EBS-update-active flag, not a general controller-mode bit.

### RORA and YM2414 register bit 7

The final write in `F_A68F` (around source lines 5310–5321) sets the processor carry before `RORA`:
- If `M776B & 0x02` is set and `M7767 != 0`, carry is cleared.
- Otherwise carry is set.
- `RORA` moves that carry into bit 7 of the outgoing TL register byte. Its lower seven bits are the half-TL accumulator shifted right (floor division by two); the carry does not round the lower seven bits upward.

The pinned YM2414-LLE implementation confirms the interpretation: in `opz_lle.c` around lines 1775–1790, TL-register bit 7 selects the ramp accumulator path. With bit 7 set, the register uses the accumulated ramp value; with bit 7 clear, it loads the direct 7-bit target level. Therefore:
- During the EBS countdown window (`M7767 != 0`), firmware writes direct/immediate TL values (bit 7 clear).
- Once the countdown reaches zero, firmware writes with the TL ramp path enabled (bit 7 set).
- This is a hardware TL ramp-control bit, not a half-TL rounding flag.

### Consequence for MiniTX81z

The current `SetLevel` implementation still rounds the half-TL EBS contribution upward with `(delta + 1) >> 1` and writes only the low seven TL bits. The firmware trace now indicates the hardware-compatible conversion is floor division and that the TL register's bit 7 must be deliberately selected for direct versus ramped updates. Do not silently treat the current implementation as bit-exact.

Next implementation task:
1. Add explicit direct/ramped TL write support in the OPZ driver, preserving direct writes for initial note programming.
2. Model the three-tick event settling window separately from the steady-state periodic/ramped update. First determine the timer interrupt period from the TX81Z timer clock configuration and the actual Circle audio-time update cadence; do not invent a millisecond value.
3. Add driver register-byte tests for bit 7 and floor half-TL conversion, plus engine tests for note-on direct mode and live-controller transition to ramp mode.
4. Verify that the LLE's ramp path is being used with the correct interpretation of bit 7, then compare against real TX81Z captures if available.

### Current validation after controller-routing work

- Host tests for code/test commit `ca06bc9e6c4f9cc08889040d20a4ba9767a03e87`: **SUCCESS**, run [52415170788](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52415170788).
- Host tests for the continuation-documentation head `3e830bb2e5705fded5bc95d4b4bd70f951920c33`: **SUCCESS**, run [52415211253](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52415211253).
- PR-triggered Pi build for code/test commit `ca06bc9` and documentation head `3e830bb` were still running at last check; the separate packaging retry `52413914272` had reached the Pi 3 64-bit kernel build, with SD-card preparation and artifact upload pending.


## YM2414 TL ramp-bit implementation — 2026-12-29

The driver now distinguishes direct and ramped total-level register writes:

- `CTX81ZOPZDriver::SetLevel(..., bool ramp = false)` leaves bit 7 clear for initial/direct note programming and sets bit 7 for ramped writes.
- `ControllerChannel()` uses ramped writes when a live controller changes the active note's total level (CC#2, CC#4, CC#7, CC#11).
- EBS half-TL contributions now use floor division (`delta >> 1`), matching the TX81Z firmware's `RORA` low-seven-bit result. The carry-in is represented only by TL register bit 7; it is not a rounding increment.
- Driver tests assert direct versus ramped register bytes and the corrected half-TL midpoint. Engine tests assert that initial note-on writes have bit 7 clear and live controller writes set it.

Commits:
- `9a47ce708f6ba24aa321ad1ffff55858b56a0d9b` — expose YM2414 TL ramp mode in the driver API.
- `aed021779288267b4d3d7c0678250eab4c73aff2` — floor half-TL contribution and emit TL ramp bit.
- `9bb482a804e682a8191e0e10f0261a1caeeca991` — select ramp mode for live engine controller updates.
- `553c4fcc292458a2cb8e38ed35d433844b47abc9` — driver regression tests for ramp bit and floor conversion.
- `59ed38fcd5459352cb2966c495b665d18e44d5ec` — engine regression tests for direct note-on and ramped live updates.

Important limitation:
- This models the register bit correctly, but it does not yet reproduce the firmware's exact three Timer-2 interrupt settling window after note-on or its periodic update cadence. Live controller updates currently select the ramp path immediately. The exact Timer-2 period still needs a source-backed derivation; do not claim bit-exact timing.
- The controller-routing host test suite passed before this TL-ramp change (run `52415211253` on documentation head `3e830bb`). Host validation for the current TL-ramp code/test head `59ed38f` was queued at the last check (run `52415558369`); the PR-triggered build was also queued (run `52415565198`). Wait for exact-head results before claiming these changes pass.
- The earlier Pi retry `52413914272` has now completed successfully: 32-bit job, 64-bit job, and Combine Artifacts job all succeeded. It produced non-expired `MiniDexed_164_2026-12-29-ce7d341_32bit` and `MiniDexed_164_2026-12-29-ce7d341_64bit` artifacts. This run tested code head `f41bd02`, before the controller-routing and TL-ramp code changes. A fresh Pi build for the current production-code changes is still required; current PR build run `52415565198` is queued.

Next concrete action: verify host run `52415558369` for exact head `59ed38f`, then verify PR build `52415565198`. If host tests pass, check whether the PR build covers the current source code and update the Pi validation status accordingly. After CI, continue with Timer-2 period/cadence derivation and the three-tick settling model.


### Floor-conversion test correction — 2026-12-29

- First exact-head host run `52415565079` failed only in `OPZ register-driver tests`, at `tests/tx81zopzdriver_test.cpp:559`. The initial revised test used breath=64, which yields an even EBS half-TL value (32); floor and round-up both produce 16, so the expected value 34 was invalid and did not distinguish the algorithms.
- Corrected the test to use breath=50. With BC range 255, doubled breath 100, reduction 99, remaining range 156, sensitivity 255, and curve index 100, the firmware curve returns 43 half-TL units. Floor division gives 21, so base TL 19 becomes 40; round-up would incorrectly produce 41.
- Correction commit: `2bb666e91fa11ba493f0c7e1b0652af19e48baf9` (`Exercise odd half-TL value in floor conversion test`).
- Exact-head host run `52415740876` was queued at the last check. Recheck this run before claiming the ramp/floor tests pass. The failed run did not reach the engine tests because the driver-test script stopped first.


### Engine regression test adjustment for ramp-bit bytes — 2026-12-29

- The driver test passed on the latest run, but host workflow `52415769599` then failed in `tests/tx81zengine_test.cpp:780`. The new live-controller ramp bit made the full register byte `0xA0` (or `0xFF` at max TL), while the older global-routing assertions still compared the full byte to the 7-bit TL target.
- Corrected the two-part global-routing test to compare TL using `data & 0x7F` and separately assert bit 7 is set after live ramped updates. This keeps the test sensitive to both the TL target and the ramp-mode flag.
- Correction commit: `d4b2e7050cb7e9440550bcd5c1a4f62a2f7abe55`.
- Re-run host tests on the new head before treating the EBS/ramp/controller suite as accepted.


## TX81Z System Setup SysEx field map — 2026-12-29

The TX81Z service manual's System Setup Bulk Data Format (SYS, 27 data bytes after the 10-byte ASCII header) provides the authoritative field positions for the runtime settings:
- byte 0: master tune
- byte 1: basic receive channel
- byte 2: transmit channel
- byte 3: program-change switch
- byte 4: controller-change switch; 0=off, 1=normal, 2..17=G1..G16
- byte 5: pitch-bend switch; same 0/off, 1/normal, 2..17/G1..G16 encoding
- byte 6: note switch
- byte 7: SysEx enable
- byte 8: memory protect
- byte 9: combine
- byte 10: AT (aftertouch) enable, 0..1; this corresponds to firmware `SYS_AT` and the TX81Z A.Touch→BC behavior already traced.
- bytes 11..26: 16-character device ID.

The bulk dump header is `LM..8976S0`, with 10 header bytes plus 27 data bytes (37-byte payload; 45-byte complete message including framing). The service manual also defines System Parameter Change as Yamaha group 4/subgroup 0/parameter 123, and Effect Parameter Change as parameter 124; that single-byte parameter-change payload must not be confused with the 27-byte System Setup bulk record. Its exact field-selection/bit semantics still need firmware tracing.

This gives us a clean next integration boundary: persist/load System Setup in the TX81Z SYS data model and feed bytes 4 and 10 into the runtime controller-routing setters. Keep this model out of the hardware INI. Also implement byte 5 independently for pitch-bend routing; it is not covered by the current controller-change API.
Source: Yamaha TX81Z Service Manual, System Exclusive Data Format / System Setup Bulk Data Format (page 25 in the printed manual): https://mgregory22.me/tx81z/files/Yamaha_TX81Z_ServiceManual.pdf


## Typed TX81Z System Setup bulk SysEx codec — 2026-12-29

Implemented a typed `CTX81ZSysEx::TSystemSetup` and codec:
- `ParseSystemSetup()` validates the 45-byte bulk message, `LM..8976S0` identifier, 0x0025 payload size, checksum, 7-bit data, documented field ranges and the 16-byte printable device ID.
- `BuildSystemSetup()` serializes the 27 data bytes with the same header/checksum rules and rejects invalid field values.
- Struct fields preserve the manual's byte order: tune, basic receive channel, transmit channel, program-change switch, controller-change switch, pitch-bend switch, note switch, SysEx enable, memory protect, combine, aftertouch enable, and 16-byte device ID.
- Regression tests cover a complete round trip, G16 controller setting, A.Touch enable, omni receive, malformed controller switch, and bad message length.
- Files: `src/tx81zsysex.h`, `src/tx81zsysex.cpp`, `tests/tx81zsysex_test.cpp`.
- Commits: `2c9325029c9c349a1c85919d99b98491e5fa5d66` (API), `da88f7c7f5b50bc51d6fa999a1cccd87924a9c94` (codec), `ed6fccb55e6c47ee34063f890c647d2c9a944772` (round-trip tests).
- Exact-head host workflow `52416187976` was queued at the last check. Do not claim this codec passes until the run completes.
- Still open: connect parsed System Setup byte 4 and byte 10 to runtime engine settings; implement byte 5 pitch-bend routing independently; expose these settings in the TX81Z UI. The parameter-change form (group 4/subgroup 0/parameter 123) remains separate and its firmware semantics are not yet established.


### System Setup codec validation update — 2026-12-29

- Host workflow `52416182312` for code/test head `ed6fccb55e6c47ee34063f890c647d2c9a944772` completed **SUCCESS**. This includes the new System Setup parse/build round-trip tests, invalid-field rejection, the controller-routing suite, and the YM2414 ramp/floor tests.
- The later commits through `4a1d4b6c23a2351d9d3a11b34891bbbd0761f114` changed documentation only. Exact latest-head host workflow `52416286113` was queued at last check.
- Current production-code Pi build workflow `52416188091` was queued at last check. The earlier completed Pi artifact run `52413914272` remains the only completed 32/64-bit Pi matrix and predates these latest source changes.


## Current continuation checkpoint — 2026-12-29

This section supersedes earlier "queued" status notes above where a later result is now available.

- Branch: `research/three-reference-improvements`
- Latest branch head: `69fc95855d6a8d5cb89cbcdcfd401374c2a94ee8`
- PR #2: open, draft, not merged. Keep it that way unless explicitly authorized.
- Host tests:
  - Code/test head `ed6fccb55e6c47ee34063f890c647d2c9a944772`: SUCCESS, push run `52416182312` and PR run `52416187976`.
  - Documentation head `4a1d4b6c23a2351d9d3a11b34891bbbd0761f114`: SUCCESS, PR run `52416286113`.
  - Docs-only head `69fc95855d6a8d5cb89cbcdcfd401374c2a94ee8`: host run `52416396670` completed SUCCESS. The subsequent checkpoint commits changed documentation only.
- Pi:
  - Earlier run `52413914272`: SUCCESS for 32-bit, 64-bit and artifact combination, but it tested older source head `f41bd02).
  - Current-source PR build `52416396646`: still queued at last check; it is the required Pi validation for the latest production source. This is the required validation for the controller-routing, TL-ramp and System Setup codec source changes.
- Runtime controller settings are implemented and host-tested. YM2414 direct/ramp bit and floor half-TL behavior are implemented and host-tested. The typed 27-byte System Setup bulk SysEx parser/builder is implemented and host-tested.
- Still not integrated: parsed SYS byte 4/10 into engine settings, SYS byte 5 pitch-bend routing, UI menu, System Setup state persistence, and System Parameter Change (parameter 123) firmware semantics.
- Do not claim current-source Pi validation until `52416396646` (or a later run on the same/newer source head) completes successfully.


## System Setup runtime integration — 2026-12-29

The typed SYS bulk codec is now connected to the runtime:
- `CMiniDexed::checkSystemExclusive()` recognizes `LM..8976S0`, breaks any pending VCED/ACED sequence, and calls `CTX81ZEngine::ApplySystemSetup()`.
- `ApplySystemSetup()` maps SYS byte 4 Cont. Change and byte 5 Pitch Bend to independent routing modes: 0=off, 1=normal/per-part channel, 2..17=global channel G1..G16. SYS byte 10 controls A.Touch→BC.
- The three runtime settings are applied atomically under the engine lock; invalid switch values are rejected before changing state.
- `PitchBendChannel()` now honors its own off/normal/global switch, independent of Cont. Change.
- Engine tests cover G16 pitch bend, per-part pitch bend, off mode, invalid values, and applying all three runtime settings from a typed SYS structure.
- Source commits: `336f8a94b5847530d6750085b41f71c0841f39ac` (API), `3011352e3ed17058065a2af351a7800978f0bc51` (routing), `2a0bae1e609e749efb2f650d7d7dc098e6013fbf` (routing tests), `d788412eac460e52092fce9d9a7f39725ebcc19b` (application path), `a2b1a12743dc93a7f198f585ec53d83d1156879d` / `71144036fc6e2f26ca1dd8974d2031d17db162d7` / `0143a52e696357b0bdcad2fe564991eb1ae8c024` (typed application and integration), `386827fbc4e4895074d0c173da1c2eb4b1ec393a` (application tests), `3189de026ece1f835ec25374e568983870a0cc53` (atomic application).
- Firmware disassembly confirms `RX_AFTERTOUCH` first checks `SYS_AT`, then `SYS_COINF`; if either is zero, it returns. `RX_CC_BREATH` suppresses ordinary CC#2 while `SYS_AT` is set. Thus A.Touch→BC remains gated by Cont. Change reception as on the hardware.
- Yamaha's MIDI implementation chart separately notes that ordinary controllers are received only when Cont. Change is enabled, and pitch bend only when Pitch Bend switch is enabled. The owner-manual System Setup editor describes each switch's independent global-channel option.
- Not yet done: add persistent in-memory System Setup state/getters for UI display, map remaining SYS bytes (basic receive channel, master tune, program/note/SysEx switches) into application behavior, and add an end-to-end application-level SysEx test.
- Host and Pi workflows triggered by the latest source commits must be checked before treating this integration as validated.


## TX81Z System Setup UI controls — 2026-12-29

The application now retains the three runtime System Setup values per tone generator and exposes them to the existing encoder/menu UI:
- New `CMiniDexed::GetTX81ZSystemParameter()` / `SetTX81ZSystemParameter()` methods retain controller-change switch, pitch-bend switch, and A.Touch→BC.
- Defaults match the current engine defaults: Cont. Change=norm, Pitch Bend=norm, A.Touch→BC=off. A received `LM..8976S0` dump replaces these values with the hardware settings and refreshes the display.
- New per-TG menu path: `MIDI System` → `Cont. Change`, `Pitch Bend`, `A.Touch -> BC`. The first two cycle Off, Norm, G1..G16; the third toggles Off/On.
- Edits apply immediately to the runtime engine; they do not write hardware settings to `minidexed.ini` or alter voice/performance patch data.
- Source commits: `9e73eb2614895069f80499776c41f6a2b36bd23c` (state/API), `8e1c4c9aba058ecc5b246fcd11b808f3b0c41a9d` (state sync and setters), `8d6cb611d1e69bf42ce12520217c9af1a2a0dd0f` (menu declaration), `49a85ce1dc7f629d7d07479a97e8bf6c4fbf7cde` (menu implementation).
- Latest host run `52417651197` and PR host run `52417642200` were queued; the application/UI source changes need a successful Pi build before being considered validated.
- Current UI exposes the four switches that have been fully researched and wired: Cont. Change, Pitch Bend, A.Touch→BC, and Note Switch. Master Tune, Basic Receive Channel, Program Change, SysEx enable, Memory Protect, Combine, and device ID remain separate System Setup fields; do not display them as editable until their behavior is implemented and tested.


### Latest UI-source host validation — 2026-12-29

- Host workflow `52417651197` completed SUCCESS for source head `49a85ce1dc7f629d7d07479a97e8bf6c4fbf7cde`, covering the runtime System Setup integration and the new menu implementation.
- Later branch commits through `fc5231de88ab731ae02360bf32ac1a35329b9e95` are documentation-only.
- PR host workflow `52417642200` and current-source Pi build `52417642169` remained queued at the last check. Earlier Pi runs were still in progress/queued due to the long matrix backlog; do not treat Pi validation as complete.


## Controller-Off special-message correction — 2026-12-29

A deeper firmware trace refined the earlier "sustain remains" shorthand:
- `RX_CTL_CHANGE` explicitly bypasses the `SYS_COINF` off check for Sustain (CC64), All Notes Off (CC123), Mono On (CC126), and Poly On (CC127).
- Ordinary controllers are discarded when `SYS_COINF=0`; the jump table maps CC123/126/127 to dedicated handlers. All Sound Off (CC120) is not in the bypass list and remains discarded.
- Engine Off-mode filter now preserves CC64, CC123, CC126 and CC127, while CC120 and ordinary controls are rejected.
- Regression tests verify CC123 still releases notes, CC120 is suppressed, and CC126/127 are accepted in the TX81Z performance runtime.
- Source commits: `0f0b245e5952dee8e9b97aedba228944a3eb3d09` (engine) and `a6ae0a828331fae3de238fd390c350afee3c56df` (tests).
- The Mono/Poly messages are recognized but their firmware-side VCED_POLYMODE behavior is not yet modeled in the engine; this remains an explicit fidelity item.


## TX81Z Note Switch implementation — 2026-12-29

Implemented SYS byte 6 Note Switch:
- 0 = All notes, 1 = Odd notes, 2 = Even notes (confirmed by service-manual SYS field table).
- Engine applies the filter to both Note On and Note Off MIDI channel paths, so a note rejected at Note On cannot accidentally terminate a voice through a mismatched Note Off.
- Typed `ApplySystemSetup()` validates and applies the Note Switch with the other runtime switches under the same lock.
- Application state now retains the value per tone generator and applies it when a System Setup bulk dump is received.
- UI now exposes `MIDI System → Note Switch` with All/Odd/Even values.
- Regression tests cover odd-only and even-only acceptance, paired Note Off behavior, and invalid values.
- Source commits: `7be2ce3ae08f611ff247381c79a6174f4e9cee3b` (API/state), `f264c896f45071214a2cde363a60d96a6d0ddff4` (engine), `738dd8bb67bc9df98432e80242de188621c5b63a` (tests), `2527e1f3026a8e9ffb861dc5fe36c2c1ea33c157` and `2e9d1d0b98d54b520987a6e1b239a8eb1cd5d10c` (application state/integration), `cac97319bde88469c5d2e94f0b9b845fc714e926` (UI).
- Not yet validated by CI at the time of writing. The UI and application integration require the Pi build; host engine tests must also complete on this head.


## TX81Z System Exclusive enable — 2026-12-29

SYS byte 7 (`SYS_SYSAVL`) is now represented in per-tone-generator runtime state and exposed as `MIDI System → Exclusive` (On/Off). Received System Setup bulk dumps update the UI state. When Off, the application's SysEx receive callback rejects further SysEx messages; the UI can re-enable reception locally. The hardware firmware gates bulk-dump receive on `SYS_SYSAVL`; its parameter-change path is separate and does not use the same gate. Our generic parameter-change message codec/handler is not implemented yet, so the current application gate is intentionally conservative and must be narrowed to bulk messages when parameter-change support is added.
- Source commits: `cb0dda4b6f7790c5aa426ad5cd6751fcd0734a36` (state), `33e11a845c70f16f8741d514489eb2e54af959c0` (receive gate), `f7dbf6a5aa71682ef0d9c6eef22847448372ed59` (UI).
- CI is pending for this addition.


## End-of-session continuation checkpoint — 2026-12-29

- Branch: `research/three-reference-improvements`
- Latest branch head: `9975efce3f14627565a641b4fffde47a955a5e47`
- PR #2 remains open and draft; it has not been merged.
- Host validation:
  - The three-field System Setup runtime/UI source passed host CI at `49a85ce1dc7f629d7d07479a97e8bf6c4fbf7cde` (run `52417651197`) and PR host run `52417692878` passed on docs-only head `fc5231de88ab731ae02360bf32ac1a35329b9e95`.
  - Controller-Off firmware exceptions passed host CI at code head `9dc9fb0e4b5e32c96f015b3cc5d26d37a005592c` (run `52417946982`).
  - Note Switch, System Exclusive enable, and latest SYS codec test changes are newer and still require host validation. Latest PR host run `52418398258` and push run `52418395093` were queued at checkpoint.
- Pi validation:
  - Current-source PR Pi build `52418398284` was queued.
  - Earlier runs `52416515004` and `52416481468` completed their kernel matrix but artifact combination remained queued; neither is validation of current source.
  - Earlier fully successful Pi/artifact run `52413914272` is for much older source and must not be used as proof for the current branch.
- Implemented UI settings currently: Cont. Change, Pitch Bend, A.Touch→BC, Note Switch (All/Odd/Even), Exclusive On/Off.
- System Setup bulk parser/builder and runtime application remain integrated. SysEx receive gate currently rejects all messages when Exclusive is Off; once Parameter Change SysEx is implemented, narrow this gate to bulk data only so a parameter-change message can restore Exclusive.
- Backlog for next session:
  1. Implement System Parameter Change SysEx (group 4/subgroup 0, parameter 123), including validated parameter index/data and routing to System Setup fields. Parameter-change format is documented in the owner/service manual; parameter number 0..26 maps the SYS data table.
  2. Implement Program Change switch modes: 0=Off, 1=Com, 2=Ind. The current app has performance mode behavior but no TX81Z Single-mode transition for Com; do not approximate Com as Ind.
  3. Implement SYS basic receive channel and master tune semantics, preserving the existing per-part performance receive-channel model.
  4. Implement Note On/Off parity filter at all relevant external MIDI entry points; current engine channel entry points are covered, but audit other paths.
  5. Model Mono On/Poly On (CC126/127) firmware effect on `VCED_POLYMODE`; currently accepted as special messages but not emulated.
  6. Implement the remaining SYS fields (Memory Protect, Combine, transmit channel, and device ID) only after their engine/application semantics are traced.
  7. Re-run host and full Pi/artifact workflows on current head; do not merge PR #2.


## System Parameter Change SysEx codec — 2026-12-29

Implemented the low-level TX81Z System Parameter Change message codec:
- Format: `F0 43 1n 20 7B k d F7` (no checksum). Group 4/subgroup 0, parameter selector 123; `k` selects one of the 27 SYS bytes (0..26), and `d` is its 7-bit value.
- Added `TSystemParameterChange`, `ParseSystemParameterChange()`, and `BuildSystemParameterChange()` to `CTX81ZSysEx`.
- Parser validates exact 8-byte length, Yamaha manufacturer ID, receive-channel status nibble, group/subgroup, selector 123, parameter range, 7-bit data, and EOX. Builder validates channel, parameter, data, and capacity.
- Tests cover all 16 channels × all 27 SYS parameter indices, round-trip values, invalid parameter/data, malformed group, and insufficient output capacity.
- Source commits: `9ceb5393c72b0020d7c241e78a37503f5a8ef7e8` (API), `c7b155662569f2c569631fc31622d8f17c752f20` (codec), `9d5fcade85194cda6f0f16f19c0c1bafb9d25b15` (tests).
- Reference: TX81Z Owner's Manual, System Exclusive Data Format, page 67: https://www.stanleyhallstudios.co.uk/manuals/docs/yamaha/tx_81z_manual.pdf#page=67
- This is deliberately only the codec layer. It does not yet apply incoming SYS parameter changes to the application or engine. The next integration must update the correct runtime field and UI, preserve the current bulk receive-gate distinction, and test that SYS byte 7 can re-enable bulk reception through a parameter-change message while bulk SysEx is disabled.
- CI for this new source head must complete before considering the codec validated. The full Pi kernel and artifact workflow remains a separate gate.


## System Parameter Change application routing — 2026-12-29

Integrated the new short System Parameter Change codec into `CMiniDexed::checkSystemExclusive`:
- System Parameter Change is parsed before the bulk SysEx enable gate, so the short parameter message remains available while bulk SysEx is disabled.
- Currently implemented SYS indices: 4 (Controller Change Switch), 5 (Pitch Bend Switch), 6 (Note Switch), 7 (Exclusive/bulk SysEx enable), and 10 (Aftertouch Enable / A.Touch→BC).
- These route through the existing runtime System Setup setter, updating the engine and UI without touching hardware INI or voice/performance patch data.
- Unsupported SYS indices are rejected explicitly; they are not silently accepted or stored.
- Any System Parameter Change breaks an in-progress consecutive DX11 ACED2→ACED→VCED receive sequence.
- Commit: `05e0cfb696ff37dd98e4e39411906f3924244b25`.
- Host CI must pass for this integration before validation. Remaining SYS indices (Master Tune, Basic Receive Channel, Transmit Channel, Program Change Switch, Memory Protect, Combine, Device ID) need separate semantic work and tests.


## Resume checkpoint — System Parameter Change CI and receive-channel audit (2026-12-29)

### Verified validation
- Latest application-integration host run [52419732282](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52419732282), source commit `05e0cfb696ff37dd98e4e39411906f3924244b25`: **SUCCESS**. The host-tests job completed every test group, including SysEx parser, voice/edit-buffer, extended voice, performance, OPZ register driver, engine, and LLE wrapper.
- PR host run [52419738203](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52419738203): **SUCCESS**.
- Current-source PR Pi matrix [52419738139](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52419738139): **SUCCESS**. 32-bit builds passed for Pi 1 and Pi 2; 64-bit builds passed for Pi 3, Pi 4 and Pi 5; artifact combination completed and the combined ZIP was created. Release upload was skipped because this is not a main-branch release.
- The older Pi matrix [52418398284](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52418398284) also eventually completed successfully, including artifact combination, but it predates the System Parameter Change application integration and is not the current-source validation.
- Documentation-only commit `03898e9a462692d7b8cb28c8519df5f65b05f8de` has host run [52419757909](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52419757909): **SUCCESS**.
- No test failures remain from these runs. Do not confuse cross-build success with audio equivalence or runtime hardware validation.

### New receive-channel finding — do not implement a guessed filter
- Yamaha TX81Z Owner's Manual, System Exclusive Data Format, printed p.67, defines byte `1n` in System Parameter Change as the **Basic Receive Channel**. The service manual repeats this definition. The message format is `F0 43 1n 20 7B k d F7`. See https://www.stanleyhallstudios.co.uk/manuals/docs/yamaha/tx_81z_manual.pdf#page=68 and https://mgregory22.me/tx81z/files/Yamaha_TX81Z_ServiceManual.pdf#page=16.
- The current parser correctly retains the nibble in `TSystemParameterChange::Channel`, but `CMiniDexed::checkSystemExclusive()` currently does not use it. It applies a recognized SYS parameter to the tone generator passed by the MIDI callback.
- Do not compare this nibble blindly with `m_nMIDIChannel[t]`: that field is MiniDexed's per-TG MIDI input routing and is not yet demonstrated to be the TX81Z Basic Receive Channel setting. SYS byte 1 (Basic Receive Channel) is not yet implemented in the runtime model. The firmware source exposes separate `SYS_MIDBCH` and `SYS_MIDTCH` fields, reinforcing that receive and transmit channels are separate system settings.
- Next investigation must establish the exact interaction between System Parameter Change's `1n`, SYS byte 1, performance-mode per-part receive channels, and MiniDexed's per-TG callback dispatch. Add tests only after this behavior is established. Do not silently ignore or misroute the channel nibble.

### Immediate next development steps
1. Trace the MiniDexed SysEx callback path to determine how a SysEx message is assigned to a tone generator and whether multiple TGs can receive the same message.
2. Establish TX81Z Basic Receive Channel semantics in Single and Performance modes from the owner/service manuals and firmware. Keep it separate from MiniDexed's physical MIDI input filter unless evidence proves equivalence.
3. Implement the channel match / Basic Receive Channel state only after the routing model is clear; add tests for matching, nonmatching, Omni and disabled receive states, including parameter-change access while bulk Exclusive is Off.
4. Add focused application-level tests for SYS byte 7 re-enable while bulk SysEx is disabled, supported parameter indices, unsupported indices, and the distinction between short System Parameter Change and bulk messages. The current host suite validates the codec and broad engine/application compilation, but does not yet directly exercise the complete `CMiniDexed::checkSystemExclusive()` gate.
5. Continue remaining SYS fields only when their semantics are established: Master Tune, Basic Receive Channel, Transmit Channel, Program Change Switch (Off/Com/Ind), Memory Protect, Combine, and Device ID. Do not approximate Program Change Com as Ind.
6. Preserve PR #2 as open/draft targeting `DX11`; do not merge or retarget without explicit approval.

### Files changed in this checkpoint
- `docs/DEVELOPMENT-CONTINUATION.md`: CI results, exact SHAs, and new Basic Receive Channel blocker/backlog.
- `docs/THREE-ENGINE-REFERENCE-AUDIT.md`: evidence and unresolved channel-routing semantics.
- No source or test code changed in this checkpoint.


## Resume checkpoint — Basic Receive Channel routing and MIDI System UI correction (2026-12-29)

### Source findings
- Yamaha TX81Z firmware's `SYSEX_CHK_CHAN` validates the low nibble of incoming Yamaha SysEx against `SYS_MIDBCH`; value 16 is Omni. The check is common to the 0n bulk-data and 1n parameter-change message families. Firmware RAM symbols identify `SYS_MIDBCH` as Basic Receive Channel, distinct from `SYS_MIDTCH` (Transmit Channel).
- Yamaha Owner's Manual defines the `1n` nibble in System Parameter Change as Basic Receive Channel; its MIDI System Setup page defines Basic Receive Channel as the channel for System Exclusive data (and Single-mode reception), with Omni accepting all channels. References: https://www.stanleyhallstudios.co.uk/manuals/docs/yamaha/tx_81z_manual.pdf#page=68 and https://www.audioschematics.dk/wp-content/uploads/media/manuals/instruments/tx_81z_manual.pdf#page=26.
- The current MiniDexed SysEx dispatch previously bypassed channel filtering for every TX81Z TG (`|| IsTX81Z(nTG)`), sending all Yamaha SysEx messages to all TX81Z engines. This did not reproduce the firmware's Basic Receive Channel check.

### Implementation committed on this branch
- Added `CTX81ZSysEx::MatchesBasicReceiveChannel()`: channels 0..15 match exactly; Basic Receive Channel 16 is Omni; invalid values/channels do not match.
- Added per-TG runtime Basic Receive Channel state in `CMiniDexed`, defaulting to channel 1 (raw value 0). This remains synthesizer system state, not hardware INI.
- SYS bulk byte 1 is now retained and editable through MIDI System → Basic Rcv Ch (displayed as channels 1..16 or Omni).
- System Parameter Change SYS index 1 now updates the runtime Basic Receive Channel. The incoming message must match the currently configured channel before it can change the setting, as on the hardware.
- TX81Z SysEx dispatch now routes only to TGs whose Basic Receive Channel matches the SysEx channel nibble (or is Omni). Non-TX81Z engines retain their existing MiniDexed channel-map routing.
- `CMiniDexed::checkSystemExclusive()` repeats the channel check defensively before accepting parameter-change or bulk messages. This keeps the channel gate in place even if the handler is called outside the normal MIDI dispatch path.
- Added a short-message length guard before `MIDIMessageHandler()` reads the SysEx channel byte.
- Fixed the MIDI System UI handler guard from `parameter >= 3` to `parameter >= 6`; the previous guard made Note Switch and Exclusive visible but inert. The handler now supports all six entries.
- Added exhaustive helper tests for all 17 Basic Receive Channel values × all 16 MIDI channels, plus invalid inputs.
- Performance-part MIDI note routing remains governed by each part's Receive Channel. Basic Receive Channel is currently the SysEx gate; this change does not add a separate TX81Z Single-mode note/program-change mode.

### Commits and validation state
- Code commits: `4f4f0d777ff5009b1e34a01389f9301e6f497e25` (matcher API), `bb683e4f281193797d01d2f1d34c749a76349d88` (matcher implementation), `dc899f67c30a85166d6c4b87f9110b961ed2ec70` (matcher tests), `919da3f2baf5477ce7967b2d1d7c89a4b670b989` (application API/state), `c94a23a93921b790ed5ff4a76258f0beeb8834d5` (runtime and receive-gate integration), `74bf2ff8779ba231b3747fbc825b8ee2a3972cf1` (SysEx dispatch), `b0acf18ace29d53649975416605e3d16079f0ac6` (UI and Basic Rcv Ch item), `501d21b4a3e87cab618475c8e94e11cf8c601687` (safe display formatting), `f2f4b4d13626f685c6207aec999384ae9b3ffac9` (truncated SysEx guard).
- Host workflow [52423302381](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423302381) for the latest code head `f2f4b4d`: **SUCCESS**. All eight host test groups completed, including the new Basic Receive Channel matcher tests.
- Pi build workflow [52423302380](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423302380) for the same head: **in progress** at latest check. The 64-bit job is still retrieving submodules; the 32-bit job is queued.
- Earlier host workflow [52423244613](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423244613), triggered before the final display and short-message-guard commits, was **in progress**. Do not use it as exact-head validation.
- No pass claim for the new Basic Receive Channel implementation or UI correction until exact-head host CI and Pi CI complete.

### Next action
1. Check exact-head host run `52423302381` and Pi run `52423302380`. If either fails, inspect the failed job logs and correct only evidence-backed issues.
2. Add direct application-level tests for `checkSystemExclusive()` / per-TG dispatch if a testable seam can be introduced without pulling Circle hardware dependencies into host tests. The helper tests do not yet prove the full callback route.
3. Verify the initial Basic Receive Channel default against the TX81Z factory/reset state; channel 1 is currently used as the project default, while Omni is explicit.
4. Continue the remaining SYS fields only after this receive-channel gate is validated.
5. Keep PR #2 open/draft and targeted at `DX11`; do not merge or retarget.


## Resume checkpoint — Basic Receive Channel validation complete (2026-12-29)

- Exact source head: `f2f4b4d13626f685c6207aec999384ae9b3ffac9`.
- Host tests: [52423302381](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423302381) **SUCCESS**.
- Raspberry Pi matrix: [52423302380](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423302380) **SUCCESS**. Both 32-bit and 64-bit kernel build jobs passed and artifact combination completed successfully.
- This validates compilation and host regression coverage for Basic Receive Channel matching, per-TG SysEx dispatch, runtime SYS byte 1, and the MIDI System UI guard correction. It does not establish audio equivalence or physical MIDI/audio behavior on the user's Pi and TX81Z.
- Next priority: trace and implement the remaining System Setup fields one at a time, beginning with Transmit Channel and Program Change Switch only after confirming firmware behavior. Preserve the distinction between Basic Receive Channel, performance-part receive channels, and MiniDexed's hardware MIDI input mapping. Add focused application-level tests around the SysEx dispatch seam if possible.
- Do not change hardware INI semantics; do not merge or retarget PR #2. PR #2 remains open/draft against `DX11`.


## Resume checkpoint — Yamaha Program Change semantics and Transmit Channel trace (2026-12-29)

### CI checkpoint before this research
- Exact source head: `f508f2235888fdc435ae8485ea0578535d50e649`.
- Host tests: workflow [52424729989](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52424729989) **SUCCESS**.
- Raspberry Pi build: workflow [52424730024](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52424730024) **SUCCESS**. 32-bit Pi 1/2 and 64-bit Pi 3/4/5 builds passed; artifact combination passed. Release upload was correctly skipped because this is not the main branch.
- This confirms host test and cross-build status only; no physical Pi/TX81Z audio or MIDI test has been performed.

### Firmware findings
- Reference source: `raybellis/TX81Z` pinned at `0e79f4c32c78cc1a2602a201be62350299cad5ad`; see `docs/THREE-ENGINE-REFERENCE-AUDIT.md` for exact symbols and source details.
- SYS byte 3 maps to Program Change Switch: 0 Off, 1 Common, 2 Individual. Owner's Manual pp.25–26 describes the semantics: Common looks up a voice or performance in the common Program Change Table; Individual changes selected performance instruments separately, and performance-number entries are ignored when already in Performance mode.
- Firmware confirms Common checks Basic Receive Channel/Omni and follows the common table-selection path. Individual branches before that receive-channel comparison in the Performance-mode path, uses the active part/assignment mask, and applies table-selected voice numbers to selected parts. In Single mode Individual returns to the common path. Do not treat Common and Individual as identical handlers or filter Individual through the same Basic Receive Channel gate.
- `F_D052` updates a selected part's voice field in the performance edit buffer and reloads that part's voice. Selection/refresh helpers `F_8A08`, `F_8A64`, `F_8A81`, `F_C95A`, and `F_C972` remain firmware-specific; avoid transplanting them without understanding their mode/UI side effects.
- SYS byte 2 Transmit Channel (`SYS_MIDTCH`) is used by outgoing Program Change and Control Change status bytes and by Yamaha SysEx channel/header bytes for voice/performance/system bulk transmit routines. It is separate from Basic Receive Channel and from MiniDexed's physical MIDI input routing.
- Outgoing Program Change is suppressed when SYS Program Change Switch is Off, Exclusive is enabled, or the firmware receive/edit guard is active. Outgoing Control Change follows its own Cont. Change switch behavior and special-message exceptions.

### Next implementation actions
1. Search all MiniTX81z outbound MIDI and SysEx serialization sites. Centralize the TX81Z per-TG Transmit Channel lookup so all status bytes and Yamaha channel/header bytes use it.
2. Add host tests for channel indices 0..15 on Program Change, Control Change, and representative voice/performance/System Setup SysEx headers.
3. Add runtime SYS byte 2 state, System Setup bulk-load support, System Parameter Change index 2 support, and a MIDI System UI item (display channels 1..16). Do not write this setting to hardware INI, voice data, or performance data.
4. Add SYS byte 3 Off/Common/Individual only after the existing MiniTX81z Single/Performance mode model is mapped well enough to reproduce the documented transitions. Do not invent a Single-mode emulator as a side effect of this feature.
5. Re-run host tests and the complete Pi matrix on the exact resulting head; record exact run IDs. Keep PR #2 open/draft and targeted at DX11; do not merge or retarget.


## Resume checkpoint — TX81Z Transmit Channel implementation validated (2026-12-29)

### Exact-head validation
- Branch: `research/three-reference-improvements`.
- Exact source head: `bd97e145fc1f65792332a84a09867347023ae93d`.
- Host tests: workflow [52426477475](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52426477475) **SUCCESS** on this exact head.
- Raspberry Pi build: workflow [52426483658](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52426483658) **SUCCESS** on this exact head. Both 32-bit kernels (Pi 1/2) and 64-bit kernels (Pi 3/4/5) passed; artifact-combination job completed. Non-expired 32-bit and 64-bit artifacts were produced.
- This is compile and host-test validation only. It does not establish physical MIDI behavior, audio equivalence, or successful operation on the user's Pi/TX81Z hardware.

### Implemented
- Added per-tone-generator `m_TX81ZTransmitChannel`, default raw value 0 (MIDI channel 1).
- Runtime system parameter index 6 represents Transmit Channel; accepted values are 0..15. SYS bulk byte 2 loads it from System Setup, and System Parameter Change SYS index 2 updates it.
- Added MIDI System → Transmit Ch UI control, displaying channels 1..16. The setting remains runtime synth system state; it is not written to hardware INI, voice data, or performance data.
- The existing TX81Z voice-edit SysEx export path (`getSysExVoiceDump`) now uses this Transmit Channel rather than MiniDexed's incoming per-TG MIDI channel map.
- Added builder coverage for all 16 channel nibbles in VCED messages. Existing System Setup codec tests also verify that the Transmit Channel field survives a SYS bulk encode/decode round trip; System Parameter Change codec tests cover all 27 SYS parameter indices and all 16 channel nibbles.

### Scope boundary / remaining work
- Do not describe this as complete Transmit Channel support across every outbound Yamaha message. The implementation currently changes the application-level voice-edit SysEx export path and stores/edits the system setting. No application-level outgoing TX81Z Program Change or Control Change transmit path has yet been integrated with this state.
- The codec's ability to build other bulk messages with an explicit channel argument is not itself proof that the application emits those messages using the configured Transmit Channel.
- SYS byte 3 Program Change Switch (Off/Common/Individual) remains unimplemented. Firmware/manual research is recorded in the audit document. The existing app's Program Change dispatch and performance model do not yet reproduce the Common Program Change Table and Individual part-assignment behavior; do not map the three modes onto the current per-part handler as a shortcut.
- Next: map all application-originated outbound MIDI/SysEx calls and distinguish user-originated MIDI forwarding from Yamaha-generated TX81Z messages. Add a small per-TG TX channel accessor at the appropriate TX81Z serialization boundary, with tests for each real emission path. Then add runtime/application-level tests for SYS bulk loading and System Parameter Change index 2 (not just codec round trips). Continue the Program Change Switch work only after modelling Single/Performance mode and assignment-mask semantics.
- PR #2 remains open and draft against `DX11`; do not merge or retarget without explicit instruction.


## Overnight resume checkpoint — Program Change Table S1 codec (2026-12-29)

### Exact repository state
- Branch: `research/three-reference-improvements`.
- Code HEAD: `28031198359dec16fa99ba8c460673b35606810b` (`test: cover TX81Z Program Change Table SysEx codec`).
- Host test workflow [52427599887](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52427599887): **SUCCESS** on this exact HEAD.
- Raspberry Pi build workflow [52427599899](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52427599899): **IN PROGRESS** at checkpoint. The 32-bit Pi 1/2 job completed successfully and uploaded artifacts. In the 64-bit job, Pi 5 and Pi 4 builds completed successfully; Pi 3 build was still in progress, and SD-card preparation / 64-bit artifact upload had not yet run. Recheck the workflow before treating the matrix as passed.
- PR [#2](https://github.com/BobanSpasic/MiniTX81z/pull/2) remains **open and draft**, targeting `DX11`; do not merge, close, or retarget without explicit approval.

### Implemented in this code checkpoint
- Added `ProgramChangeTableSize = 128` and typed `ParseProgramChangeTable()` / `BuildProgramChangeTable()` codec helpers in `src/tx81zsysex.h/.cpp`.
- Implemented TX81Z S1 universal-edit bulk format using identifier `LM  8976S1`, subtype `0x7E`, size bytes `0x02 0x0A`, and 128 entries packed as two 7-bit bytes: high-bit flag (0/1) followed by low seven bits; decode as `(first << 7) | second`.
- Added codec tests for all 128 entries, values across the 0x7f/0x80 and voice/performance boundaries (including 0x9f, 0xa0 and 0xb7), patterned round-trip data, malformed high-bit markers, checksum failure and truncation.
- This is **codec-only groundwork**. The S1 table is not yet stored in per-TG runtime state, dispatched from incoming SysEx, or used by Program Change handling. Program Change Switch SYS byte 3 is not implemented.

### Firmware research captured for next session
- Reference: `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, principally `hi.asm` and `inc/ram.asm`.
- `PROG_CHANGES` is a 128-byte table initialized to identity 0..127. S1 transports each 8-bit table entry as the high-bit flag then low-seven-bit value.
- Valid table values: 0..0x9f select voice targets; 0xa0..0xb7 select performance numbers 0..23. Values >=0xb8 are sanitized to zero by firmware initialization.
- Program Change Switch SYS byte 3: Off=0, Common=1, Individual=2. Common checks Basic Receive Channel/Omni and uses the table; Individual uses the active performance part-assignment mask and applies voice targets to selected parts. In Performance mode, performance-number targets are ignored in Individual mode. Single-mode transitions still need to be mapped against the current app model before runtime implementation.
- The current app's per-part iteration by `MaxNotes > 0` and Receive Channel/Omni matches the normal channel-to-part mask construction. The firmware's special `PFM_EDIT_ASSIGN` case (stop after first eligible part) still needs investigation; do not claim full mask equivalence.
- Firmware's Individual path uses `F_D052` to update a part's voice-number field, mark the performance edited, and reload that voice. Avoid transplanting mode/UI helpers (`F_8A08`, `F_8A64`, `F_8A81`, `F_C95A`, `F_C972`) without isolating their side effects.

### Next actions on resume
1. Poll Pi workflow `52427599899` until complete; confirm Pi 3, 64-bit artifact preparation/upload and final workflow conclusion. Inspect logs if any step fails.
2. Then update the documentation checkpoint if the final CI result changes the status, and verify the new docs commit / CI as appropriate.
3. Add per-TG 128-entry Program Change Table runtime storage with identity default 0..127; test isolation/defaults and S1 SysEx load path. Honor the existing Exclusive/bulk receive gate and pending ACED/VCED sequence-reset rules.
4. Trace `PFM_EDIT_ASSIGN`, table indexing/bank semantics, and Single/Performance mode transitions before implementing SYS byte 3 Off/Common/Individual. Do not approximate Common with the current per-part handler.
5. Continue auditing all outbound TX81Z MIDI/SysEx paths: the current Transmit Channel implementation covers the existing voice-edit SysEx export path only, not every generated message.

### Boundaries
- Keep synth/system/voice/performance parameters out of hardware INI; INI remains hardware/runtime configuration only.
- Preserve the DX21-compatible VCED base, TX81Z ACED extensions and DX11 ACED2 layer. V50 ACED3 and signed KVS/KLS remain outside the TX81Z/DX11 profile.
- No physical Raspberry Pi / TX81Z audio or MIDI test has been performed. CI is software/compile validation only.


## Runtime S1 Program Change Table receive integration — 2026-12-29

### Exact code checkpoint
- Code HEAD: `3516684e324fcb2ea05b9015fbd492ef0ca6143f`.
- Host tests, push run [52474874643](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52474874643): **SUCCESS**.
- Host tests, PR run [52474881823](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52474881823): **SUCCESS**.
- Raspberry Pi matrix [52474881787](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52474881787): at documentation time Pi 2 (32-bit) and Pi 3/4/5 (64-bit) builds succeeded; Pi 1 (32-bit) was still in progress. The 64-bit SD-card preparation and upload succeeded. Do not claim the complete matrix/artifact combination until the run concludes.
- PR #2 remains open and draft, targets `DX11`; do not merge, close or retarget without explicit approval.

### Implemented
- Added `CTX81ZSysEx::TProgramChangeTable`, an independent runtime table object with 128 entries, identity initialization (0..127), explicit reset, bounded lookup and validated load.
- `Load()` parses the entire S1 message into a temporary 128-byte array and commits only after `ParseProgramChangeTable()` succeeds. Invalid header/length/data/checksum leaves the active table unchanged.
- Added one `TProgramChangeTable` instance per tone generator in `CMiniDexed`.
- Integrated S1 receive dispatch into `checkSystemExclusive()` after the bulk Exclusive gate and before voice/performance bank parsing. A successfully received S1 message breaks any pending ACED2/ACED/VCED sequence. Existing TX81Z SysEx channel filtering remains in force.
- Host tests cover identity defaults, all 128 loaded entries, reset, out-of-range lookup, null output pointer, successful load and preservation after invalid load.
- This does **not** yet make incoming Program Change messages use the table. Program Change Switch Off/Common/Individual behavior, SYS byte 3 runtime/UI handling and full mode transitions remain unimplemented.

### Refined firmware trace
Reference remains `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm` and `inc/ram.asm`.
- `RX_PGM_CHANGE` first checks `SYS_PCINF`: 0 ignores Program Change; 1 uses Common; 2 uses Individual.
- Common path checks the incoming channel against `SYS_MIDBCH` (or Omni), then indexes `PROG_CHANGES`. In Single mode a mapped target >=0xA0 selects a performance; a target below 0xA0 enters the voice/single selection path. In Performance mode, >=0xA0 selects a performance and below 0xA0 enters the voice path.
- Individual mode falls back to Common when the synth is in Single mode. In Performance mode, targets >=0xA0 are ignored; targets below 0xA0 are applied to each part selected by `M00DA` (the current MIDI channel's mask).
- `F_995A` builds `M7F89` channel masks from performance parts with nonzero MaxNotes and Receive Channel match/Omni; `M00DA` is loaded from the mask for the incoming channel. The `PFM_EDIT_ASSIGN` flag exits the part scan early; its exact interaction with live MIDI assignment remains a special case to preserve or prove irrelevant.
- Important unresolved field detail: `F_D052` writes the mapped target to performance part byte offset +2 (commented as voice LSB), marks `PFM_EDITED`, then reloads the part voice. It does not directly write offset +1 (VoiceNumberMSB). Do not assume this maps identically to MiniTX81z's current combined `VoiceNumberMSB * 128 + VoiceNumber` representation. Trace `GET_VOICE_PTR_A`, the performance edit-buffer packing and voice-bank indexing before implementing Individual targets, especially values 128..159.
- Valid S1 targets remain 0..0x9f for voices and 0xa0..0xb7 for performances 0..23; firmware sanitizes >=0xb8 to zero during table initialization.

### Next steps
1. Finish/poll Pi workflow 52474881787; verify Pi 1, artifact upload and final combined artifact job.
2. Add per-TG Program Change Switch state from SYS byte 3, System Setup and System Parameter Change index 3. Confirm firmware reset/default semantics rather than guessing a default. UI changes should reflect 0=Off, 1=Common, 2=Individual.
3. Trace `GET_VOICE_PTR_A`, `F_8A08`, `F_8A64`, `F_8A81`, `F_D052` and packed PCED/PMEM voice-number fields to settle bank and target mapping. Avoid approximating Single/Performance mode changes.
4. Implement Common and Individual handling only after the current application has an accurate Single/Performance state model and the per-part assignment mask is proven. Preserve the `PFM_EDIT_ASSIGN` edge case.
5. Keep all synth/system parameters out of hardware INI; keep the layered VCED/ACED/ACED2 model and V50-only ACED3/KVS/KLS boundaries intact.
6. No physical Raspberry Pi/TX81Z MIDI/audio test has been performed; CI is compile/host-test validation only.


## Program Change Switch state/UI integration — 2026-12-29

### Validation of prior S1 receive checkpoint
- Raspberry Pi build [52474881787](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52474881787) completed **SUCCESS** on code HEAD `3516684e324fcb2ea05b9015fbd492ef0ca6143f`.
- Confirmed Pi 1/2 32-bit, Pi 3/4/5 64-bit, SD-card preparation, both artifact uploads and combined ZIP all succeeded.

### Current code checkpoint
- Current code HEAD: `399ba3f228eab22b077a1241ce05e1e8ef1590a6`.
- Host tests passed on push run 52475546355 and PR run 52475553791.
- Pi build run 52475553759 was in progress at the latest check, with both jobs still retrieving pinned submodules; no compile result yet for this code head.
- PR #2 remains open and draft against `DX11`; do not merge, close or retarget without explicit approval.

### Implemented in this increment
- Added per-TG `m_TX81ZProgramChangeSwitch` state.
- Firmware initialization trace `F_96C4` in `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad` explicitly sets `SYS_PCINF=1`; runtime default is therefore Common, not a guess.
- System Setup dumps copy SYS byte 3 into runtime state.
- Yamaha System Parameter Change index 3 now maps to the Program Change Switch state and validates values 0..2, even when bulk SysEx reception is disabled.
- MIDI System menu now exposes `Prog Change` with Off / Com / Ind choices.
- This is state, SysEx and UI support only. The actual incoming Program Change path still does not consult this switch or use the loaded S1 table. Do not claim Off/Common/Individual behavior is implemented yet.

### Next actions
1. Poll Pi build 52475553759; validate all Pi 1/2/3/4/5 targets and combined artifact.
2. Trace the application MIDI Program Change dispatch in `src/mididevice.cpp` and replace the current MiniDexed-wide config/performance-channel gate for native TX81Z only when the correct firmware behavior can be represented without breaking non-TX81Z tone generators.
3. Before wiring Common/Individual, resolve `F_D052` / `GET_VOICE_PTR_A` and voice target mapping 0..159 against the app's current part voice fields. Preserve Single/Performance transitions and the `PFM_EDIT_ASSIGN` edge case.
4. Keep S1 table storage per TG; the table is now loaded but not yet consumed by Program Change.
5. Hardware INI remains hardware/configuration only. No physical Pi/TX81Z audio or MIDI validation has been performed.


## Program Change target index mapping refinement — 2026-12-29

Pinned firmware: `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.
- `GET_PVOICE_PTR_B` maps a flat voice target: 0..31 -> 32 user voices; 32..159 -> 128 ROM presets (target minus 32); >=160 -> INIT voice. The S1 table's voice range 0..0x9f therefore spans exactly 160 voices.
- This aligns with MiniTX81z's five 32-voice banks (5 × 32 = 160). The engine's combined part voice index `VoiceNumberMSB * 128 + VoiceNumber` can represent 0..159; the UI bank/program representation is `bank = target / 32`, `program = target % 32`.
- `GET_VOICE_PTR_A` is not a program-number lookup: it multiplies the part/instrument index by 110 and points into the VCED edit buffer. The actual compact voice lookup for Program Change is `GET_PVOICE_PTR_B`.
- `F_D052` stores the raw target in PCED part offset +2 and then `F_D06A` calls `GET_PVOICE_PTR_B` with that target to reload the voice. The app's current `ProgramChangeChannel(channel, program, bankOffset)` is not equivalent: it adds a per-part CC bank state and takes only a 0..31 program. A dedicated absolute-target path is needed for TX81Z Individual mode.
- Remaining wire-format question: `SEND_SYSEX_PCED` iterates the edit buffer and masks each byte with `0x7f`; `F_D052` writes the full 0..159 target to offset +2 without directly changing offset +1. Determine how the firmware's internal byte+2 value is represented in PCED/PMEM dumps for targets 128..159 before changing the application's current two-field representation. Do not discard or silently normalize this distinction.


## OPZ pitch and output-routing regression checkpoint — 2026-12-29

### Exact code checkpoint
- Code commit: `f7aad625b27bca66e01f47e475d32a25aeeedc03` — `test: assert OPZ output assignment routing bits`.
- Its parent code/test checkpoint `f2d57577b2e31dbeabbea64a49ad6e1e0646cd6b` added fixed-frequency pitch-bend invariance coverage.
- Host PR workflow [52476544960](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52476544960): **SUCCESS** on exact code HEAD `f7aad625...`.
- Host push workflow [52476538553](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52476538553): still in progress at this checkpoint.
- Pi Build PR workflow [52476544968](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52476544968): still in progress. Per user instruction, Pi builds are not a gate for continued host-side development; do not wait for them.
- PR #2 remains open and draft against `DX11`; do not merge, close or retarget without explicit approval.

### Test coverage added
- Fixed-frequency OP1 remains in FIX mode while channel key-code/fraction registers are changed by pitch bend.
- Pitch-bend cases include -8192, -4096, 0, +4096 and +8191 with the maximum documented 12-semitone bend range.
- The operator's fixed coarse/range, fine and FIX-enable register values must remain unchanged across those pitch bends.
- The exhaustive 0..95 semitone sweep now also checks both parts of the four-way Output Assign encoding: the channel register's bit 7 and bit 0 of the 0x30+channel register. Existing assertions retain the six-bit fractional pitch field in bits 7..2.
- No synthesis implementation or note-offset formula was changed in this increment.

### Reference findings recorded in `docs/THREE-ENGINE-REFERENCE-AUDIT.md`
- Yamaha's PCED documentation defines Output Assign as 0=off, 1=Output I, 2=Output II, 3=I+II.
- The OPZ wrapper initializes registers 0x15=0x01 and 0x0A=0x04. Independent OPZ notes describe bit 0 of 0x30+channel as the stereo/mono routing selector in this mode and bit 7 of 0x20+channel as the R/L selector for mono routing. The current driver encoding matches the four PCED values; exact chip routing semantics remain an unofficial reverse-engineering result and require real-instrument confirmation.
- MAME's YM2414 implementation derives fixed-mode operator frequency from that operator's fixed-frequency, fine and range fields, and does not use the channel pitch for its phase step. This corroborates the new register-invariance test but does not establish analog output equivalence.
- The independent ax81z and MAME notes still characterize the OPZ mono/panning fields as incompletely documented. Keep the uncertainty visible; do not overstate the evidence.

### Next work
1. Continue the pitch audit by tracing fractional-pitch conversion and its interaction with Yamaha microtuning fields. Keep the six-bit key-fraction field separate from the output-routing bit. Do not change note offsets or rounding until supported by a Yamaha dump/manual detail or a real TX81Z comparison.
2. Keep exhaustive semitone, octave-boundary, bend-endpoint, transpose, note-shift, detune and output-assignment regression tests intact.
3. Continue host-test-driven development without waiting for Pi matrix completion. Record Pi build results as platform validation when available, but never block the next host-side task on them.
4. No physical Pi/TX81Z audio or MIDI comparison has been performed.


## User microtuning table storage and SysEx receive checkpoint — 2026-12-29

### Implemented
- `CTX81ZSysEx::TUserMicroTuning` now owns the TX81Z user Octave (12 × 2 bytes) and Full Keyboard (128 × 2 bytes) tables.
- Each table loads transactionally through the existing `ParseMicroTuningOctave` / `ParseMicroTuningFull` validators. A bad header, length, data byte or checksum leaves the previously loaded table unchanged.
- Indexed access returns the two original bytes without silently masking or normalizing them. This deliberately preserves the Yamaha payload while the firmware's table-selection and pitch conversion are still being traced.
- `CMiniDexed` now keeps one user-table pair per tone generator, exposes a read-only accessor, and dispatches valid `LM  MCRTE0` / `LM  MCRTE1` messages after the existing TX81Z receive-channel and SYS Exclusive-enable gates.
- Successful microtuning receipt breaks a pending ACED2/ACED/VCED sequence, as an unrelated bulk dump should.
- The feature is **storage/receive only**. No microtuning offset is applied to note pitch yet.

### Firmware facts supporting the representation
- Owner's Manual: 13 tables total (11 presets, User Octave, User Full); per-part Micro Tune Enable; global table selection and root key.
- Service Manual: User Octave bulk data is 24 bytes; User Full is 256 bytes.
- Firmware `raybellis/TX81Z` pinned at `0e79f4c32c78cc1a2602a201be62350299cad5ad`: `F_C7A1` bounds the first byte of each pair to `0x0D..0x6C` and masks the second byte to six bits; `F_890E` uses two-byte entries for note pitch. Keep the raw bytes intact until the exact lookup and normalization path is ported.

### Tests and CI
- `tests/tx81zsysex_test.cpp` now covers unloaded state, first/last valid entry, bounds rejection, successful Octave/Full loads, failed-checksum preservation and reset.
- Code/test commit: `d395bc14cd1d6da428cb199b4e79800d61a00198`.
- Host PR run [52477068276](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52477068276): queued at documentation time.
- Host push run [52477061611](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52477061611): queued at documentation time.
- Pi Build PR run [52477068257](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52477068257): queued at documentation time. Do not wait for it; continue using host-test results as the iteration gate.
- Documentation status was updated separately in `docs/THREE-ENGINE-REFERENCE-AUDIT.md`.

### Next steps
1. Confirm the host PR test for `d395bc14...`; if it fails, fix the host failure before proceeding.
2. Continue tracing `F_969B`, `HI_CALL_02`, `F_890E` and preset data to resolve all 13 table selectors and the Key parameter's role.
3. Add exact preset-table fixtures from Yamaha's documented data and firmware-derived data only after the index/key mapping is settled.
4. Integrate a single pitch-offset representation into note-on, pitch bend, PEG and portamento without duplicating pitch math in each path.
5. Keep all microtuning data out of hardware INI. No real TX81Z audio comparison has been performed.


## Microtuning selector trace refinement — 2026-12-29

Firmware trace now resolves the core PCED table-selector values:
- 0 = User Octave.
- 1 = User Full.
- 2..12 = the 11 ROM presets.
- `HI_CALL_03` sends values below 2 through the user-table path. Values 2..12 are reduced by 2 and passed to `F_969B`; its `DVEC_9703` vector contains 11 preset pointers (`D_9719` .. `D_9809`).
- `F_890E` indexes User Full by MIDI note when selector=1; otherwise it uses the 12-entry octave working table.
- The preset path passes the PCED Key value to `F_969B` for root-key transformation. The user-table path bypasses that preset transform; do not apply the Key field to user tables without further evidence.
- The exact `D_9821` key-transform arithmetic and complete preset-name mapping are still open. No pitch lookup was added in this increment.

### Host result update
- Host PR run [52477068276](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52477068276) for code commit `d395bc14cd1d6da428cb199b4e79800d61a00198`: **SUCCESS**.
- The host push run and Pi Build run may still be pending/in progress; neither is a reason to stop the next host-side task. No hardware test has been performed.


## Resume checkpoint — PCED SysEx voice-index packing corrected (2026-12-29)

### Firmware trace
- Reference: `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.
- `SEND_SYSEX_PCED` serializes each of the eight 12-byte part records by rotating the part's byte 2 MSB into byte 1 bit 0, while shifting byte 1 left. The wire representation is therefore:
  - `wire[part*12+1] = (raw[part*12+1] << 1) | (raw[part*12+2] >> 7)`
  - `wire[part*12+2] = raw[part*12+2] & 0x7f`
- Firmware receive post-processing routine `C_D830` performs the inverse:
  - `raw[part*12+1] = wire[part*12+1] >> 1`
  - `raw[part*12+2] = wire[part*12+2] | ((wire[part*12+1] & 1) << 7)`
- The raw PCED model's two voice-number fields are thus a one-bit MSB and an eight-bit LSB. This is the representation used by `GET_PVOICE_PTR_B`: targets 0..31 are user voices, 32..159 are ROM presets, and >=160 resolves to INIT voice. The Program Change Table S1 voice targets 0..159 align with the five 32-voice banks.
- This resolves the previous uncertainty about how targets 128..159 survive PCED SysEx serialization. It does not by itself implement incoming Program Change routing.

### Code change
- `src/tx81zsysex.cpp`: `ParsePerformanceEdit` now unpacks the two voice-number fields after validating the bulk message; malformed packed MSB values are rejected transactionally.
- `BuildPerformanceEdit` now packs the raw two-field voice index into the Yamaha 7-bit wire representation before building the message.
- `tests/tx81zsysex_test.cpp`: added exact round-trip and wire-byte assertions for targets 0, 127, 128, and 159, plus malformed packed-byte rejection.
- This fixes the codec boundary rather than changing `CTX81ZPerformance`'s raw internal representation.

### Exact branch state
- Branch: `research/three-reference-improvements`.
- Code commits: `04840d2133cab9468f070d8a376708a24ebe1e52` (codec) and `72af37d79991eaf0024c918b1fd5a4ad7ef66b86` (tests).
- Host/Pi CI for this increment must be checked against the latest branch head before treating it as validated.
- PR #2 remains open/draft, unmerged, and based on `DX11`; do not change its state or target.
- No physical Pi/TX81Z MIDI or audio testing has been performed.

### Next
1. Run/check host tests on the exact latest branch head; do not wait for Pi builds to continue source work.
2. Inspect PCED/PMEM fixture round trips for all eight parts and voice targets 0..159, including part voice target 128..159.
3. Then implement a TX81Z-specific absolute flat-target voice selection API; do not reuse the existing MiniDexed bank-offset Program Change handler.
4. Continue to model Single/Performance mode and Individual part assignment mask separately. Do not claim Common/Individual behavior complete until those transitions are represented.


## Resume checkpoint — absolute TX81Z voice-target primitive (2026-12-29)

### Implemented
- Added `CTX81ZEngine::ProgramChangeVoiceTarget(partNumber, voiceTarget)`.
- Accepts a specific part and an absolute flat target 0..159; maps target to raw PCED fields `VoiceNumberMSB = target / 128`, `VoiceNumber = target % 128`.
- Rejects invalid part indices and targets >=160.
- Updates the part atomically under the engine lock, preserves other part fields, validates the performance voice budget, terminates notes using the previous voice, clears mono-note bookkeeping, invalidates the current performance number, and refreshes global LFO programming.
- This deliberately does not use `ProgramChangeChannel`'s bank-offset behavior and is only a lower-level primitive; the incoming MIDI handler does not yet use the S1 table or Program Change Switch.

### Tests and CI
- `tests/tx81zengine_test.cpp` covers absolute targets 127, 128, and 159, plus rejection of 160 and an out-of-range part.
- Code commits: `3e62d5e4178b5d28b1a7bd6ef6b2441d7019f11e` (header), `9cacd8d4c793430743df79c43a757d0c9ad26806` (implementation), `25062578cea349eab93875e2a9d061f1495bf79d` (tests).
- Latest host push run `52478368153`: SUCCESS.
- Latest host PR run `52478375901`: SUCCESS.
- Pi build is intentionally not a blocker for continued source work.

### Additional firmware clarification
- Firmware `F_995A` builds the channel-to-part bit masks used as `M00DA` in Performance mode. It includes only parts with nonzero Max Notes, routes omni parts into every channel mask, and otherwise sets the bit for the part's Receive Channel.
- When `PFM_EDIT_ASSIGN` is nonzero, the part scan terminates after the first part iteration. This is a special assignment-mode behavior, not equivalent to the normal all-matching-parts mask; it must be represented explicitly before implementing Individual Program Change.
- Firmware `RX_PGM_CHANGE` confirms that Individual mode in Performance mode ignores table targets >=0xA0, then applies a voice target to each part selected by the current channel's `M00DA` mask. Common mode and Single/Performance mode transitions still require an explicit application mode model.

### Next
1. Add explicit TX81Z Single/Performance operating-mode state and establish its default and transition points from the app's actual UI/loaded performance lifecycle.
2. Model `PFM_EDIT_ASSIGN` semantics for note routing and Individual Program Change.
3. Implement the S1 table-driven Program Change handler only after those two pieces are represented; preserve non-TX81Z routing.
4. Recheck CI on the latest branch head after the next code increment.


## Resume checkpoint — PCED / PMEM voice-target representation corrected (2026-12-29)

### Firmware evidence and corrected interpretation
Reference is pinned to `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`:
- `inc/ram.asm` defines an eight-part, 12-byte-per-part PCED buffer.
- `D_CLAMP_PCED` begins `08 00 9F ...`: raw part byte +1 is clamped to zero; raw part byte +2 is allowed through 159.
- `F_D052` writes the S1 table's absolute voice target directly to `PFM_EDIT_BUF + part*12 + 2`; `LOAD_INSTRUMENTS` reads that same byte and passes it to `GET_PVOICE_PTR_B`.
- `GET_PVOICE_PTR_B` maps 0..31 to user voices, 32..159 to ROM presets, and >=160 to INIT voice.
- `SEND_SYSEX_PCED` packs raw byte +2 bit 7 into wire byte +1 bit 0. `C_D830` reverses this. This is not a two-field raw PCED representation: raw byte +2 is the complete 0..159 target and raw byte +1 is zero.
- `LOAD_PFM` reconstructs raw PCED byte +2 from PMEM byte 1 low seven bits plus PMEM byte 0 bit 4 as bit 7. `SAVE_PFM` performs the inverse. Therefore the split `VoiceNumberMSB` / `VoiceNumber` fields belong in the C++ model and PMEM representation, not as two raw PCED bytes.

### Corrective code
- `CTX81ZPerformance::DecodePart` now derives `VoiceNumberMSB` from raw PCED byte +2 bit 7 and `VoiceNumber` from its low seven bits.
- `EncodePart` writes raw byte +1 as zero and the complete 0..159 target to raw byte +2.
- `LoadPCED` accepts raw byte +2 up to 159, requires raw byte +1 to be zero, and still validates all other fields as 7-bit data.
- `LoadPMEM` and `ExportPMEM` now match the firmware's exact split/merge representation.
- `ParsePerformanceEdit` accepts only wire byte +1 values 0 or 1, restores the high bit into raw byte +2, and rejects targets above 159. `BuildPerformanceEdit` packs the inverse representation.
- Tests now cover raw PCED targets 0, 127, 128, and 159, PMEM conversion for 148 and 159, and invalid packed MSB values.
- This supersedes the earlier checkpoint wording that treated raw PCED byte +1 as the voice-number MSB. That interpretation was incorrect.

### Individual Program Change engine primitive
- `CTX81ZEngine::ProgramChangeIndividualChannel(channel,target)` applies a 0..159 target to the parts in the TX81Z Performance-mode channel mask: MaxNotes must be nonzero and Receive Channel must match or be Omni.
- It implements the `PFM_EDIT_ASSIGN` scan termination from firmware `F_995A`: when Assign Mode is nonzero, only the first part iteration contributes to the mask, even if that part is inactive or does not match.
- Tests cover multiple matching parts, Omni routing, inactive-part exclusion, Assign Mode early termination, and invalid channel/target inputs.
- This remains an engine primitive. The incoming MIDI Program Change handler still does not consult the S1 table or Program Change Switch.

### Validation and repository state
- Latest code/test head: `f8df2393a3fbb3d53f7c4a23c1828ad56f3f6d89`.
- Host push run `52479309181`: SUCCESS.
- Host PR run `52479319534`: SUCCESS.
- Pi build was not used as a blocker.
- PR #2 remains open, draft, unmerged, base `DX11`, head `research/three-reference-improvements`.
- No physical Pi/TX81Z MIDI or audio testing has been performed.

### Next
1. Trace `F_B784` (called by `F_8A81`) and `F_B7C3` (called by `F_8A64`) to determine Common-mode voice/performance selection semantics.
2. Establish how the app should represent TX81Z Single versus Performance mode; do not infer mode from the currently selected performance number.
3. Implement table-driven Individual mode dispatch only when the operating-mode gate is explicit; implement Common mode after its firmware path is fully traced.
4. Preserve the distinction between PCED's raw 0..159 voice target and PMEM's split MSB/LSB fields.


## Resume checkpoint — Common-mode Program Change path traced (2026-12-29)

### Firmware path
- `RX_PGM_CHANGE` routes Common-mode voice targets (table values 0..159) through `F_8A81` → `F_B784`.
- `F_B784` calls `MIDI_SEND_PGM_CNG`, then `HI_CALL_19` updates the global current voice index `M7773`. It loads the selected voice via `GET_PVOICE_PTR` into the global `VCED` edit buffer, updates ranges/display and recalculates the voice engine.
- This path does **not** update the eight part voice targets in `PFM_EDIT_BUF`; do not implement Common mode by applying the target to every part or by calling the Individual part-mask method.
- Common-mode performance targets (table values 160..183) route through `F_8A64` → `F_B7C3`. Firmware adds 32 to the selected performance number for the outbound MIDI Program Change, updates `M7779`, obtains the performance from `USER_PFM` through `F_AEFF`, loads PMEM into PCED with `LOAD_PFM_X`, transmits PCED, recalculates ranges, and reloads all eight instruments via `F_B805`.
- Individual mode in Performance mode still ignores targets >=160 and uses the `M00DA` part mask. In Single mode, Individual falls back to Common.

### Application implication
- The current application has a multi-part performance engine but no explicit global Single-mode VCED selection model or explicit Single/Performance mode state.
- Common-mode voice selection therefore needs a distinct global current-voice/edit-buffer state; it must not be approximated with `ProgramChangeVoiceTarget` or `ProgramChangeIndividualChannel`.
- Common performance selection can reuse the existing performance-load lifecycle only after the S1 target 160..183 mapping and per-tone-generator selection semantics are wired deliberately.
- The separate SYS Program Change Switch (Off/Common/Individual) and the current operating mode (Single/Performance) must remain separate state variables.
- This trace completes the firmware call-path analysis for the Common branch, but Common-mode dispatch is still not implemented.

### Next
1. Design the TX81Z current global voice/edit-buffer state and connect it to the existing VCED/voice editing path.
2. Add an explicit Single/Performance mode state and define how the existing UI enters each mode.
3. Wire the Individual branch to `ProgramChangeIndividualChannel` only in Performance mode; in Single mode route it through Common.
4. Wire table targets 160..183 to performance selection and target 0..159 to the correct Common voice selection path.
5. Preserve the verified PCED raw target mapping: full 0..159 target in raw part byte +2; raw byte +1 zero; PMEM stores split MSB/LSB.


## Resume checkpoint — Common voice-selection primitive added (2026-12-29)

- Added `CTX81ZEngine::ProgramChangeCommonVoiceTarget(voiceTarget)`.
- Accepts absolute target 0..159, obtains the corresponding stored user/ROM voice through the five-bank flat address space, and loads it into the global VCED edit buffer.
- It deliberately leaves all eight PCED performance-part voice assignments unchanged, matching firmware `F_B784`'s global VCED selection path.
- Invalid targets >=160 and unavailable voice entries are rejected.
- Test uses an isolated engine/voice bank, compares the resulting exported VCED against the selected stored voice, and verifies part 0's voice target remains unchanged.
- This is an engine primitive only. It is not yet connected to incoming Program Change dispatch because the application still lacks explicit Single/Performance mode state and Single-mode note rendering.

### Latest validation
- Code/test head: `75f3f4e017f2cd587776ccdfba6ee67946644cf2`.
- Host push run `52479810881`: SUCCESS.
- Host PR run `52479819490`: SUCCESS.
- Pi build is still not a blocker and has not been waited on.
- PR #2 remains open/draft/unmerged with base `DX11`.

### Next
1. Add explicit Single/Performance mode state to the TX81Z engine/application, with a documented default and UI transition.
2. Implement Single-mode note routing through the global edit buffer; do not emulate it by rewriting the PCED performance part.
3. Connect the S1 table to Program Change dispatch: Common voice targets use the global VCED buffer; Common performance targets 160..183 load PMEM performance 0..23; Individual voice targets use the tested Performance-mode part mask and ignore performance targets.
4. Keep Program Change Switch and operating mode as independent settings.


## Resume checkpoint — TX81Z operating-mode gate traced further (2026-12-29)

Firmware reference remains pinned to `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`.

### MIDI note reception
- Firmware `RX_NOTE_ON` and `RX_NOTE_OFF` apply SYS Note Switch parity filtering before any note allocation.
- Both then use `M00DA` as a part mask and iterate the selected parts. The current C++ channel-note path similarly routes by each part's receive channel, but it has no Single/Performance mode distinction.
- `M7772` is the firmware's current operating/UI mode state. Its bit 2 is tested in many instrument/part operations, while Program Change specifically accepts mode values `0x02` and `0x06` and rejects other values. Therefore it is not safe to model the mode as a simple guessed boolean until the mode-entry functions and mask construction are fully decoded.
- Firmware note-on has additional behavior when `M7772 & 3 == 2`, including a controller/LED state transition before note allocation. That branch needs tracing before the app mirrors it.
- The engine's current NoteOnChannel path always scans the eight current-performance parts; the global VCED edit buffer is not a sound source for note rendering yet.

### Current implementation consequence
- Do not yet wire S1 Program Change to incoming MIDI. The code still lacks a verified representation of the firmware's operating mode and mode-dependent part mask.
- The earlier Common voice-selection primitive correctly updates global VCED but does not imply that subsequent notes sound from that buffer.
- The earlier Individual part-mask primitive models the performance part selection scan, but the exact mask source is `M00DA`; the C++ reconstruction currently derives it from receive-channel matching and Assign Mode. Further checks are required for all firmware mode states.

### Next research tasks
1. Decode `M7772` transitions and mode-entry routines around `C_B06E`, `C_B084`, `C_B0C0`, `C_B136`, `C_B14E`, and `C_B179`.
2. Trace the note path around `M7772 & 3 == 2` and how `M00DA` is set in Single and Performance modes.
3. Determine the actual Single-mode voice render setup, note allocation limits, and MIDI receive-channel source.
4. Only then add the app's explicit operating-mode enum and make Single-mode notes render from the global VCED edit buffer.


### Additional firmware clarification: mode values are UI/edit states, not a binary mode
The pinned firmware source shows:
- `C_B06E` sets `M7772=0`; `F_B084` sets 1; `C_B09E/C_B0C0` set 2; `C_B136` sets 4; `C_B14E` sets 5; `C_B168/C_B179` set 6.
- `RX_PGM_CHANGE` exits unless `M7772` is exactly 2 or 6. Thus Program Change reception is accepted in those two firmware UI/edit states, not in every state that could be described as “Performance”.
- The note-on path uses `M7772 & 3` for one special state transition and uses `M00DA` as the actual part-selection mask.
- Therefore an application-level enum should model meaningful operating modes (Single voice vs Performance) separately from firmware's transient edit/UI state values. It must not directly copy `M7772` as a two-valued mode field.
- This also confirms why the application should not simply gate Program Change by a guessed Single/Performance flag: firmware's exact acceptance depends on the two permitted UI/edit states.

## 2026-12-29 — Performance Assign-mode MIDI note mask correction
- Continued the TX81Z firmware audit at pinned reference `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.
- Traced firmware `F_995A` (source lines 3466–3532): it constructs the per-channel part masks in `M7F89`, and when `PFM_EDIT_ASSIGN` is nonzero it exits the part scan after the first part iteration, regardless of whether part 0 is active or its receive channel matches. The selected channel mask is then copied to `M00DA`.
- Traced `RX_NOTE_ON` and `RX_NOTE_OFF` (source lines 10037–10149): both iterate the same `M00DA` mask. Therefore the early-termination behavior affects note-on and note-off routing as well as the previously implemented Individual Program Change path.
- Updated `CTX81ZEngine::NoteOnChannel` and `NoteOffChannel` to honor the performance `AssignMode` early-stop rule. The behavior is intentionally limited to the existing Performance-part engine; it does not claim to implement the still-unresolved Single-mode/global-VCED note path or all `M7772` UI states.
- Added regression coverage for two active parts on the same receive channel (only part 0 receives the note in Assign mode), and for a nonmatching part 0 preventing a matching later part from receiving the note.
- Firmware reference: `hi.asm` at the pinned commit above; see `F_995A`, `F_99DE`, `RX_NOTE_ON`, and `RX_NOTE_OFF`.
- Validation status: source-level change and regression tests added; host CI will be checked after push. Pi builds are not a blocker and are not being awaited.
- Exact-head host push workflow `52480929359`: SUCCESS; the `host-tests` job completed successfully for `46cc5c9967f6cbdb2b1f8d6c7618af849319a68e`.
- Exact-head PR host workflow `52480938989`: in progress at the latest check. Pi build `52480938987`: queued; deliberately not awaited.
- Further trace confirmed `PFM_EDIT_ASSIGN` is the Performance Edit Assign Mode field in `inc/ram.asm`. In non-Performance mode, `F_995A` instead builds channel masks from SYS Basic Receive Channel and has a conditional second-instrument path (`M7774 == 0x1A` and `M7788 != 0`). `NOTE_START` obtains instrument voice data from `VCED + instrument*110`.
- Single-mode/global-VCED note rendering remains unimplemented and is not to be guessed from the Performance part allocator. Full trace added to `docs/THREE-ENGINE-REFERENCE-AUDIT.md`.
- Additional firmware trace: CC126/127 are Single-mode-only voice-mode controls, not Performance part Assign Mode. CC126 requires value 1 and sets live global `VCED_POLYMODE`; CC127 clears it. Both are gated by Basic Receive Channel/Omni and call All Notes Off in the documented mismatch cases. Exact trace is in `docs/THREE-ENGINE-REFERENCE-AUDIT.md`; defer implementation until Single-mode/global-VCED rendering is modeled.
- Latest PR host workflow `52480938989` passed for the code/test head `46cc5c9967f6cbdb2b1f8d6c7618af849319a68e`. Docs-only host workflows `52481055783` and `52481062057` were queued at last check. The PR Pi build `52480938987` was still in progress; do not wait for it.
- Further Single-mode trace: firmware `VCED` is an 8 × 110-byte live-instrument array, not one global voice record. `F_995A` normally selects the first instrument for Basic Receive Channel/Omni and has a context-dependent second-instrument path when `M7774==0x1A` and `M7788!=0`. `RX_NOTE_ON` allocates a note for each selected instrument bit; `NOTE_START` resolves each voice from the corresponding 110-byte `VCED` record. This is a distinct data model from the app's single edit buffer plus Performance parts. See the audit doc for exact firmware locations and the implementation boundary.
- Implemented an initial eight-slot live-instrument voice-object store in `CTX81ZEngine`, separate from the global edit buffer and Performance part records. It validates and copies decoded voice objects; tests verify all eight slots, uninitialized/invalid access, and isolation. This is deliberately not claimed as a byte-exact 110-byte firmware VCED layout and is not yet connected to MIDI routing. Continue by tracing how the firmware populates and refreshes live records across mode transitions.
- Extended the live-instrument model with `RefreshLiveInstrumentVoicesFromPerformance()`, based on firmware `F_B805` / `LOAD_INSTRUMENTS`: resolve all eight PCED voice targets and stage the complete replacement before committing. Tests use distinct bank voices to verify each slot's mapping. Missing/unloaded referenced voices cause a clean failure without partial replacement. This remains an explicit refresh until all firmware refresh call sites are traced.
- Further firmware call-site audit: startup invokes `LOAD_INSTRUMENTS` only when the Performance-mode bit is set; runtime refreshes are routed through `F_B805` from selected Performance/editor transitions. The emulator deliberately keeps refresh explicit until those transitions are represented. Both one-chip and four-chip engine constructors now initialize live-slot validity, with a regression test for the four-chip constructor.
- Cross-check: `HI_CALL_0F` uses the same `M7774==0x1A && M7788!=0` condition when building per-instrument note-limit state. This supports the second-instrument routing interpretation but still does not justify exposing a user-facing Dual/Split flag.
- Added an all-or-nothing refresh regression: if a later PCED target references an unloaded voice bank, refresh fails and preserves the previously loaded live slots. Added four-chip constructor initialization coverage for the new slot-validity array.


## Resume checkpoint — firmware UI-state dispatch audit (2026-12-29)

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.

### New confirmed findings
- `M7772` is not a binary Single/Performance mode flag. It is a multi-valued firmware UI/editor state used as an index into several dispatch tables.
- `F_AF7B` masks `M7772` to three bits, normalizes selected values, and dispatches through a 30-entry key/action table. The state-setting handlers include `C_B06E` (0), `F_B084` (1), `C_B09E` / `C_B0C0` (2), `C_B136` (4), `C_B14E` (5), and `C_B168` / `C_B179` (6).
- Separate SysEx/editor dispatchers `F_DDD7`, `F_DE08`, `F_DE39`, and `F_DE65` also mask and index `M7772`. Their tables route different commands depending on the current UI/editor state. This is direct evidence that the variable is a shared UI/action context, not a clean synth operating-mode enum.
- The bit-2 test (`M7772 & 0x04`) remains a meaningful Performance-context discriminator in note/controller paths, but values 4, 5, and 6 are distinct UI states within that context. Values 0, 1, and 2 are distinct states in the non-Performance context.
- Incoming `RX_PGM_CHANGE` still accepts only exact state values 2 and 6. Do not replace this gate with a generic test of bit 2 or a guessed Single/Performance boolean.
- The state handlers themselves perform different work: for example, `C_B179` saves the live VCED record and conditionally invokes `F_B805` to reload Performance instruments; `C_B168` enters state 6 without that save/reload sequence. Thus even state 6 is not sufficient context to infer every editor transition's side effects.

### Implementation decision
- No code change: the application must not mirror `M7772` as a binary operating-mode flag or assume all state-6 entries refresh live instrument voices.
- Keep the explicit live-instrument store and explicit Performance refresh API. Do not wire automatic refresh, Single-mode note allocation, or S1 Program Change dispatch from these state numbers alone.

### Next research action
Trace the call paths into the state handlers in `F_AF7B` and identify the user-facing key/menu action and editor ownership associated with states 2 and 6. Then trace the exact contexts that set `M7774=0x1A` and nonzero `M7788`, including the second-instrument path. Only after those relationships are established should a higher-level Single/Performance mode model be introduced.

### Validation and repository state
- Current branch code head before this documentation update: `a007c04bbb2d3fafa6720937a715f8cbabc74709`.
- Exact-head host push workflow `52482921793`: SUCCESS.
- Exact-head PR host workflow `52482926124`: SUCCESS.
- PR Pi build `52482926199`: IN_PROGRESS when checked; deliberately not awaited.
- This checkpoint changes documentation only; no production source or tests were changed.
- PR #2 remains open and draft, base `DX11`; no merge/retarget action taken.


## Resume checkpoint — second live-instrument editor operation (2026-12-29)

Pinned firmware remains `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.

### New call-path evidence
- The `M7774 == 0x1A && M7788 != 0` condition is reached from the firmware's voice-editor/menu dispatch, not from a simple operating-mode setter.
- In `F_B931`, a key/action dispatch table maps selector `0x1A` to `C_B9DE`.
- `C_B9DE` handles the affirmative action (`A == 1`) by setting `M7788 = 1`, calling `F_B90E`, then continuing through the common editor action path.
- `F_B90E` copies exactly 110 bytes from `VCED` to `VCED + 110`, then recalculates ranges and refreshes the engine. This is concrete evidence that the editor operation creates/initializes a second live voice record by cloning the first.
- `F_B1DD` changes its dispatch path whenever `M7788` is nonzero; it routes to the alternate editor action table (`C_B339`) rather than the normal parameter/menu table.
- `HI_CALL_0F` and the note-routing setup both inspect the same `M7774=0x1A`, nonzero-`M7788` state to activate two live-instrument records in the non-Performance context. The note mask and per-instrument note-limit construction agree on this two-record state.
- Firmware low-bank data contains standard Performance templates named SINGLE, DUAL, SPLIT, MONO8 and POLY4. These are separate named Performance presets; their existence does not prove that the editor's second-live-record operation is itself the same as a Performance preset or a user-facing mode toggle.

### Current interpretation and limits
- The operation is definitively a second-live-voice editor context: the first 110-byte VCED record is copied into the second record, and the alternate editor path is selected.
- It is now reasonable to model the second live record as an explicitly activated/cloned slot in the engine, but not yet to label the feature Dual or Split or infer its key range/voice allocation behavior.
- Still trace the source of selector `0x1A`, the exact semantics of the affirmative/cancel actions, how `M7788` is cleared, and how the second record is edited/committed.
- Do not automatically equate the standard Performance DUAL/SPLIT templates with this non-Performance two-record editor state.

### Next implementation boundary
Add an explicit second-live-instrument activation/clone API only after tracing how firmware deactivates the second record and whether the clone operation is transactional with respect to the current voice edit buffer. Keep note allocation and key-range behavior deferred until those paths are understood.


### Follow-up: live-instrument clone primitive
- Added `CloneLiveInstrumentVoice(source,destination)` to `CTX81ZEngine`.
- The method requires an initialized source, rejects out-of-range and same-slot requests, and copies the decoded voice object plus destination validity atomically under the engine lock.
- Added tests for successful clone/name equality, invalid source/destination, same-slot rejection, and uninitialized source.
- This is a high-level decoded-object analogue of firmware `F_B90E` copying 110 bytes from `VCED` to `VCED+110`. It deliberately does not set an active Dual/Split mode, alter MIDI note masks, or claim byte-exact 110-byte VCED storage.
- Code commits: header `cb8071f`, implementation `183b987`, tests `293e99e`.
- Latest exact head: `293e99e7ed7e3047f07885a5245f3115b1dcff5f`. CI lookup had not yet returned a run for this head at checkpoint time; do not claim the new test passed until a matching host run completes. Pi builds remain non-blocking.


### Further note-routing confirmation for the two-live-voice context
- `RX_NOTE_ON` iterates every set bit in `M00DA` and calls `NOTE_START` once for each selected instrument index.
- `F_995A` builds the non-Performance `M00DA` mask from Basic Receive Channel/Omni. When `M7774=0x1A` and `M7788 != 0`, it adds instrument bit 1 after bit 0; otherwise only instrument bit 0 is selected.
- `NOTE_START` uses the instrument index to address that instrument's 110-byte live VCED record through `GET_VOICE_PTR_A`.
- `TEST_NOTE_LIMIT` applies PCED per-part low/high-note filtering only when the Performance bit (`M7772 & 4`) is set. In the non-Performance two-live-voice path it does not apply Performance part note-range filtering. Thus the firmware dispatches the incoming note to both selected live instruments; this is a layered two-voice path, not evidence of a split-key implementation.
- `HI_CALL_0F` constructs per-instrument note-allocation limits for the two selected records; the second-record state changes the allocation layout. The full note-age/voice-stealing behavior is still firmware-specific and not yet ported.
- Host test workflow for code head `fde87b118dad39cda41fbeda111ae05aedf81e4a`: `52484417592` SUCCESS, including the new clone regression tests. Pi build `52484417630` remained in progress and was not awaited.


### Firmware note-allocation limits and release bookkeeping (2026-12-29)
Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.

- `HI_CALL_0F` derives the non-Performance note budget from the live editor context. With only live instrument 0 active, `M00F6[0]=8`. With `M7774=0x1A` and nonzero `M7788`, it sets `M00F6[0]=4` and `M00F6[1]=4`; the remaining six entries are zero.
- `F_98A1` converts those per-instrument counts into contiguous ranges in the eight-entry live note table `M00E7..M00EE`. For the two-live-voice context, instrument 0 owns entries 0..3 and instrument 1 owns entries 4..7. The normal one-live-voice context gives instrument 0 entries 0..7.
- `M7EF1[instrument]` and `M7EF9[instrument]` are the first and last indices of each instrument's assigned range. `F_87CA` loads the range and the per-instrument queue cursors from `M7F09`; `NOTE_START` scans only that instrument's assigned range. Thus the confirmed layered budget is four notes per live voice, not an inferred 8-note budget shared by both.
- The standard note path checks the per-slot status flags in `M7CE3`, uses the per-instrument queue/cursor state, and records the selected hardware voice and note. When no free slot is found, it selects the slot at the current per-instrument queue cursor for reuse; note-off removes a matching note from that instrument's range and updates the queue through `F_85FA` / `F_8664`.
- `NOTE_STOP` searches only the current instrument's allocated range. `F_85FA` checks the per-instrument sustain flag (`M0049[instrument]`, bit 7): while sustain is active it marks the note as released-but-sustained in the slot flags; otherwise it clears the slot state, keys off the OPZ voice, and removes the note from the instrument's queue. The sustain path is therefore not equivalent to immediate slot release.
- A separate allocator path is taken when the live voice record's byte at offset `$3F` is nonzero: `NOTE_START` jumps to `F_8406`, and note-off/release helpers use the per-instrument `M7F39` state. This path must be mapped against the decoded voice parameter before assuming the ordinary queue algorithm covers all voices.

### Implementation boundary after this trace
The two-live-voice software allocator must preserve separate 4-note budgets, per-layer note identity, sustain-deferred release, and per-layer slot/queue bookkeeping. It must also account for the alternate `F_8406` path. Do not simply duplicate a Performance part or reuse PCED low/high note limits: firmware's non-Performance layered path dispatches the same incoming key to both live voices and bypasses those Performance ranges. Existing engine slots are a 32-channel shared software pool; the firmware evidence establishes the per-live-voice cap and its eight-entry firmware note table, not that the emulator must reduce its physical pool to eight OPZ channels.
- Host workflow for latest docs-only head `62fd0a80b84fbcb8385a67a24472491d13fd91fe`: `52484673613` SUCCESS.

### Mono-mode allocator identity correction (2026-12-29)
The alternate allocator is now identified precisely:
- Firmware `inc/ram.asm` defines `VCED_POLYMODE = VCED_PARAMS + 11`. Since `VCED_PARAMS = VCED + 52`, this is live VCED byte offset `$3F` (decimal 63).
- The voice codec maps VCED data byte 63 into `TGlobal::MonoMode` (bit 0 on the wire, stored at bit 3 of the packed internal global byte). Therefore `NOTE_START`'s test of `$3F,X` is exactly the existing decoded `MonoMode` field, not an unknown alternate feature.
- `NOTE_START` routes `MonoMode != 0` to `F_8406`; `F_E78F` and `F_E821` provide the corresponding mono-mode release/controller paths.
- The firmware sets `M006C=8` in non-Performance context and `M006C=5` in Performance context. `F_8406` uses `M006C` as the number of per-instrument mono-note history entries in `M7F39`. Thus the Single/non-Performance mono history is eight entries per live instrument; the Performance mono history is five entries, matching the current engine's `MonoNoteStackSize=5` path.
- The non-Performance layered case has two separate mono histories (one for each live instrument), each with eight note-history entries. This is distinct from the standard poly allocator's 4+4 hardware-note budgets.

The exact mono note-priority selection is still under investigation. `F_84EB` and `F_8787` select history entries using per-instrument `M005B` state and note comparisons; do not assume the current software's last-note priority is an exact match for all TX81Z mono/portamento modes.

### Mono note priority refinement
- In `F_8406`, the second held note establishes a per-instrument direction flag in `M005B`: it is set when the second note is at or above the first note, and cleared when it is below. The accompanying `M005B+8` byte tracks the directional pivot.
- Subsequent note-ons update that pivot only while continuing in the established direction. The direction is not simply recalculated from the most recent pair on every event.
- `F_8787` chooses the note to restore after a release: direction flag set selects the highest held note; cleared selects the lowest held note.
- When the mono history is full, `F_84EB` selects the opposite extreme for replacement (flag set selects the lowest; cleared selects the highest). This preserves the priority extreme while discarding the opposite end.
- This is a direction-sensitive high/low priority policy, not the software engine's current unconditional newest-note restoration. It is now a concrete requirement for the two independent eight-entry Single-mode mono histories.

### Validation checkpoint — mono allocator mapping (2026-12-29)
- Added an explicit VCED wire-format regression: byte 63 = 1 loads as `TGlobal::MonoMode=1`, exports back as byte 63 = 1, and byte 63 = 0 clears the decoded flag.
- The first test run (`52485525479`, code/test commit `268fa26a0a278e01d2731c3bfca6f23b94461228`) failed because the fixture omitted the ten printable VCED voice-name bytes. The fixture was corrected to spaces; no production code change was required.
- Corrected test commit: `6cb8f584bd99411a639464bdbc50589b9ab93d36`.
- Exact-head host workflow `52485686830`: SUCCESS, all host test groups.
- Documentation updates for the allocation and mono-mode traces passed host workflows `52485260362`, `52485266452`, and `52485436853`.
- Current PR head: `6cb8f584bd99411a639464bdbc50589b9ab93d36`; PR #2 remains open, draft, base `DX11`.
- Pi builds remain non-blocking and were not awaited. No physical TX81Z/Pi audio test has been performed.

### Follow-up firmware trace — mono note history and editor-context lifetime (2026-12-29)
Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.

#### Mono note history details
- `F_8406` addresses a per-instrument history at `M7F39 + instrument * M006C * 2`. In non-Performance context `M006C=8`, so each live instrument has eight two-byte note/status entries; Performance context uses five.
- Each entry stores the note number and status/channel bits. `M7F01[instrument]` tracks the number of occupied history entries. When the history is not full, the new note is appended and the count increments. When full, `F_84EB` selects an existing entry for replacement rather than increasing the count.
- The second note initializes `M005B[instrument]` and its pivot at `M005B[instrument]+8`. The flag records the initial direction between the first and second notes. Later note-ons move the pivot only when they continue in the established direction; notes on the opposite side do not change it.
- `F_84EB` uses that direction flag to choose the replacement extreme when the history is full. `F_8787` uses the same flag to select the note restored after a release. These are per-instrument operations, so two layered mono voices must maintain independent direction and pivot state.
- `F_876B` checks whether the released pitch exists in that instrument's mono history and matches the MIDI channel/status bits. `F_86E4` / `F_8731` decrement the count, remove the released entry, and restore the selected note when needed. `F_E78F` and `F_E821` process sustain/release state separately for each instrument history.
- Implementation implication: a single newest-note stack, or simply changing the existing stack capacity from five to eight, is insufficient. The non-Performance path needs two independent eight-entry histories with firmware's direction/pivot policy and note-source/status-context identity; ordinary MIDI channel filtering occurs upstream through M00DA, so channel is not stored in each history entry. Performance mono remains a separate five-entry path.

#### Second-live-instrument editor state lifetime
- `C_B9DE` is reached through the `F_B931` editor action table's selector `0x1A`. Only affirmative action (`A==1`) sets `M7788=1`, calls `F_B90E` to copy the first 110-byte live VCED record to the second, and continues through `F_B1DD`'s alternate editor dispatch.
- The state is not a generic boolean. The same editor machinery uses `M7788=1` for the cloned second-live-voice editor context and `M7788=2` for a later distinct selection/context (e.g. `C_BB7A)); code tests these values separately.
- `F_8C06` clears both `M7788` and `M7789` when the current editor sub-selection crosses its allowed boundary. `C_BB34` / `C_BB7A` also move between editor subcontexts and may set `M7788=2` or clear it. Thus the lifetime is governed by editor navigation/exit paths, not by a stable user-facing Dual/Split switch.
- Do not expose `M7788` directly as a public mode setting. The engine API should eventually represent an explicit live-instrument configuration/context, with activation and deactivation tied to verified application editor transitions.

#### Implementation boundary
- The current software clone API remains only a decoded-voice copy primitive. It does not activate a layered mode, maintain mono histories, or mirror firmware editor-state lifetime.
- Next, model the mono history policy as a separately testable per-instrument algorithm, then add a dedicated Single-mode allocator path with its own layer ownership, key/channel identity, sustain and release handling. Keep the Performance allocator and its five-entry mono behavior unchanged.


## Resume checkpoint — isolated mono-history policy primitive (2026-12-29)

### Host-test result and implementation
- The preceding firmware-audit commit `fbcab9b47fee20ea706f0b3d4081ba09a7d14079` passed exact-head host workflow `52486150203` (all jobs/steps successful).
- Added `src/tx81zmonohistory.h`, a standalone fixed-capacity eight-entry mono history for one live instrument. It tracks MIDI channel + pitch identity, key-down versus sustain-latched entries, event age for repeated-pitch release ordering, an initial direction flag, a directional pivot, priority-note selection, and directional opposite-extreme replacement when full.
- Added `tests/tx81zmonohistory_test.cpp` covering direction/pivot, full-capacity replacement, independent instances (two live instruments), channel-aware Note Off, sustain-deferred release, repeated pitches, bounds, and reset.
- Extended `tests/run_tx81zengine_tests.sh` to compile and run the standalone mono-history tests as part of the existing engine host-test group.

### Explicit implementation limits
- This is an isolated algorithmic primitive only. It is not wired to `CTX81ZEngine`, the audio slot allocator, MIDI dispatch, the two-live-voice editor context, or the current five-entry Performance mono stack.
- The history/status representation is a clean software model, not a byte-for-byte mirror of the firmware's two-byte RAM entries. Sustain behavior is currently represented as a per-history pedal latch; exact firmware status-bit transitions and sustain edge cases still require a line-by-line cross-check against `F_E78F`, `F_E821`, `F_876B`, `F_86E4`, and `F_8731` before integration.
- The directional pivot is tracked as the furthest note continuing in the established direction. Verify exact pivot comparison/update semantics against assembly before claiming full firmware equivalence.
- Do not integrate into note allocation until note-slot queue ownership, per-instrument four-note poly budgets, mono/poly coexistence, and release/key-off interactions are mapped. Keep Performance mode's existing five-entry path unchanged.

### Commits and validation
- Header: `8b1f4f651f6a0ff5a0aaa07289b80fa38396cdfd`.
- Focused test: `4a280fa3e302cf3e39956b3bcf2b0afeb0fc672b`.
- Test runner: `322e132727a4fffded53e8c6a2f8d0c847aa869f`.
- A new exact-head host workflow must pass before treating these tests as validated. Pi builds remain non-blocking and are not awaited. PR #2 remains open/draft on base `DX11`; do not merge or retarget it.


### Firmware cross-check correction — pivot and full-history replacement

A direct reread of the pinned `hi.asm` routines `F_8406`, `F_84EB`, and `F_8787` corrected two assumptions in the first policy draft:
- The direction flag is set by comparing the second note with the first: nondecreasing establishes the zero/ascending flag; decreasing establishes the nonzero/descending flag.
- The pivot is updated on the counter-direction side, not along the established direction: ascending tracks a lower pivot; descending tracks a higher pivot.
- When the history is full, `F_84EB` selects and overwrites the same directional extreme that `F_8787` uses for note restoration: highest note in ascending mode, lowest in descending mode. It does **not** replace the opposite extreme.
- `F_876B` matches Note Off by pitch and masked channel/status bits (`(M0058 XOR entryStatus) AND 0x7C == 0`), so an exact software model should preserve the relevant status bits rather than treating a four-bit channel as the entire identity. The current primitive's channel-only matching remains provisional and is not firmware-exact.
- Sustain routines `F_E78F` and `F_E821` inspect entry status bits and instrument state, and interact with note-engine slots via `F_85FA` / `F_8731`; the current pedal-latch abstraction is not yet a complete firmware model.

The policy implementation and tests were corrected for pivot/replacement behavior. A new exact-head host run is required. Keep this component isolated until status-bit and sustain semantics are modeled faithfully.



## Firmware status identity and sustain follow-up — 2026-12-29

Pinned primary source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm` routines `F_876B`, `F_85FA`, `F_8609`, `F_8731`, `F_E78F`, and `F_E821`; RAM layout in `inc/ram.asm`.

### Exact Note Off identity comparison
- `F_876B` scans the current instrument's mono-history records, comparing the note byte to `NOTE_NUMBER_STOP`.
- For a pitch match, it XORs the incoming/current `M0058) status value with the record's second byte, masks with `0x7C`, and accepts only when the masked result is zero.
- Thus the firmware identity comparison is specifically pitch plus status bits 2..6. It does not compare every bit of the stored status byte: bits 0, 1 and 7 are excluded by the mask.
- The existing C++ primitive stores a four-bit channel and compares channel plus pitch. That remains an approximation. Before replacing it, trace the receive-side construction of `M0058` and document which MIDI status/channel fields are represented in bits 2..6. Do not simply widen the channel field to a raw MIDI status byte without proving the encoding.

### Sustain is per-instrument and per-entry, not just a pedal latch
- In the ordinary note-slot path, `F_85FA` checks `M0049[instrument]` bit 7. If clear, it follows `F_8609`: clears the slot status, performs OPZ key-off, and updates the instrument queue through `F_8631` / `F_8664`. If set, it sets status bit 0 and clears bit 1 in the note slot, retaining a released-but-sustained slot.
- The mono-history helpers use different data structures and release paths. `F_E78F` scans history entries whose second-byte masked value equals `0x04), then routes matching entries through `F_85FA`; `F_E821` scans entries carrying bit `0x04), applies an additional mask comparison with `M0058 & 0x78), decrements the active history count, and uses `F_8703` / `F_8731` to stop or restore notes.
- `F_8731` calls `F_8787` to select the surviving priority note and updates the mono engine's current note/pitch state. Sustain release therefore participates in priority restoration, not merely removal of a Boolean latch.
- These routines establish that a single global `SetSustain(false)` loop deleting every sustained history item is not yet a firmware-faithful implementation. The software model must preserve the relevant entry flags and the ordering of note-slot stop, history removal, and priority restoration. The exact mapping from MIDI CC64 transitions into these helpers still needs to be traced before coding.

### Current implementation and next gate
- Commit `5f541b449d10d3b2cffe660480610ab772d13414` corrected the pivot initialization and passed both exact-head host workflows: push run [52490975525](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52490975525) and PR run [52490983493](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52490983493).
- The isolated `CTX81ZMonoNoteHistory` still uses channel-only identity and simplified sustain-latching. It must not be described as firmware-exact and is not connected to the engine/audio allocator.
- Next: trace the MIDI receive dispatch and source assignments for `M0058`, then derive a named status-identity type and explicit sustain transition model from the assembly. Add tests for the mask `0x7C` and the mono release/restoration sequence. Keep this separate from Performance's five-entry mono path.
- The Pi build for this revision was still running when this note was written; it is non-blocking and is not claimed as passed.



## Correction: mono history status is not MIDI channel identity (2026-12-29)

A follow-up trace through `RX_NOTE_ON` and `RX_NOTE_OFF` corrects the earlier interpretation of `F_876B`:
- Both normal MIDI paths set `M0058 = 0x04) immediately before calling the note engine. `NOTE_START` stores the history entry status as `0x02 OR M0058`, i.e. `0x06`; `NOTE_STOP` compares the incoming context `0x04) against the stored status using mask `0x7C`. The difference is the key-down flag at bit 1, which the comparison intentionally ignores.
- MIDI channel selection happens earlier. The MIDI command's channel nibble is converted into the per-channel mask `M00DA`; the receive loop invokes `NOTE_START` / `NOTE_STOP` once for each selected instrument. Each mono history is already scoped to that instrument. The two-byte mono-history entry does **not** store the MIDI channel.
- The `0x7C) comparison is therefore a note-source/status-class comparison, not a channel comparison. It permits the key-down flag (bit 1) to differ between Note On and Note Off while requiring the remaining masked context bits to match. Other firmware-generated note sources may use different `M0058` contexts; the ordinary MIDI path is definitively `0x04).
- This supersedes the earlier statement that `F_876B` preserves MIDI channel/status bits in each history record. Do not model channel as part of the mono-history entry identity. Keep channel routing in the upstream `M00DA` dispatch layer.

The isolated C++ primitive was corrected accordingly:
- Entry now stores a status byte rather than a MIDI channel.
- Note On stores `statusContext | 0x02`; Note Off matches `(statusContext XOR entry.Status) & 0x7C == 0`.
- Default status context is `0x04`, matching normal RX Note On/Off.
- Tests cover the bit-1 difference, a different masked status class, and a bit-0 difference ignored by the firmware mask.
- Sustain remains a simplified placeholder and is explicitly not firmware-equivalent.

The exact-head host test for this correction is pending. Do not integrate this primitive into the audio allocator until the test passes and the mono sustain path is modeled.


## CC64 firmware trace — per-instrument transition semantics (2026-12-29)

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm` routines `RX_CTL_CHANGE`, `RX_CC_SUSTAIN`, and `F_885F`; RAM symbols `M0041` and `M0049`.

- The MIDI controller dispatcher explicitly exempts CC64 (Sustain), CC123 (All Notes Off), CC126 (Mono On), and CC127 (Poly On) from the `SYS_COINF` Controller Change Switch gate. Other ordinary CCs are ignored when that switch is off. This is a firmware exception, not a general rule that controller changes always pass.
- CC64 uses the current `M00DA` instrument mask. It iterates the set bits and updates one instrument at a time; it does not broadcast to every part unconditionally and does not perform its own channel comparison. Channel/part selection has already been resolved upstream into `M00DA`.
- The threshold is `0x40): values below 64 clear the requested sustain bit; values 64 or above set it. The firmware stores the requested per-instrument state in `M0041[instrument]`, bit 7.
- `F_885F` applies the transition against the engine's per-instrument sustain state at `M0049[instrument]), also bit 7. On sustain-down it synchronizes the engine flag; no held note needs to be released. On a transition from down to up, it scans that instrument's active note slots, finds entries carrying the released/sustained slot status bit, sends OPZ key-off, clears slot status, and updates the instrument's queue/cursors with `F_8631` / `F_8664`. It then synchronizes `M0049` to the requested state.
- Therefore there are two distinct per-instrument sustain state bytes in this path: `M0041` is the requested/controller-side state and `M0049` is the engine-side applied state. Treating either as a single global pedal Boolean loses instrument routing and transition behavior.
- This CC64 release scan is distinct from mono-history cleanup. The mono-history path still uses `F_E78F` / `F_E821` and priority restoration through `F_8731` / `F_8787`; exact integration of both structures is not yet implemented.

### Next implementation gate
Model requested and applied sustain state separately per live instrument, and model release as a transition-only operation that releases sustained engine slots while preserving still-key-down notes. Then trace how the same CC64 event reaches the mono-history routines (including the role of `M0058` context) before wiring either path into audio allocation. Keep the current C++ `SetSustain()` placeholder isolated until those tests exist. Do not change the Performance five-entry mono path.


### CC64 call-graph correction — mono history is not directly called by pedal dispatch (2026-12-29)

A complete call-site search of the pinned `hi.asm` supersedes the tentative final sentence in the CC64 trace above:
- The only direct `F_885F` call sites are the two branches of `RX_CC_SUSTAIN` and the voice/instrument replacement helper `F_D099`.
- `RX_CC_SUSTAIN` does **not** call `F_E78F` or `F_E821`. Those routines are reached from other paths: `F_E78F` is called by All Notes Off and `F_D099`; `F_E821` is called by `F_D099` and the effect/chord-related `F_EA0E` path.
- Consequently, CC64's directly observed firmware behavior is per-instrument sustain-state synchronization plus release of note-engine slots carrying the sustained/released slot flag. Do not claim that the CC64 handler itself removes mono-history entries or invokes mono priority restoration.
- The separate mono-history helpers still require modeling for the paths that call them, but they are not part of the direct CC64 call graph. The relation between mono history and the slot records during a pedal-up transition remains an integration question, not evidence of a hidden call from CC64.

This call-graph correction supersedes the earlier suggestion that the same CC64 event is routed through `F_E78F` / `F_E821`. Keep CC64 and mono-history state machines separate until a further firmware path proves otherwise.


## Isolated CC64 state transition primitive (2026-12-29)

Added `src/tx81zsustain.h` and `tests/tx81zsustain_test.cpp`.
- `CTX81ZSustainState` models one instrument's requested/controller state and applied engine state, corresponding to `M0041[instrument]` and `M0049[instrument]` bit 7.
- `ApplyMidiCC64(value)` validates the MIDI 7-bit range, applies the firmware threshold (64), and returns `PedalDown`, `PedalUp`, `NoTransition`, or `InvalidValue`.
- The helper is deliberately per-instance: the MIDI dispatcher must invoke it for each instrument selected by `M00DA`.
- `PedalUp` is only a transition notification. The helper does not release slots, edit note history, or call the audio engine. The caller must implement the firmware's sustained-slot scan separately.
- The helper is not wired into `CTX81ZEngine`; the existing Performance `SetSustain(part, enabled)` path is unchanged.

The engine host test runner now compiles and executes the dedicated sustain-state test. Validation for the current branch head is pending. Pi builds remain non-blocking. Continue by modeling the per-instrument slot-status release scan as a separate deterministic policy, then validate how the eight live instrument slots map onto actual audio voice ownership before integrating it.


## Live-instrument CC64 routing model (2026-12-29)

The isolated sustain primitive is now owned by `CTX81ZEngine` as eight independent states, one for each `LiveInstrumentCount` slot. New APIs:
- `ApplyLiveInstrumentSustain(instrumentMask, value, pedalUpMask)`: applies a validated 7-bit CC64 value only to mask-selected live instruments and returns a bitmask of instruments whose applied state transitioned from down to up.
- `GetLiveInstrumentSustain(instrument, requested, applied)`: reads the requested/applied state for one live instrument.

Regression tests cover mask routing, independent instrument state, pedal-up transition masks, invalid MIDI values, and argument/index validation. The API intentionally does not call `SetSustainUnlocked`, release audio slots, or alter Performance part sustain/history. It is a state/routing boundary for the still-unmodeled firmware live-instrument allocator, not a claim that live instruments are already connected to audio. Exact-head host validation is pending.


### Further F_885F context and voice-replacement lifecycle (2026-12-29)

A deeper read of the pinned `hi.asm` refines the CC64 release model:
- `F_885F` first compares requested bit 7 at `M0041[instrument]` with applied bit 7 at `M0049[instrument]`. If no transition is needed it returns without touching note slots.
- On a transition it calls `F_87CA`, then chooses between two different hardware ownership paths. The Performance/Assign and instrument-state checks determine whether it scans the per-instrument `M7CE3` slot records (with queue updates through `F_8631` / `F_8664`) or the alternate `M7F39`-based record path (with `M7EF1` lookup and `F_8631`). It is therefore incorrect to model pedal-up as a single unconditional scan over one universal slot array.
- The routine finally copies requested state into applied state at `M0049[instrument]`.
- `F_D099` is a second caller of `F_885F`, and its call sequence is important: it clears requested sustain bit 7 in `M0041[instrument]`, invokes `F_885F`, then calls `F_E78F`; for instrument 0 it also invokes `HI_CALL_16`, sets `M0058=0x7C`, and calls `F_E821`. This is a voice-replacement/instrument cleanup path, not the ordinary CC64 dispatch path.
- PCED voice-target changes flow through `F_D052` → `F_D06A` → `F_D099` before `GET_PVOICE_PTR_B` / `LOAD_VOICE_X`. The user-interface voice-edit routes `C_C10E` and `C_C125` also call `F_D099`.

Implementation boundary: the new C++ live-instrument sustain state reports pedal-up transitions, but does not yet model either hardware ownership path or the voice-replacement cleanup sequence. Do not automatically reset sustain in `SetLiveInstrumentVoice`, `CloneLiveInstrumentVoice`, or `RefreshLiveInstrumentVoicesFromPerformance` until the app's live-instrument replacement call sites are mapped to firmware `F_D099` and slot ownership is represented. The eight software live voice objects are not yet a proven one-to-one mapping to either `M7CE3` or `M7F39` records.

### Exact F_885F allocator-path predicate (2026-12-29)

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`, routine `F_885F`; cross-check: `NOTE_START` and `NOTE_STOP`.

The branch condition is:

1. If `M7772 & 0x04 == 0` (not in Performance context), inspect the selected live voice's VCED byte `$3F` (`VCED_POLYMODE`).
2. If Performance context is active and `PFM_EDIT_ASSIGN != 0`, bypass the voice-byte test and use ordinary `M7CE3` slots.
3. Otherwise (Performance context active, Assign off), inspect the same voice byte.
4. When the voice-byte test is reached, zero selects ordinary `M7CE3`; nonzero selects alternate `M7F39` mono history.

In compact form, the alternate `M7F39` path is selected exactly when:

`((M7772 & 0x04) == 0 || PFM_EDIT_ASSIGN == 0) && (liveVoice.VCED[0x3F] != 0)`.

Thus a Mono voice uses `M7F39` in non-Performance context and in Performance context with Assign off. Performance Assign forces ordinary `M7CE3` slots; Poly voices always use ordinary slots.

This is the same mode/voice predicate used by `NOTE_START` before it branches to `F_8406`; `NOTE_STOP` uses the corresponding predicate before choosing its release path. Therefore allocator ownership is not determined by a global “Single vs Performance” Boolean alone: Performance Assign can force the ordinary slot path even when the selected voice has Mono Mode enabled.

The two release paths are observably different:
- Ordinary `M7CE3`: `F_885F` scans the instrument's configured active note range, clears only entries with the sustained status bit, and calls both `F_8631` and `F_8664` to update OPZ key state and the ordinary note queue/cursors.
- Mono `M7F39`: `F_885F` calculates the per-instrument history base using `M006C`, checks the entry's sustained status, clears that status, and calls `F_8631`. It does not call the ordinary `F_8664` queue compaction path here. Mono-history count and priority restoration are handled by the separate mono helper paths; do not add them to CC64 handling without a proven call edge.

Implementation boundary: the C++ model still lacks the firmware operating/editor context and the two physical record layouts. The existing decoded live-voice objects and requested/applied sustain flags cannot yet safely choose or mutate either allocator. Keep CC64 state tracking isolated until those contexts and slot ownership are represented and tested.


### Software allocator-path selector (2026-12-29)

Added `src/tx81zalloccontext.h` and `tests/tx81zalloccontext_test.cpp`. The pure selector reproduces the firmware branch:
- Performance context + Assign active always selects ordinary `M7CE3` slots.
- Otherwise, Mono Mode nonzero selects `M7F39` mono history.
- Mono Mode zero selects ordinary `M7CE3` slots.

`CTX81ZEngine::GetLiveInstrumentSustainPath` now obtains Mono Mode from the selected initialized decoded live voice and combines it with caller-supplied Performance-context and Assign flags. The flags are inputs because the engine still does not own the firmware's `M7772` operating/editor state. Invalid/uninitialized instrument queries fail without modifying the output path.

This is path selection only. It does not scan, clear, compact, or key-off either slot layout. The helper regression suite covers all predicate combinations; engine tests cover extraction of Mono Mode from a live voice and invalid/uninitialized queries. No equivalence claim is made for raw firmware records or audio allocator behavior.

## F_885F sustain-record mutation model — 2026-12-29

Added an isolated, non-audio policy in `src/tx81zsustainrelease.h` with regression coverage in `tests/tx81zsustainrelease_test.cpp`.

Pinned firmware evidence: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`, routine `F_885F`:
- Both layouts use two-byte note/status records and test status bit 0 (the sustained flag).
- Ordinary `M7CE3` path walks the instrument's caller-bounded active record range. For each record with status bit 0 set, firmware clears the complete status byte, performs the OPZ key-state update through `F_8631`, and updates the ordinary queue/cursors through `F_8664`.
- Mono `M7F39` path calculates the per-instrument history base and tests only that first record in `F_885F`; if sustained, it clears that record's complete status byte and performs the mono-path OPZ update. It does not call the ordinary `F_8664` queue-compaction path here. Other mono-history scans are separate routines and are not folded into CC64.

The helper accepts a caller-bounded array of abstract two-byte records. It returns the indices of records whose status was cleared and whether ordinary queue maintenance is required. It does **not** emulate OPZ register writes, the firmware queue pointers/cursors, actual RAM addresses, or the mapping from live-instrument records to the C++ audio allocator. In particular, returned indices are record-relative identifiers, not ready-made OPZ key-off commands. The helper is not wired into audio or MIDI dispatch.

Tests cover multiple sustained entries in the ordinary range, the mono path's first-record-only behavior, preservation of pitch bytes and unrelated status bytes, no-transition cases, invalid inputs, and transactional failure when the output index buffer is too small.

Files: `src/tx81zsustainrelease.h`, `tests/tx81zsustainrelease_test.cpp`, and `tests/run_tx81zengine_tests.sh`. Commits: `9d2fcb1`, `04a8833`, `4f8893f`. Exact-head host validation for `4f8893fc938575eade80bb3df7b6e217e605cba9` must be checked before further code changes. Pi builds remain non-blocking. PR #2 remains draft and targets `DX11`.

## Sustain-path predicate audit correction — 2026-12-29

The previous subsection recorded an incorrect interpretation of the branch order. A second direct reread of the pinned assembly at `NOTE_START`, `NOTE_STOP`, and `F_885F` shows that the voice-byte test is reached when either Performance context is off, or Performance context is on with Assign off. The only branch that bypasses the voice-byte test is Performance context with Assign active.

Therefore the earlier claim that non-Performance Mono voices always use ordinary slots was wrong. The earlier C++ predicate requiring Performance context was also wrong. The corrected selector is `(!performanceContext || !assignMode) && monoMode != 0`; tests now expect Mono history for Mono voices outside Performance context, regardless of the Assign flag, and in Performance context when Assign is off. Performance Assign forces ordinary slots. The latest code and test corrections are commits `0a6e7be`, `14821ab`, and `f3f2897`; exact-head CI is pending.


## 2026-12-29 continuation: allocator selector regression and ordinary sustain-release trace

### Validation correction
- The previous selector correction itself was based on a mistaken branch-order reading. The current selector and test matrix have been corrected against `NOTE_START`, `NOTE_STOP`, and `F_885F`.
- `tests/tx81zengine_test.cpp` also contained an invalid-index assertion using index 1, which is a valid live-instrument slot; corrected it to use `CTX81ZEngine::LiveInstrumentCount`.
- `tests/tx81zalloccontext_test.cpp` now expects `MonoNoteHistory` for both non-Performance Mono Mode cases, regardless of Assign; Performance Assign is the case that forces `OrdinaryNoteSlots`.
- The invalid-index test correction remains commit `35cb119cedb61fb0f30fbb937e6372719311346b`. The selector correction and regression updates are commits `0a6e7be0107b0b0c9eba0fa59b9784f5c8e13a73`, `14821ab199058d872f0a7cc672c0fa102455fc06`, and `f3f2897a0fa0458807fcb07da02bc69acf7ad59d`.
- Earlier exact-head host workflow `52500165728` passed for the previous selector state; it does not validate the corrected branch predicate. The corrected selector and queue model are validated at code/test head `2b0ca490` by host PR workflow `52503316955` (SUCCESS).
- Pi builds remain non-blocking and are not being awaited. No physical TX81Z or Raspberry Pi validation is claimed.

### Ordinary sustain-release path: F_885F
Source: `raybellis/TX81Z` pinned commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`, routine `F_885F` (around source line 1223).

- `F_885F` receives the instrument number in B, saves it in `M00E0`, and compares requested sustain state `M0041[instrument].bit7` with applied engine state `M0049[instrument].bit7`.
- If there is no transition, it returns without touching note slots.
- On a transition to pedal-down (requested bit7 set while applied bit7 clear), it synchronizes the applied bit and does not scan/release existing slots.
- On pedal-up (requested bit7 clear while applied bit7 set), it selects the relevant release path, then synchronizes applied state with requested state.
- The path selector is:
  - If `M7772 & 0x04 == 0`, inspect the selected voice's VCED byte `$3F`.
  - If Performance context is active and `PFM_EDIT_ASSIGN != 0`, use ordinary `M7CE3` slots without inspecting the voice byte.
  - Otherwise inspect the voice byte. Zero (Poly) uses ordinary `M7CE3`; nonzero (Mono) uses `M7F39`.
  Thus Mono history is selected when the voice is Mono and either Performance context is off or Assign is off.
- In the ordinary path, `F_87CA` loads per-instrument queue/cursor state from `M7F09` and obtains the history start/end indexes from `M7EF1[instrument]` and `M7EF9[instrument]`. If the range is invalid/uninitialized (negative start or end), it installs an empty range using `M00E7` for both bounds.
- The scan begins at the start index and advances by one entry until it reaches the end index; the end is inclusive. Each ordinary slot is two bytes at `M7CE3 + 2*index`.
- Only slots whose second/status byte has bit0 set enter the release operation. For each such slot, firmware sends the OPZ key-off operation, clears the slot status byte, then calls `F_8631` and `F_8664`.
- `F_8631` clears the note's bit in the active-note bitmap `M00EF`, derives the OPZ voice/key operation from the instrument's `M7913` mapping, and sends it with the OPZ output handshake.
- `F_8664` removes the corresponding doubled slot identifier from the instrument's circular/ordered queue bounded by `M0077` and `M0079`. It compacts intervening entries as needed, updates the cursor pair `M00E3` / `M00E5`, writes the per-instrument cursor state back to `M7F09`, and marks the vacated queue position with `0xFF`.
- This is not equivalent to clearing every note-history record or deleting every sustained note in a flat array. Release must coordinate the two-byte slot status, OPZ key-off, active-note bitmap, queue order, queue cursors, and per-instrument saved cursor state.
- The mono path is separate: it addresses `M7F39 + instrument * (2*M006C)`, clears a matching sustained slot and performs OPZ key-off plus `F_8631`; it does not run the ordinary `F_8664` queue compaction in this routine.
- The C++ sustain state and pedal-up mask remain a routing/state model only. Do not wire it to the audio allocator until equivalent per-instrument slot records, queue ownership, and both release paths are represented and tested.

### Next implementation/research boundary
- Continue tracing initialization and mutation of `M7F09`, `M0077`, `M0079`, `M00E3`, and `M00E5`, including the queue insert/remove routines used by note start/stop.
- Establish exact relationship between ordinary slot index, OPZ voice index, `M00EF` bit, and queue entry encoding before implementing a software slot model.
- Keep the mono-history sustain release path distinct; its interaction with `F_8787` priority-note restoration and `F_8731` remains a separate unresolved item.


### Additional queue-insertion trace: NOTE_START / F_83C0
- The ordinary note-start path calls `F_87CA` to restore the per-instrument queue window and cursors before selecting a note slot.
- Once a slot is allocated, the slot index is retained in doubled form in `M0053`. The note-start path writes that doubled slot identifier at the current tail pointer `M00E5`.
- Tail advancement wraps from `M0079` to `M0077`; the resulting head/tail cursor pair `M00E3` / `M00E5` is saved in the instrument's `M7F09` record (first pointer at record offset 0, second at offset $10).
- `F_83C0` is also part of note-start bookkeeping: it updates the active-note bitmap `M00EF` for the selected slot and updates the OPZ/instrument mapping. Thus queue membership and active-note state are related but separate pieces of state.
- This confirms the ordinary queue is not just an unordered set: note start appends the doubled slot identifier at the tail, and `F_8664` removes a particular identifier while compacting the queue and updating both cursors. A faithful C++ implementation must preserve the instrument-local order and wraparound behavior.
- Remaining to prove: the full lifetime/initialization of the eight per-instrument `M7F09` records, all wraparound corner cases, and how the queue is reconciled when voice limits or allocation policy change.


### Queue partition and initialization trace: F_98A1
- `F_98A1` initializes the ordinary per-instrument queue windows from the eight entries in `M00F6` (the per-instrument MaxNotes counts prepared by the engine setup path).
- For each instrument with a nonzero count, `M7EF1[instrument]` is the prefix sum of preceding instruments' MaxNotes counts. For a zero-count instrument, the start marker is `0xFF`.
- `M7EF9[instrument]` is the inclusive final index: start + this instrument's MaxNotes count - 1. Empty instruments retain `0xFF`.
- In Performance Assign mode, firmware overrides instrument 0's window to cover the combined allocation range: start 0 through total MaxNotes across all eight instruments minus one. This is consistent with Assign using a shared ordinary slot pool rather than a per-part mono-history queue.
- For every instrument, the routine initializes both saved queue cursors in `M7F09` to `M00E7 + start`; when the start marker is invalid, it uses `M00E7` as the empty cursor base. The two pointers are stored at offsets 0 and $10 within the per-instrument cursor record.
- This makes the ordinary queue memory a contiguous partition of the note-slot range by MaxNotes allocation, with a special combined window for Assign. It also explains why the release scan uses an instrument-specific inclusive start/end pair.
- Before coding a software equivalent, verify the setup path that fills `M00F6`, the exact maximum total capacity, and pointer wrap behavior at the ends of the `M00E7` queue storage.



## Ordinary note-queue capacity and ring semantics — 2026-12-29

Pinned firmware source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `lo.asm` and `hi.asm`.

### MaxNotes budget

- `D_CLAMP_PCED` begins with `0x08` for each part's MaxNotes field, so a part's raw MaxNotes value is clamped to 0..8.
- `SET_PCED_RANGE` then sums the eight part MaxNotes fields. If the cumulative sum reaches 9 or more, it clears the current part's MaxNotes field. The accepted total therefore cannot exceed eight notes.
- In Performance context, `HI_CALL_0F` copies the eight MaxNotes fields from the PCED buffer. Outside Performance context it prepares either eight notes for instrument 0, or four notes each for instruments 0 and 1 when the firmware's two-live-instrument condition (`M7774 == 0x1A` and nonzero `M7788`) is active.
- This is the firmware's note-budget constraint, not the MiniTX81z emulator's separate four-chip/32-note audio capacity.

### Queue windows and cursor behavior

- `F_98A1` computes each instrument's queue-window start as the prefix sum of earlier MaxNotes counts. Its end is inclusive: start + count - 1. Empty instruments use `0xFF` for both bounds.
- In Performance Assign mode, instrument 0 receives the combined window from index 0 through total MaxNotes - 1.
- The per-instrument head and tail cursors are initialized to `M00E7 + start` and saved in `M7F09` at offsets 0 and `$10`.
- `NOTE_START` appends the doubled ordinary-slot identifier at the tail and wraps the tail from the window end to its start. When no free slot is available, it invalidates the queue head entry and advances the head before appending the replacement.
- `F_8664` removes an arbitrary doubled slot identifier. Removing the head advances the head cursor; removing a later item compacts subsequent entries toward the head (including across wraparound), clears the vacated tail cell, and retreats the tail cursor.
- The queue stores ordered slot identifiers. It is not an unordered set and is distinct from the two-byte `M7CE3` note/status records, the `M00EF` active-note bitmap, and OPZ key state.
- `F_993C` initializes `M7EE9[instrument]` to the doubled start index (`2 * M7EF1[instrument]`), or `0xFF` for an empty window. `NOTE_START` uses this independent round-robin cursor to choose its first candidate, scans the instrument's inclusive `M7EF1..M7EF9` slot range with wraparound, and treats a record as free only when both key-down status bit 1 and sustained status bit 0 are clear. If all allocated records are occupied, it reuses the queue head (oldest note), then advances `M7EE9` to the slot after the one just allocated, wrapping to the range start. The slot-search cursor and queue head/tail are separate state.

### Isolated C++ queue model

Added `src/tx81zfirmwarenotequeue.h` and `tests/tx81zfirmwarenotequeue_test.cpp`. `CTX81ZFirmwareNoteQueue` models a per-instrument ring window with the firmware's eight-note total budget, doubled slot identifiers, append, oldest-entry eviction, arbitrary removal/compaction, and wraparound. The test runner now compiles and runs this dedicated suite.

This is an explicit-count software abstraction of the firmware's pointer/sentinel queue. It does not emulate raw RAM addresses, the `M7CE3` slot allocator, OPZ writes, active-note bitmap updates, or live audio slots, and it is not wired into MIDI dispatch or audio allocation. Do not treat it as a complete firmware allocator.



## Latest host validation checkpoint — 2026-12-29

- Corrected allocator selector: `(!performanceContext || !assignMode) && monoMode != 0`. The Mono/Poly and Performance/Assign context matrix is covered by the selector and engine tests.
- Added `CTX81ZFirmwareNoteQueue` and `CTX81ZFirmwareSlotWindow`, with regression tests for queue wrap/compaction, round-robin slot scanning, sustained/key-down occupancy, and oldest-note replacement. Both suites are included in `tests/run_tx81zengine_tests.sh`.
- The first slot-window CI attempt at `42665fb` failed because `-Werror=extra` rejected an enum/`uint8_t` conditional expression. The explicit cast fix is in `6f5c917af429e212f75862bbc7e676f83b3b2407`.
- Code/test head `6f5c917af429e212f75862bbc7e676f83b3b2407` passed host PR workflow [52503946033](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52503946033). Every step passed, including the Engine tests step that runs the queue and slot-window suites, and the LLE wrapper tests.
- The documentation-only head `dfadd615b4105527e32143a01018dfd66e8a8ed1` passed PR host workflow [52504076947](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52504076947); all steps passed. Its push host run [52504073793](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52504073793) was queued at the time. The Build workflow [52504076918](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52504076918) was queued and is not being awaited.
- Later commits `8159f20adfd641197dc88501e304cfb329e1217e` and `e3037198bae8d36193de91538d3322cd4ec4a9bc` changed documentation only; the validated code/test head remains `6f5c917af429e212f75862bbc7e676f83b3b2407`. Push host run [52504140751](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52504140751) for the later documentation head was queued.
- PR #2 remains open and draft, targeting `DX11`. No merge or retarget was performed. No physical Raspberry Pi or TX81Z test is claimed.


## Ordinary slot search and OPZ ownership trace — 2026-12-29

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.

- The ordinary `M7CE3` table consists of eight two-byte note/status records (`M7CE3` through `M7CF2`); the firmware's reverse scan begins at `M7CF1` and steps by two for eight slots.
- The queue storage is eight bytes, `M00E7..M00EE`; `M00EF` immediately follows as the active-slot bitmap. Each bitmap bit corresponds to an ordinary slot index.
- `F_993C` initializes `M7EE9[instrument]` to twice the instrument's first slot index from `M7EF1`, or `0xFF` for an empty window. `NOTE_START` scans from this round-robin cursor through the inclusive slot window, wrapping at the end. It considers a slot free only when both status bit 1 (key-down) and bit 0 (sustain-latched) are clear. After selecting a slot, it advances `M7EE9` to the following slot, wrapping to the window start.
- When all slots in the window are occupied, `NOTE_START` takes the oldest doubled slot identifier from the queue head, invalidates that queue cell, advances the head, and reuses the identified slot. It then appends the replacement slot ID at the queue tail. In Performance Assign, the window for instrument 0 is the combined allocation range; the note-start scan count is derived from the combined end boundary rather than that part's individual MaxNotes field.
- `F_83C0` sets the corresponding bit in `M00EF` and performs OPZ key-on by writing `M7913[slot] | 0x40` to register `0x20 + slot`. `F_8631` clears the bitmap bit and performs key-off by writing `M7913[slot] & 0xBF` to the same register. `M7913` is per-slot OPZ register data; the queue, slot status, active bitmap and OPZ key state are distinct state layers.

### Isolated slot-window model

Added `src/tx81zfirmwareslotwindow.h` and `tests/tx81zfirmwareslotwindow_test.cpp`. The model reproduces the round-robin cursor, per-window status-bit scan, full-window oldest-note replacement, and the requirement that the selected victim be a live slot in the configured range. It composes with `CTX81ZFirmwareNoteQueue`, but deliberately leaves slot-record writes, status updates, `M00EF`, `M7913`, OPZ output and audio allocation to the caller. It is not wired into MIDI dispatch or the live engine.



## Ordinary Note Off and sustain-release lifecycle model — 2026-12-29

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`, routines `NOTE_STOP`, `F_85FA`, `F_8631`, `F_8664`, and ordinary branch of `F_885F`.

- `NOTE_STOP` scans the selected instrument's ordinary `M7CE3` window in ascending slot order. A record matches only when its note byte equals the incoming note, status bit 1 (key-down) is set, and `(M0058 XOR storedStatus) AND 0x7C == 0`. The first matching record is passed to `F_85FA`. MIDI channel is not part of the slot identity; it was already filtered upstream by the instrument mask.
- `F_85FA` consults the instrument's applied sustain bit in `M0049`. With sustain off, it clears the complete status byte, performs OPZ key-off, clears the corresponding `M00EF` active bit via `F_8631`, and removes the doubled slot ID from the ordered queue via `F_8664`. With sustain on, it sets status bit 0 and clears key-down bit 1; the slot, active bitmap bit, and queue entry remain allocated.
- Ordinary `F_885F` pedal-up scans the instrument's inclusive `M7EF1..M7EF9` range. Every record with status bit 0 set is keyed off, cleared, removed from the ordered queue, and removed from `M00EF`. This is the ordinary path only; the separate `M7F39` mono-history branch has different ownership and must not be conflated with it.
- Firmware queue removal is not a generic erase: `F_8664` removes the specific doubled slot ID while maintaining ordered head/tail cursors and compacting subsequent entries. The C++ queue model provides this operation.
- Full-window NOTE_START replacement reuses the oldest queue slot in place. It does not first clear the active bitmap bit or issue a separate key-off; the slot remains active while its voice data is replaced and key-on is reissued.

Added isolated `src/tx81zfirmwareordinaryslots.h` and `tests/tx81zfirmwareordinaryslots_test.cpp`. The model composes the slot-window and queue primitives to cover note-on, first-match Note Off, status-context matching, sustain-latched release, pedal-up cleanup, active bitmap transitions, and oldest-slot replacement. Sustain release stages queue removals before committing so an inconsistent queue cannot leave a partially released set. OPZ register writes, `M7913` slot mapping, IRQ/handshake timing, MIDI dispatch, and the live audio allocator remain external and unconnected.

### Validation
- Host PR workflow [52504919955](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52504919955) passed on commit `07bcb26ce003e13609a0464b95e53c2673335eb5`. The Engine tests step includes the new ordinary-slot lifecycle test via `tests/run_tx81zengine_tests.sh`.
- A follow-up transactional-release change is commit `1da530e52791c0dd9f8871e072e4aa9b41f7e7e1`; its exact-head host validation is pending.
- Pi builds are non-blocking and are not being awaited. No physical TX81Z or Raspberry Pi test is claimed.


## OPZ ordinary-slot write integration — 2026-12-29

- Host test run [52505222859](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52505222859) completed **successfully** on exact code/test head `ff5e3210027699e5fe512aaff46a4571d7c3414a`. This run includes `tx81zfirmwareopzkey_test.cpp` through `tests/run_tx81zengine_tests.sh`.
- The transactional ordinary sustain-release implementation in commit `1da530e52791c0dd9f8871e072e4aa9b41f7e7e` was validated by host workflow `52505094051`; the earlier pending wording is superseded.
- Follow-up implementation connects `CTX81ZFirmwareOrdinarySlots` to `CTX81ZFirmwareOPZKey` through `BuildKeyOnWrite` and `BuildKeyOffWrite`. The methods gate write construction on the slot's active-bitmap state and configured slot window, while taking the per-slot `M7913` register byte from the caller. This deliberately does not infer or generate `M7913`, perform OPZ I/O, or model handshake timing.
- Regression tests now verify active-slot Key On and inactive-slot Key Off register writes, address selection, bit encoding, and out-of-window/state rejection.
- Commits: `74615355b4cf39a904d7f9c5423026f89fb5d595` (ordinary-slot integration) and `7f4d4c388c6986aade1ab70fa175233c7e546367` (lifecycle tests).
- Exact-head host CI for the new integration is pending at the time of this entry; verify the run for the final documentation HEAD before claiming validation. Pi builds remain non-blocking and are not being awaited.
- Next: trace all firmware writes/initialization of `M7913[slot]` and the OPZ bus handshake before connecting this model to real register output or audio-slot ownership.


## M7913 slot-register source trace — 2026-12-29

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.

- The only direct RAM write to the `M7913` table in this source is in `F_9A41`. It selects the per-instrument voice parameter block using `VCED_PARAMS + M0074`, combines the low parameter byte with the adjacent parameter byte shifted left three bits, then ORs bit 7 when `M7933[slot]` bit 2 is set. The result is stored in `M7913[slot]` and immediately written to OPZ register `0x20 + slot`.
- `F_9306` and `F_9582` establish `M0074` as the 110-byte VCED voice-record offset for the current instrument. `M0076` is the global OPZ slot index; `F_9A41` increments it as it generates the register data for the instrument's allocated slots. The slot count comes from the instrument's `M00F6` MaxNotes allocation.
- `F_83C0` and `F_8631` later read the stored `M7913[slot]` byte and set/clear bit 6 for Key On/Key Off, using register address `0x20 + slot`. Thus `M7913` is not an arbitrary caller-provided voice value: it is cached per-slot OPZ register data generated from the assigned voice's `VCED_PARAMS` and per-slot `M7933` flag.
- `M7933` is also populated/updated by other firmware routines, including `F_95C4` and performance/voice refresh paths. Its bit-2 provenance and all refresh/invalidation paths still need a complete trace before the C++ model can derive `M7913` itself.
- The C++ integration intentionally continues to accept `M7913` as an explicit input. It must not calculate this byte from a decoded `CTX81ZVoice` until the exact `VCED_PARAMS` offsets, adjacent-byte packing, `M7933` semantics, and refresh ordering are independently mapped and tested.
- The ordinary-slot integration code/test commits are `74615355b4cf39a904d7f9c5423026f89fb5d595` and `7f4d4c388c6986aade1ab70fa175233c7e546367`. Exact final documentation HEAD `191bdbe577e4f0dd2ff90ed7cfcda5d63ce89ac5` passed host workflow [52505922954](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52505922954); all host groups passed, including Engine tests and LLE wrapper tests.
- Next: trace `M7933` bit-2 writers and the full `F_9A41` refresh call graph; only then consider a voice-derived `M7913` builder. Do not connect hardware OPZ output or live audio allocation yet.


## M7933 and M7913 byte derivation follow-up — 2026-12-29

Pinned firmware source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.

- `F_95C4` clears the slot cursor, loops all eight OPZ slots, resolves the owning performance part through `F_9A1C` / `M793B[slot]`, reads raw PCED part-record byte +9, shifts it left once, and stores the result in `M7933[slot]). The one special case is raw value 3, which becomes 7 rather than 6. The semantic label for PCED byte +9 is not yet established; do not name it or infer its musical meaning.
- `F_9A1C` resolves `PFM_EDIT_BUF + 12 * partIndex`; `M793B` is populated from each part's MaxNotes allocation, repeating the part index for each allocated slot. In non-performance context, later firmware initialization paths can overwrite `M7933` with fixed values (including 4, 2 or 7), so the performance PCED-derived path must not be generalized to every mode.
- In `F_9A41`, `M7913[slot]` is formed as the 8-bit result of `(VCED_PARAMS[voiceOffset+1] << 3) | VCED_PARAMS[voiceOffset]`, with bit 7 additionally set when `M7933[slot]` bit 2 is set. The routine stores this byte and writes it to OPZ register `0x20 + slot`. The adjacent parameter offsets are still represented as caller-supplied raw bytes; their decoded parameter names have not yet been established.
- `src/tx81zfirmwareopzkey.h` now has pure helpers for the exact `F_95C4` slot-flag transform and `F_9A41` M7913 byte packing. The tests cover every legal PCED byte +9 value (0..127), the special 3→7 case, and all 16,384 pairs of 7-bit adjacent VCED bytes with and without M7933 bit 2.
- Code/test commits: `9e9b544c82d6e2ae807018dad4f1025edf4793a8` and `80508f3ad7475db7279efd570aace54a719fe9c7`. Host validation for this new helper/test extension is pending; earlier exact-head host validations remain: [52505222859](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52505222859) passed helper tests, and [52505922954](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52505922954) passed ordinary-slot integration and the prior helper suite.
- Next: map the actual PCED byte +9 and the two `VCED_PARAMS` offsets to documented TX81Z parameters, and audit all paths that refresh `M7933` / `M7913`. Do not infer these offsets from DX7 layouts or wire the derived byte into live hardware output before the mapping is verified.


## Named OPZ register source fields — 2026-12-29

The earlier note that the PCED and VCED fields were semantically unresolved is superseded by this source cross-check:

- Independent TX81Z parameter map in `mgregory22/tx81z-programmer/src/tx81z.h` identifies VCED byte 52 as Algorithm and byte 53 as Feedback; `rec/ufor/ufor/tx81z.py` independently decodes the same offsets. The existing `CTX81ZVoice::GetAlgorithm()` and `GetFeedback()` accessors read those values from packed native VMEM byte 40.
- `TX81ZPerformance::TPart::OutputAssign` maps to raw PCED part byte +9. This is independently identified by the parameter map as `TX81Z_PCED_INST1_OUT_ASSIGN` and by the local PCED model. Its legal range is 0..3.
- `F_95C4` therefore transforms Output Assign into per-slot `M7933` flags as `outputAssign << 1`, with the firmware's special 3→7 case. The special value means bit 2 is set for Output Assign 2 and 3.
- `F_9A41` builds `M7913` from `(Feedback << 3) | Algorithm`, then sets bit 7 when the associated slot's `M7933` bit 2 is set. The helper now exposes semantic APIs `BuildSlotFlagsFromOutputAssign`, `BuildM7913Value(algorithm, feedback, ...)`, and a typed `BuildM7913Value(const CTX81ZVoice&, ...)` overload.
- Regression tests cover Output Assign values 0..3 and the full Algorithm/Feedback 8×8 domain, including the typed voice overload and output-routing bit. The implementation still does not select which voice belongs to a given physical OPZ slot; that requires the complete `M793B` slot-to-performance-part mapping and refresh lifecycle.
- Source/test commits: `d27631a6ebbcd82a13361d0e1cf00cd0e60c7606` and `dbf6bc6e796108e9d91ef0a43d93b16840d729fd`. Exact-head host workflow is running; record its final result before calling this extension validated.
- External cross-check references are research aids only; firmware behavior remains anchored to the pinned `raybellis/TX81Z` source. No external code has been copied.
- Next: model `M793B` slot ownership from the `M00F6` allocation counts and `F_95C4/F_9A1C`, then build an explicit per-slot register-data refresh plan. Preserve the distinction between performance Output Assign and the separate single-mode `M7933` initialization paths.


## Performance part-to-OPZ slot refresh model — 2026-12-29

Pinned firmware routines: `HI_CALL_0F`, `F_95C4`, `F_9A1C`, `F_9306`, `F_9A41` in `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.

- `HI_CALL_0F` initializes the eight-byte `M793B` map by repeating each performance part index according to its `M00F6` MaxNotes count, in part order. The table ends at `M7943`; the physical firmware map has eight OPZ slots.
- `F_9A1C` reads `M793B[slot]`; a negative/unallocated entry resolves to performance part zero for the `M7933` slot-flag calculation.
- `F_95C4` computes `M7933[slot]` for all eight physical slots from the mapped part's PCED Output Assign (byte +9). Consequently unallocated slots inherit part zero's flags.
- `F_9306` iterates performance parts in order, accumulating each part's 110-byte live VCED record offset and using MaxNotes as the number of slots to refresh. `F_9A41` writes one `M7913` byte per allocated slot. Unallocated slots are not included in that refresh.
- Added pure helpers to `src/tx81zfirmwareopzkey.h`: `BuildPerformanceSlotPartMap`, `BuildPerformanceSlotFlags`, and `BuildPerformanceSlotRegisterData`. The register-data builder returns a valid-slot bitmask and stages all output before committing; it rejects missing voices, invalid Output Assign values, and allocation totals exceeding the eight-slot hardware map.
- Tests exercise a mixed part allocation, sparse allocation with part-zero fallback flags, all allocated slot voice/register derivations, and invalid/transactional cases. These are data-model tests only; no OPZ bus I/O or timing is involved.
- Source commit `cc787d2b42f2b9011cbbc5e913b7145ceaa01714`, pointer-validation commit `d490796c7938e60c8e92650fbc24abff3eeacec5`, and regression commit `f5dba44b3811723f2227360c569b85bec898248d`. Exact-head host validation is pending.
- Earlier helper test runner correction: `tests/run_tx81zengine_tests.sh` now links `tx81zvoice.cpp` and `tx81zvoiceext.cpp` for the typed voice overload. Commit `cbf625fd6d94839250bb3b97508c91b3f0206af8` passed host workflow [52508648922](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52508648922).
- Important boundary: the eight-slot hardware mapping is not the emulator's general polyphony allocator. Do not silently equate this firmware-specific map with the application's shared audio voice pool. Single-mode `M7933` initialization remains separate from the performance Output Assign path.
- Next: validate the new mapping at exact head, then trace `M793B` rebuild call sites and the live VCED refresh ordering across mode/voice/performance changes. Only after that should a higher-level engine refresh plan consume these pure helpers.


## OPZ refresh call-site and typed PCED integration — 2026-12-29

- Firmware call-site trace:
  - Startup in performance context calls `LOAD_INSTRUMENTS`, `SET_ALL_RANGES`, then `F_91FE`.
  - `F_B805` performs the same live-instrument reload and range rebuild before `HI_CALL_00/01`, `F_91FE`, `HI_CALL_15/16`. It is reached from performance-edit paths including `C_C14B` and `C_C16C`.
  - `F_91FE` / `HI_CALL_05` rebuild the per-slot map via `HI_CALL_0F` and execute the full per-instrument OPZ parameter refresh, including `F_9A41`.
  - `C_C146` and the incoming MIDI pan/output-assignment path call `F_95E5` when Output Assign changes. `F_95E5` recomputes `M7933`, refreshes `M7913` with `F_9A41`, then updates associated operator registers.
  - `C_C187` calls `F_9A41` directly for the relevant voice parameter edit, without rebuilding the performance part map; this is consistent with Algorithm/Feedback changing while part allocation and Output Assign remain stable.
  - `F_D8BB` rebuilds `M793B` through `HI_CALL_0F` before its additional hardware refresh routines.
- Added typed overload `BuildPerformanceSlotRegisterData(const CTX81ZPerformance&, ...)`; it reads each PCED part's `MaxNotes` and `OutputAssign` directly, then delegates to the staged eight-slot builder. This keeps the mapping tied to the application PCED model rather than duplicated caller arrays.
- Test runner now links `tx81zperformance.cpp` alongside voice sources for the typed PCED test. Typed and raw builders are compared using the same mixed allocation. Sparse allocation confirms that unallocated slots inherit part-zero M7933 flags but are not in the M7913 refresh mask.
- Typed implementation commit `69fc648183366cd07dd31488723c5a05acb63d29`, typed test commit `146fe69df67ad051259c7cb0f6995870c23988de`, runner commit `94bec9ea871b44056e218228ce459d45dc2b32e0`. Exact-head host validation is pending.
- The firmware call-site trace does not authorize connecting this builder to the current engine refresh path yet: the app must preserve the order of live voice reload, PCED allocation map rebuild, and OPZ parameter refresh, and must maintain a clear distinction between performance and single-mode slot flags.


## Single-mode M7933 flags and complete mode-specific slot-data builder — 2026-12-29

- A full writer/read audit of `M7933` in pinned `hi.asm` found one performance-derived writer, `F_95C4`, followed by an explicit non-performance override in `HI_CALL_0F`. This is why Output Assign must not be used as the source for single-mode flags.
- Exact non-performance override in `HI_CALL_0F`: if `M7774 == 0x1A` and `M7788 != 0`, physical slots 0..3 receive `M7933=2` and slots 4..7 receive `M7933=4`; otherwise all eight slots receive `M7933=7`. The C++ helper exposes this condition as `BuildSingleModeSlotFlags(twoInstrumentEditor,...)`.
- Added `BuildSlotRegisterData`, a mode-neutral builder that combines the firmware `M00F6` allocation map, supplied per-instrument live voice objects, and mode-specific per-slot flags. `BuildSingleModeSlotRegisterData` applies the single-mode flag rules and then uses the common builder. Performance-specific builders continue to derive flags from PCED Output Assign and preserve part-zero fallback for unallocated slots.
- Regression tests verify both single-mode flag patterns, per-slot M7913 values for a two-instrument 4+4 allocation, and the all-7 normal single-mode path. This keeps mode-specific M7933 semantics separate while sharing only the common slot-to-instrument mapping and register packing.
- Implementation commit `be0f69b40a8832734a9fa7d7e59a1bb7e59dcbca`; tests commit `b3222b47f48f1ba94863e98d063a9864a95bf365`. Exact-head host validation is pending.
- Refresh-order conclusion: `LOAD_INSTRUMENTS` is the voice-record refresh; `HI_CALL_0F` rebuilds slot ownership and mode flags; `F_9A41` derives/writes the cached per-slot Algorithm/Feedback/output-routing byte; mode-specific OPZ parameter routines then refresh the remaining operator registers. A voice-parameter edit can call `F_9A41` without rebuilding the map, while allocation/voice-target changes use the full reload path.
- No hardware writes have been connected to these builders. The caller must still select the correct firmware mode, refresh live voices before building register data, and execute OPZ writes using the hardware's required wait/interrupt handshake.


## Atomic performance OPZ refresh coordinator — 2026-12-29

- Added `CTX81ZEngine::RefreshPerformanceOPZRegisterData(registerValues, validMask)`.
- This method takes the engine lock once, resolves all eight current PCED voice targets into staged decoded live-voice candidates (same all-eight rule as `LOAD_INSTRUMENTS`), and derives the performance slot map plus Output Assign/M7913 values from that same locked `m_CurrentPerformance` snapshot.
- Only after every voice target and the pure OPZ register-data builder succeeds does it commit the eight live voice objects and the caller's eight register bytes/valid-slot mask. Any unresolved voice target or invalid output pointer leaves both the existing live store and caller output untouched.
- This closes the ordering gap between separate `RefreshLiveInstrumentVoicesFromPerformance()` and OPZ data-builder calls: callers needing a coherent firmware refresh can use the combined API. The original voice-only refresh remains available for paths that do not need OPZ register data.
- This method does not perform OPZ writes, does not mutate the emulator's 32-channel audio allocator, and does not claim to implement the bus handshake. It produces a firmware-specific eight-slot data snapshot only.
- Test covers a mixed 2+3+3 MaxNotes allocation, Output Assign values 0/2/3, all eight generated register bytes, and transactional failure when one of the eight PCED voice targets is invalid.
- Commits: header `e7d8d578e17eb122f656c906af44b77d1263df4f`, implementation `a6e0094cf795344258e3c510333c401e3bc1240a`, regression `3de0031310cb15fca1223af916e6f72aa68259e4`. Exact-head host validation is pending.


### Atomic coordinator validation result

The atomic performance OPZ refresh implementation and its regression tests passed the exact code/test commit `3de0031310cb15fca1223af916e6f72aa68259e4` in host push workflow [52509995564](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52509995564). All host steps passed, including SysEx parser, voice/edit-buffer, extended voice, performance, OPZ driver, engine, and LLE wrapper tests. No Pi build was awaited. The documentation-only commits above this tested code head do not alter implementation.


## Atomic single-mode OPZ refresh path — 2026-12-29

- Refactored the performance-only coordinator into the shared private `RefreshFirmwareOPZRegisterDataUnlocked` path. Both public mode-specific APIs hold the engine lock across all eight voice-target resolutions, slot-data construction and commit.
- `RefreshPerformanceOPZRegisterData` derives slot flags from PCED Output Assign.
- `RefreshSingleModeOPZRegisterData(twoInstrumentEditor,...)` derives flags from the caller-supplied firmware UI-state predicate, corresponding to `M7774 == 0x1A && M7788 != 0`; it never reads PCED Output Assign for single mode.
- Both modes share the eight-instrument `MaxNotes` allocation map and live-voice target resolution, and both commit the voice store and register snapshot only after complete success.
- Regression tests exercise both two-instrument editor flag regions (slots 0..3 vs 4..7), normal single-mode all-7 flags, invalid output pointers, and the existing transactional invalid-target case.
- Commits: header `45b64674bb0c0dcb0734419651112b55d53bf83a`, implementation `74ed17e4c31218472c8dc2cc2bc153b04cc32ae3`, regression `344990591dfe956ba886bc3727619af505b2685b`. Exact-head host validation is pending.
- The boolean is intentionally an explicit input: the software model has not yet derived the exact firmware UI-state values `M7774/M7788` from application state, so callers must not infer it from a generic "two voices" flag.


### Eight-slot boundary regression

During review before final validation, corrected the coordinator's output-copy loop to use `CTX81ZFirmwareOPZKey::SlotCount` (8), not `CTX81ZEngine::SlotCount` (32). The latter is the unrelated emulator audio pool size and would overrun the firmware result buffer. Added a guard-byte regression test around the eight-byte output array. This is an important enforced boundary between the firmware's physical eight-slot OPZ map and the software engine's 32 audio channels. Final exact-head workflow is pending.


## Correction: single-mode M00F6 source is firmware editor state, not PCED MaxNotes — 2026-12-29

A follow-up reread of pinned `hi.asm` around `HI_CALL_0F` corrected the first single-mode coordinator draft. The earlier statement that both modes share the PCED MaxNotes map is superseded.

- In Performance context (`M7772 & 0x04 != 0)), `HI_CALL_0F` calls `COPY_NOTE_LIMITS`, which derives `M00F6` from the performance part note limits.
- Outside Performance context, `HI_CALL_0F` constructs `M00F6` directly from the firmware editor state:
  - ordinary single mode: `M00F6[0] = 8`, all other instruments zero;
  - two-instrument editor (`M7774 == 0x1A && M7788 != 0`): `M00F6[0] = 4`, `M00F6[1] = 4`, all others zero.
- The subsequent `M793B` build repeats instrument index 0 eight times, or indices 0 and 1 four times each. It does not consult PCED part MaxNotes in this mode.
- Corrected `RefreshSingleModeOPZRegisterData` to use those exact 8 or 4+4 allocations and the already-loaded live instrument voice objects 0/1. It does not reload live voices from PCED targets. The caller still supplies the exact editor-state predicate; it is not inferred from an unrelated app flag.
- Tests now use distinct algorithm/feedback values for live instruments 0 and 1, verify 8×instrument-0 and 4+4 slot data, and prove single-mode refresh still works when a PCED voice target is invalid (whereas the performance coordinator correctly fails).
- Corrective implementation commit `adbdf11e6d029b37091afa5224cb59f063093697`; tests `07b05c6e4e8335df8d7c7dc019ca98f8e78be620` and `b37c85d5158971d5065a9baff327c0822996e354`. Exact-head host validation pending.


## TX81Z OPZ bus handshake protocol reference — 2026-12-29

Pinned firmware sources: `inc/macros.asm`, `inc/hw.asm`, `hi.asm`, all at `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.

- OPZ address/data ports are `$2000` / `$2001`.
- `OPZ_POLL` repeatedly tests `OPZ_DATA` bit 7 and waits while busy remains set.
- `OPZ_OUT_A` writes B to `OPZ_ADDRESS`, executes `SPIN4` (macro comment: 4 cycles), then writes A to `OPZ_DATA`.
- `OPZ_WAIT` is exactly `OPZ_POLL`.
- `F_9A41` (cached M7913 refresh) performs `SEI; OPZ_WAIT; OPZ_OUT_A; CLI`.
- `F_83C0` (Key On) disables IRQ1 at entry, then performs `SEI; SPIN3; OPZ_POLL; OPZ_OUT_A; CLI`. IRQ1 restoration is owned by the surrounding caller path, not this routine.
- `F_8631` (Key Off) disables IRQ1 at entry, performs the same 3-cycle pre-poll plus busy-poll/write while CPU interrupts are masked, then executes `CLI` and explicitly re-enables IRQ1 before return.
- Added header-only protocol descriptor `src/tx81zfirmwareopzbus.h` and regression test `tests/tx81zfirmwareopzbus_test.cpp`. It describes the distinct per-operation requirements; it performs no I/O and does not replace the existing register sink.
- Current `CTX81ZOPZDriver::Write` delegates directly to `CTX81ZRegisterSink::WriteRegister`; it does not itself model the original TX81Z busy poll, timing, or IRQ masking. Do not claim hardware-equivalent bus timing until a dedicated Raspberry Pi OPZ adapter implements these requirements and is verified on hardware.
- Commits: protocol `4237a8ad440ea45947242288a438dab6da427b65`, tests `423aa744c56f2c1234d727fc8cf20014bdfa0368`, runner `1f0712a3aa87b6b05c5690e8329a9833af705e6a`, runner formatting correction `4d41004246d0aef57019f887f0f48396827c0a07`. Exact-head host validation pending.


### Ordered OPZ bus transaction planner — 2026-12-29

- Extended `CTX81ZFirmwareOPZBus` with a pure `BuildWriteSequence` API. It emits ordered operations for a future Pi hardware adapter without touching registers or GPIO.
- Refresh-register sequence: CPU IRQ mask → busy poll → address write → 4-cycle delay → data write → CPU IRQ restore.
- Key On sequence: IRQ1 disable → CPU IRQ mask → 3-cycle pre-poll delay → busy poll → address write → 4-cycle delay → data write → CPU IRQ restore. IRQ1 restoration remains with the caller, matching the firmware routine's ownership.
- Key Off sequence: same as Key On, then CPU IRQ restore followed by IRQ1 enable, matching `F_8631`.
- Sequence includes the busy mask (`0x80`) and exact OPZ ports (`0x2000`, `0x2001`). It rejects invalid operation kinds, null outputs, and insufficient capacity without partially writing the caller's operation array.
- Regression tests assert every operation and payload in all three sequences and test undersized buffers and invalid inputs.
- This remains a pure timing/ordering plan. It is not wired into `CTX81ZOPZDriver` because that class programs the software YM2414 register abstraction; conflating that with the original firmware's physical OPZ bus would be incorrect.
- Commits: planner `e52164adc300568ce0615b17abe1c5e812ab3986`, tests `9abc7ef43acd389055b1563a5f39ed405dfe3a9c`. Exact-head host validation pending.


## Continuation checkpoint — OPZ bus planner validation and failure atomicity (2026-12-29)

- Branch at start of this checkpoint: `17e5b5feb1f3214404e6e00925eba9a53c703dff`.
- Exact-head host workflow [52511494826](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52511494826): **success**. It validates the branch head before the additional test-only commit in this checkpoint.
- The preceding planner workflow [52511436125](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52511436125) also completed successfully, but its tested SHA was `e52164adc300568ce0615b17abe1c5e812ab3986`, not the later branch head.
- Added regression assertions in `tests/tx81zfirmwareopzbus_test.cpp` proving that an insufficient operation-buffer capacity leaves both the caller's operation array and operation-count output unchanged. Invalid operation kinds are also checked for output preservation.
- This is a test-hardening change only; no OPZ bus timing or firmware behaviour was changed.
- New test commit: `0809f59c14da4118842601ddb8e07c6102aedd20`. A fresh host workflow for this commit must pass before this exact head is considered validated.
- `CTX81ZFirmwareOPZBus` remains a pure transaction planner. It does not poll hardware, write GPIO/register ports, manage IRQ1, or implement a timeout. A future adapter must define bounded busy-poll failure behaviour and preserve the firmware's caller-owned IRQ1 restoration on the Key On path.
- Do not infer hardware correctness from host tests. Physical TX81Z/Pi validation remains outstanding.


## Mono note-release priority result API — 2026-12-29

- Extended the isolated `CTX81ZMonoNoteHistory::NoteOff` helper with an optional `TReleaseResult` output. On a successful release it reports the priority note before and after the release, whether a priority note remains, and whether the selected priority pitch changed.
- The result is staged and copied to the caller only after a matching note is found and the release is applied. Invalid notes and unmatched Note Off messages leave the caller's result object untouched; regression tests verify this failure-atomicity property.
- Tests cover releasing a non-priority note (priority remains unchanged) and releasing the final priority note (no priority remains and the priority changed).
- This is an allocator-facing decision aid only. It does not issue Key Off/Key On, mutate audio slots, or claim to implement firmware's complete `F_8731` restore sequence. Sustain remains the documented simplified placeholder, and the history class remains isolated from MIDI dispatch and the engine.
- Commits: API `f9b9861e5dfe7164989ee71a5e8216de64f14af1`; tests `0908672a950e59bf57bece80854be9ada8856a72`. Exact-head host validation is pending.
- The current TX81Z host-test workflow for the preceding OPZ planner head `12d1046c47a4901afb52b8c86cb5166a40408522` passed (workflow [52512323472](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52512323472)); the PR-triggered host run [52512329550](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52512329550) also passed. The separate PR build workflow [52512329575](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52512329575) was still in progress at the last check and is not a host-test substitute.
- No Pi or physical TX81Z test is claimed. PR #2 remains open/draft on base `DX11`; do not merge or retarget without explicit approval.


## Firmware note-queue reference-model stress tests — 2026-12-29

- Added a deterministic reference-model stress test to `tests/tx81zfirmwarenotequeue_test.cpp`.
- For every supported queue capacity (1 through 8), the test runs 5,000 deterministic pseudo-random Append, EvictOldest, Remove, and GetAt operations against a simple linear-array oracle. After every operation it compares return values, logical ordering, count, capacity, empty/full state, and every readable queue entry.
- This specifically exercises ring wrap-around and compaction combinations beyond the hand-authored examples, while keeping the oracle independent of the circular-buffer implementation.
- Test commit: `0651206641bbf699a015a370a328742120be868c`. Exact-head host validation is pending.
- The preceding mono note-release API/test head `fb534f0e3d7e9d0e7eb70539a7e3ca2932a2eb75` passed host workflow [52513232623](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52513232623).
- No production queue code changed. This verifies the current queue model's ordering operations; it does not validate the original hardware queue implementation against a physical TX81Z or connect the model to the audio allocator.
- PR #2 remains open/draft on base `DX11`; no merge or retarget action taken.


### Validation and follow-on queue hardening — 2026-12-29

- The deterministic note-queue reference-model stress test passed on exact code/documentation head `ef6b013d82f71976cd7eff0f2bfb8f1242fbc196` in host workflow [52514827321](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52514827321): **success**. The duplicate host run [52514834807](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52514834807) and platform build [52514834985](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52514834985) were still in progress at the time of this checkpoint; the host success is sufficient to validate the host test suite. Do not infer build success from it.
- Continued with a focused negative-path regression: failed `EvictOldest(nullptr)`, out-of-range/null-output `GetAt`, and invalid/missing `Remove` calls must leave the queue contents, count, and order unchanged. Added in `tests/tx81zfirmwarenotequeue_test.cpp`.
- Follow-on test commit: `daf475e544d63fc6c77a4f836fb99c18eea24bdf`. Fresh exact-head host validation is required.
- No production queue code changed. PR #2 remains open/draft on base `DX11`; no merge or retarget action taken.


### Invalid note-queue reconfiguration atomicity — 2026-12-29

- Added a regression that populates a four-entry queue, then calls `Configure(MaxTotalNotes + 1)`.
- The test verifies that the rejected configuration preserves the previous capacity, count, and logical entry order rather than clearing or partially resetting active queue state.
- This codifies the current implementation's failure-atomic contract for invalid capacity requests. It does not change production queue code or assert anything about the firmware's hardware queue beyond the model contract.
- Test commit: `5e727e8b24632996d6d5f8c744cf0e6087ee72b6`. A fresh exact-head host workflow is required before this test is considered validated.


### Firmware note-queue slot-ID bounds and reconfiguration failure atomicity — 2026-12-29

- The queue stores doubled identifiers for the eight ordinary firmware slots. The valid even identifier range is therefore 0..14; accepting any other even byte would let the model represent a slot that does not exist in the firmware's eight-slot domain.
- Tightened `Append` and `Remove` to reject even identifiers above 14. The check is in addition to the existing odd-ID, empty-sentinel, duplicate, capacity, and membership checks.
- Added regression cases proving that slot ID 16 is rejected by both Append and Remove, while the existing valid 0..14 cases remain covered.
- Added a separate populated-queue test proving that `Configure(MaxTotalNotes + 1)` fails without changing the queue's configured capacity, count, or order.
- No hardware queue or audio allocator integration was added. This change constrains the pure firmware queue model to its eight-slot identifier domain.
- Commits: invalid-reconfiguration test `5e727e8b24632996d6d5f8c744cf0e6087ee72b6`; clarification `86712acb1455c52806c2c9bfceb661a2ece43ec4`; slot-range implementation `30c8c61b21963c66bb4568b69b70c90e7da9a946`; slot-range tests `6e3fdf5acc66b8b14131d925a98ef3b98aebb8a3`. Exact-head host validation is required.


### Validation result — slot-ID bounds and invalid reconfiguration — 2026-12-29

- Host workflow [52515982567](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52515982567): **success**. The host-test job completed with no failed steps. It was a pull-request workflow whose PR head was `2c17bac4603fd073027d7c342dc776266d542a0e`; the workflow's merge ref SHA was `6e3fdf5acc66b8b14131d925a98ef3b98aebb8a3`.
- Platform build workflow [52515982771](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52515982771): **success**. Both 64-bit and 32-bit kernel jobs and the artifact-combination job completed successfully. The 64-bit job includes the Raspberry Pi 4 build step.
- This confirms CI compilation and host regression coverage for the PR head. It is not a physical Pi boot/audio test and does not validate the OPZ bus against a real TX81Z.


### Exhaustive note-queue slot-ID domain test — 2026-12-29

- Added a byte-domain regression over all 256 possible slot identifiers.
- The only accepted identifiers are the eight even doubled-slot values 0 through 14. Every other byte is tested against both `Append` and `Remove`, with the queue required to remain empty after each rejected operation.
- The test then appends all eight valid identifiers and verifies the queue reaches its full state.
- This is test-only hardening; it does not change the queue implementation or claim hardware/audio integration.
- Test commit: `f3c3e42741ce8e8ff6b33f20923a36e287004ed5`. Exact-head host and platform CI must complete before validation is claimed.


## Sustain-release failure-atomicity regression — 2026-12-29

- Extended `tests/tx81zsustainrelease_test.cpp` to verify that an insufficient released-index buffer leaves all caller-owned outputs unchanged: every supplied index entry and the `TResult` fields retain their sentinels.
- The test also verifies that invalid result pointers, invalid path values, and a null records pointer do not alter the records or outputs.
- Test commit: `2a78c0dff36b356bb34f83522a995ec0dda9a1a6`.
- This is test-only hardening of the existing failure-atomic contract. No sustain-release implementation or audio-slot behaviour changed.
- Exact-head host test and platform build are required before this checkpoint is marked validated.
- Previous branch head `5bc6cd9df11fd9730da690daf654d6096545c6d2` passed host tests (runs [52517494937](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52517494937), [52517491927](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52517491927)) and platform build [52517495035](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52517495035). These do not include the new sustain-release test assertions.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.



## Sustain CC64 full-domain regression — 2026-12-29

- Extended `tests/tx81zsustain_test.cpp` with a model-based sweep of all 128 valid MIDI CC64 values from both initial pedal states.
- The expected transition is derived independently from the documented 0x40 threshold and prior applied state; each input checks requested state, applied state, and whether a transition should be emitted.
- The test also sweeps every out-of-domain byte value (128..255) and verifies `InvalidValue` leaves both state latches unchanged.
- Test commits: initial test `691152afb07d202477f145efd617df096cab3215`; follow-up source-format correction `9ff8493d653328301d3d3bdf3b636fafe952280f`. The final test source contains a normal statement line break; no production implementation changed.
- Exact-head host validation and platform build are pending.
- Prior sustain-release test commit `2a78c0dff36b356bb34f83522a995ec0dda9a1a6` passed host workflow [52519188046](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519188046). Its platform build [52519187967](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519187967) was still in progress at the time of this entry.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.



## Mono note-history status-context exhaustive regression — 2026-12-29

- Added `TestCompleteStatusContextComparison()` to `tests/tx81zmonohistory_test.cpp`.
- The test sweeps all 16,384 ordered pairs of valid 7-bit Note On/Note Off status contexts and independently checks the firmware comparison rule `((onContext ^ offContext) & 0x7C) == 0`.
- It also checks that status contexts with bit 7 set are rejected without adding or removing history entries.
- Test commit: `596d0e7ce42b2f36606fc49ea16710d8706ee388`.
- This is test-only coverage; mono priority, note history, sustain policy, and audio allocation implementation are unchanged.
- Exact-head host tests and platform build are pending.
- Previous code commit `9ff8493d653328301d3d3bdf3b636fafe952280f` passed host tests [52519394280](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519394280) and [52519404627](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519404627). Its platform build [52519404611](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519404611) remained in progress when this checkpoint was written.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.



## Mono duplicate-pitch release ordering regression — 2026-12-29

- Added `TestDuplicatePitchReleaseOrdering()` to `tests/tx81zmonohistory_test.cpp`.
- Three simultaneous instances of the same pitch are inserted, including two Note On status contexts equivalent under the firmware's 0x7C mask and one distinct context.
- The test verifies Note Off consumes the oldest matching key-down entry, skips an intervening different status class, and leaves the remaining entries intact in order.
- Test commit: `8b69565682a088664daa4dc372563cea15814acd`.
- Test-only change; no note-history implementation or allocator wiring changed. Exact-head host tests and platform build are pending.
- The immediately preceding exhaustive status-context test passed on commit `596d0e7ce42b2f36606fc49ea16710d8706ee388`, host run [52519763987](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519763987). Its platform build [52519763947](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52519763947) is still in progress.
- Earlier Pi 4 build jobs for commits `2a78c0dff36b356bb34f83522a995ec0dda9a1a6`, `9ff8493d653328301d3d3bdf3b636fafe952280f`, and `0375692f12310bc1f29b6e3f26a411f17ca4dbb5` have remained in progress unusually long; their status is tracked separately and no success is claimed.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.



## Resume addendum — sustain status-byte coverage (2026-12-29)

- Added `TestCompleteStatusByteDomain()` to `tests/tx81zsustainrelease_test.cpp`.
- The ordinary-note-slot path is exercised over all 256 possible status bytes in one bounded 256-record input. It verifies the low sustained bit alone selects records, all selected status bytes are cleared completely, note bytes remain unchanged, and returned indices are complete and ordered.
- The mono-history path is exercised for every possible first-record status byte. It verifies only the first record is considered, later records remain unchanged, and unrelated status bits do not affect the sustained-bit test.
- Code/test commit: `84c6a7831493b8f96c6f1b38e858f325d6d084d7`.
- Host test run `52520546941` was queued at the time of this checkpoint; do not claim it passed until checked.
- No production code changed. This is isolated record-model coverage; it does not establish complete firmware sustain or audio-slot behavior.
- Latest platform build observed before this test-only commit: `52519900949`, still in progress; 32-bit Pi 1/2 completed successfully and 64-bit Pi 4/5 completed successfully, while Pi 3 64-bit was still running. The branch-head build `52519918530` was also in progress. Neither is a full matrix pass yet.
- Branch head at this checkpoint: `84c6a7831493b8f96c6f1b38e858f325d6d084d7`.
- PR #2 remains open and draft, base `DX11`; no PR state or target change.

### Sustain status-byte test harness correction

- First CI attempt for the new exhaustive test failed at compile time, not due to a test assertion: `TestCompleteStatusByteDomain()` was defined but not called, and `-Werror=unused-function` correctly rejected it.
- Corrected the test entry point in commit `924d55f40b4e8e2138dce3d8f542d2a69ddf7dc0` by invoking the exhaustive test from `main()`.
- The failing run was `52520554632` (and duplicate PR attempt `52520546941`); all earlier test groups passed, and the engine-test step failed only on the unused static test function warning.
- Fresh host runs for the corrected commit: `52520661081` was in progress and `52520668361` queued at last inspection. Platform build for the corrected commit: `52520668305` queued. Check these exact-SHA runs before claiming validation.
- An earlier platform build `52519900949` completed successfully on commit `8b69565682a088664daa4dc372563cea15814acd`; this predates the sustain status-byte test addition and does not validate the new test.
- No production code changed. PR #2 remains open/draft with base `DX11`.

### Sustain status-byte regression validation result

- Corrected code/test commit `924d55f40b4e8e2138dce3d8f542d2a69ddf7dc0` passed the full host-test workflow: run `52520661081` (SUCCESS).
- This includes SysEx, voice/edit-buffer, extended voice, performance, OPZ register-driver, engine, mono-history, sustain-state, and sustain-release test groups.
- The separate host attempt `52520668361` and Pi build `52520668305` were still in progress at the latest poll; do not treat the platform matrix as passed yet.
- Documentation checkpoint follows in commit `f124abb78336ec97172f4142697e997f1d3da21d`; no source behavior changed after the tested code commit.
- Next action: poll Pi build `52520668305`; after completion, continue with the next isolated correctness audit. Preserve the test-only scope and keep PR #2 open/draft on `DX11`.

### Exhaustive mono direction/pivot regression (2026-12-29)

- Audited the current replacement logic against the later direct-reread correction in this document. The earlier preliminary note that described opposite-extreme replacement was superseded: `F_84EB` selects the same directional extreme as `F_8787` (highest in ascending mode, lowest in descending mode). The current `FindExtreme(m_Ascending)` replacement choice is consistent with that corrected trace; no production change was warranted.
- Added `TestExhaustiveDirectionAndPivotTransitions()` to `tests/tx81zmonohistory_test.cpp`. It exhausts all 128 × 128 initial note pairs and all 128 third-note values (2,097,152 event triplets), checking direction initialization, equality handling, counter-direction pivot updates, and priority-note selection against the traced rules.
- Test commit: `e37dc809d283f3caeedad44233e600f64e02e3d5`.
- Exact-head host workflow `52521400747` was queued at the last poll; do not claim success until it completes.
- Platform build `52520795730` is still running on the preceding documentation head `bc4d44abfe93571f95eb2a9c6e72c1528b436dea`; earlier build `52520668305` for code commit `924d55f40b4e8e2138dce3d8f542d2a69ddf7dc0` also remains under observation. No platform-matrix pass is claimed for the new test commit.
- Scope remains test-only. PR #2 remains open/draft on base `DX11`.

- Exact-head host workflow `52521400747` passed on code/test commit `e37dc809d283f3caeedad44233e600f64e02e3d5`; duplicate run `52521411013` also passed. All host groups, including LLE wrapper tests, succeeded.
- The new exhaustive direction/pivot test is therefore validated on the exact code commit. The Pi build `52521411082` was still in progress at the latest poll; no Pi build pass is claimed for this commit.


### Mono history rejected-byte and sustain-release regressions — 2026-12-29

- Commit `91d0c9d8265d8ca747943d5ced2c2e20568aa32a` adds a full invalid-byte-domain test for mono history. For every byte 128..255 it rejects invalid note values and invalid status contexts for both Note On and Note Off, and verifies history entries, order, ages, direction, pivot, sustain latch, priority, and caller result sentinels remain unchanged.
- Exact-head host tests [52523399759](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52523399759) and platform build [52523399755](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52523399755) both completed successfully on that commit.
- Follow-up commit `bacd9e5fb138f52d04d7ebc1fbc69f3fb9f65acc` adds `TestSustainReleasePreservesKeyDownOrder()`: two non-adjacent notes are released under sustain while two remain key-down; pedal-up must remove only sustained entries and preserve the key-down entries, their order, and status bits.
- Host workflow [52524398236](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524398236) was queued when this entry was written. Await exact-head host validation before marking the new test passed.
- This exercises the isolated mono-history placeholder policy only. It does not claim the full TX81Z firmware sustain restoration sequence or audio-slot integration has been implemented.
- PR #2 remains open/draft, base `DX11`; no merge or retarget action.


### Sustain retrigger at the same pitch — 2026-12-29

- Added `TestSustainThenRetriggerSamePitch()` to `tests/tx81zmonohistory_test.cpp`.
- The test sustains a released note, retriggers the same pitch as a new key-down instance, and verifies pedal-up removes only the old sustained instance. It then confirms the surviving retrigger can still be released normally.
- Test commits: `83f5a87e98a6d407979b80cfb5985c0f03f97e96` (test) and `5bdd2e85d868905380ccf46a97fa3cd575adc650` (register test in `main`).
- Exact-head host workflows [52524897748](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524897748) and [52524907378](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524907378) were queued at this checkpoint; validation is pending.
- The preceding sustain-release ordering test passed host workflows [52524408732](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524408732) and [52524398236](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524398236) on `bacd9e5fb138f52d04d7ebc1fbc69f3fb9f65acc`. The Pi/platform build [52524408716](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524408716) was still in progress.
- This remains a regression of the simplified isolated mono-history policy, not full firmware sustain restoration or audio-slot integration. PR #2 remains open/draft, base `DX11`; no merge or retarget action.


### Validation result — sustain retrigger regression — 2026-12-29

- The first host run [52524897748](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524897748) failed because the test function had been added but was not yet called from `main()`; the compiler correctly rejected it under `-Werror=unused-function`. No runtime assertion failed.
- Commit `5bdd2e85d868905380ccf46a97fa3cd575adc650` registers the test in `main()`. Exact-head host workflows [52524907378](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524907378), [52524933524](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524933524), and [52524943290](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524943290) passed.
- Exact branch/documentation-head host workflow [52524943290](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524943290) and platform build [52524943448](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52524943448) both passed on `b98a1196b8c551dab3a5ab6dc97943d4f2c96d00`. The platform build matrix completed successfully.
- The test now verifies that a new Note On of a pitch already held by a sustained instance survives pedal-up as an independent key-down record, and that a subsequent Note Off releases it.
- This remains a regression for the simplified isolated mono-history model. It does not establish full firmware sustain restoration or audio-slot integration. PR #2 remains open/draft, base `DX11`.


### Mono sustain-latch idempotence regression — 2026-12-29

- Added `TestSustainLatchIdempotence()` to `tests/tx81zmonohistory_test.cpp`.
- Repeated `SetSustain(false)` while already released must leave held entries, order, status, age, and priority unchanged.
- Repeated `SetSustain(true)` while already engaged must leave a mixed set of sustained and key-down entries unchanged. After the first pedal-up removes sustained records, another pedal-up must preserve the remaining held note unchanged.
- This tests the isolated model's existing early-return/no-op contract only. It does not assert the firmware's full sustain restoration sequence or audio-slot behavior, and no production code changed.
- Test commit: `e06a4749d05c19d00f2d7bbfc3ee2aef5ff47c80`. Exact-head host tests and a platform build are required before validation is claimed.
- The preceding docs-head host workflow [52526108982](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52526108982) passed on `258409da4af247a3e628acf92b40c4cfa04e1642`.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.


### Full mono-history replacement with sustained directional extremes — 2026-12-29

- Added `TestFullHistoryReplacementWithSustainedExtreme()` to `tests/tx81zmonohistory_test.cpp`.
- Fills an ascending eight-entry history, sustains its highest-pitch entry, then inserts another note. It verifies the current directional-extreme replacement policy selects and replaces that sustained entry while preserving the eight-entry bound and selecting the new note as priority.
- Repeats the mirrored case for descending history, where the sustained lowest-pitch entry is replaced.
- This is a regression of the current model policy traced to the firmware's shared directional-extreme selector. It does not establish audio-slot/sustain restoration behavior or physical hardware equivalence; no production code changed.
- Test commit: `827cfb05495f2ba70ce68b7c09a517cddd8c46c4`. Exact-head host tests and platform build are required before validation is claimed.
- Preceding idempotence regression and docs head passed host tests [52527240931](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52527240931), [52527247491](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52527247491), and [52527259193](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52527259193); platform build [52527247498](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52527247498) also passed.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.


### Full-history directional-extreme tie replacement order — 2026-12-29

- Added `TestFullHistoryExtremeTieReplacementOrder()` to `tests/tx81zmonohistory_test.cpp`.
- Exercises ascending and descending full histories with repeated equal directional extremes, then sustains one matching extreme and inserts a replacement note.
- Verifies the current selector's strict comparison preserves deterministic first-in-history tie resolution: the first extreme record is overwritten while later same-pitch records remain.
- This documents and tests the isolated model's current ordering rule; it is not a claim about unverified audio-slot ownership or physical behavior. No production code changed.
- Test commit: pending. Exact-head host tests and platform build are required before validation is claimed.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.


### Mono note-history complete reset regression — 2026-12-29

- Added `TestResetClearsCompleteHistoryState()` to `tests/tx81zmonohistory_test.cpp`.
- The test first creates a mixed history containing key-down and sustained entries, then calls `Reset()` and verifies count, direction-known state, direction value, pivot, sustain latch, priority lookup, and entry lookup all return their reset state.
- It then inserts new notes and verifies the first post-reset note starts a fresh age sequence and the second note establishes direction and priority solely from the new history.
- Test commit: `495ea5e69df7ea4ce6a127cc70a240c474f398fa`.
- This is regression coverage for the existing reset implementation; no production code changed. Exact-head host tests and platform build must pass before validation is claimed.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.


### Mono note-history read-only query failure atomicity — 2026-12-29

- Added `TestReadOnlyQueryFailurePreservesOutputs()` to `tests/tx81zmonohistory_test.cpp`.
- Verifies empty-history priority lookup and invalid/out-of-range entry lookups return false without overwriting caller-provided output sentinels.
- Also checks null output pointers are rejected without changing the history, and a valid priority query still returns the expected note afterward.
- Test commit: `485dc89427936ab502afa4d3350196b153090787`.
- This is test-only API-contract coverage; no production implementation changed. Exact-head host tests and platform build are required before validation is claimed.
- The preceding reset regression passed host workflow [52619322388](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52619322388) and platform build [52619322391](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52619322391) on `495ea5e69df7ea4ce6a127cc70a240c474f398fa`. Documentation-head host run [52619326343](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52619326343) also passed on `f4865accb0d179e5f129882bac7c4600474fb3d2`.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action taken.


### Mono sustain-release output-capacity failure atomicity — 2026-12-29

- Added `TestMonoPathCapacityFailureIsAtomic()` to `tests/tx81zsustainrelease_test.cpp`.
- Exercises the mono-history F_885F record path when the caller supplies zero output capacity, and when it supplies a nonzero capacity with a null index pointer. Both calls must fail before changing the record bytes or caller-owned result/index sentinels.
- Then repeats with exact capacity and verifies successful release mutates only the first mono-history record, returns index zero, and does not request ordinary queue maintenance.
- Test commit: `498f0bc59aeb7c78babf2a4c8f21fa67f17ab05a`.
- This is test-only coverage of the isolated record helper. It does not establish OPZ key-off writes, queue-pointer behavior, audio-slot ownership, or complete firmware sustain restoration.
- Exact-head host tests and platform build are pending; do not claim validation until their runs for this commit complete.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### Sustain-release zero-output-capacity no-op boundary — 2026-12-29

- Added `TestNoReleaseNeedsNoIndexCapacity()` to `tests/tx81zsustainrelease_test.cpp`.
- Verifies the ordinary path succeeds with a null index pointer and zero capacity when no records are sustained, leaving all record bytes unchanged and reporting no ordinary queue update.
- Verifies the mono path also succeeds with zero capacity when its first record is not sustained, even if a later record has the sustained bit; the mono path must not inspect or mutate that later record.
- Test commit: `505c63b1f8359ee33c4a984d072e4b668a5f0c91`.
- This is test-only coverage of the isolated record helper; no firmware integration or audio-slot behavior changed.
- Exact-head host tests and platform build are pending.
- The preceding mono-path capacity-failure regression passed host tests [52621207717](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52621207717) and platform build [52621207682](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52621207682) on documentation head `c34b3b824c77c7e4c16ddc27f770d41a52d5e874`.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### Ordinary sustain-release exact output capacity — 2026-12-29

- Added `TestOrdinaryExactOutputCapacityAndSentinel()` to `tests/tx81zsustainrelease_test.cpp`.
- The ordinary M7CE3 path is given exactly enough output-index capacity for two sustained records in a four-record scan. The test checks ordered indices, complete status-byte clearing only on sustained records, retained pitch bytes, and an untouched sentinel immediately beyond the declared output capacity.
- Test commit: `c3aad5c491c3c82eea96931bd571228b69655514`.
- This is test-only coverage of the isolated F_885F record helper; it does not add firmware integration, OPZ key-off writes, or audio-slot ownership.
- Host tests and platform build for this commit are pending; do not claim validation until exact-head CI completes.
- Previous documentation-head host tests [52622085343](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52622085343) and [52622075059](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52622075059) passed on `2056634e93b03340b49f02ccf05f8b0c8fc53bad`; platform build [52622084860](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52622084860) also passed on that exact SHA (32-bit, 64-bit and artifact-combination jobs).
- The artifact-link workflow [52622071308](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52622071308) failed because its third-party action reported `no pull request` on a `workflow_run` event. This is separate from compilation/test validation and did not fail the build. Investigate event/PR association separately before changing that workflow.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### OPZ bus planner output-buffer boundary regression — 2026-12-29

- Added regression checks to `tests/tx81zfirmwareopzbus_test.cpp` for successful short transactions written into a larger caller-owned operation buffer. The declared operation prefix is built, while every unused tail entry remains unchanged.
- Expanded invalid-`EWriteKind` protocol-query coverage to verify all fields of the caller's `TProtocol` object remain unchanged on failure.
- Test commit: `aa1bf229b9f59072c61afbc3a9e6844b8e9730e4`. Exact-head host tests and platform build are pending; do not claim validation until CI completes.
- The prior ordinary sustain-release exact-capacity test passed host tests [52623600187](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52623600187) on `c3aad5c491c3c82eea96931bd571228b69655514`.
- These are pure planner/API-boundary regressions. They do not implement OPZ hardware I/O, bounded busy polling, or IRQ restoration in a hardware adapter.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### Sustain CC64 reverse-domain regression — 2026-12-29

- Extended `tests/tx81zsustain_test.cpp` with a descending sweep through all MIDI CC64 values, starting with the pedal applied, complementing the existing ascending sweep from both initial latch states.
- Added repeated crossings of the adjacent threshold values 63 and 64 to verify stable no-transition behavior on repeated same-side values and correct PedalDown/PedalUp transitions on each crossing.
- Test commit: `942d01db69e3181e2786f52bd743743cf2a21371`. Exact-head host tests and platform build are pending.
- The preceding OPZ bus boundary regression passed: host runs [52624738423](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52624738423) and [52624729575](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52624729575), plus platform build [52624738362](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52624738362), all SUCCESS on `aa1bf229b9f59072c61afbc3a9e6844b8e9730e4`. Documentation-head host run [52624744506](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52624744506) also SUCCESS on `eeff7b7e21357e32adad2fcdbfa52ef069b3cbce`.
- These tests validate the isolated CC64 requested/applied state model only; they do not validate audio-slot release, mono-history integration, or complete TX81Z sustain firmware behavior.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### OPZ key/register builder failure-atomicity regression — 2026-12-29

- Added test-only coverage to `tests/tx81zfirmwareopzkey_test.cpp` for rejected scalar key-on/key-off requests, invalid Output Assign conversion, and invalid Algorithm/Feedback conversion. Each failure must preserve the complete caller output object.
- Added failure-atomicity checks for performance slot-flag and slot-register builders, including over-budget allocations and invalid Output Assign data. Caller arrays and valid-slot masks must remain unchanged on rejection.
- Test commit: `3f3af301b6030088c2d8fac4e1e3a4bd52f2f7e4`. Exact-head host tests and platform build are pending; do not claim validation until CI completes.
- Previous sustain CC64 reverse-domain host tests [52625734454](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52625734454) and [52625726530](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52625726530), plus platform build [52625734449](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52625734449), all passed on `942d01db69e3181e2786f52bd743743cf2a21371`.
- This adds no production behavior and does not validate hardware OPZ writes or physical TX81Z operation. PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### OPZ key/register builder null-argument regression — 2026-12-29

- Extended `tests/tx81zfirmwareopzkey_test.cpp` with a null-argument matrix for performance slot maps/flags, generic slot-register data, single-mode slot-register data, and performance slot-register data.
- The tests verify rejection for each required null input/output pointer and confirm caller-owned arrays and valid masks remain unchanged where outputs are available.
- Test commit: `09255ce119398856c38ba5c4bea476d4867d47d0`. Exact-head host tests and platform build are pending.
- The preceding failure-atomicity host runs passed: PR [52626604939](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52626604939), push [52626595966](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52626595966), and documentation-head [52626619368](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52626619368). The platform build [52626604818](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52626604818) was still in progress when this entry was added.
- This remains test-only work; it does not add hardware OPZ I/O or establish physical TX81Z behavior.


### OPZ empty-allocation and per-part budget regressions — 2026-12-29

- Added tests for a valid empty performance allocation: all eight parts request zero notes, no voice pointers are supplied, and the register refresh must succeed with a zero valid mask and zero staged values.
- Added a distinct per-part over-budget case (`MaxNotes = 9`) to complement the existing cumulative-overflow test. The slot-part output must remain unchanged on rejection.
- Test commit: `9ea7e23e9b604577ed92c03bff789bc8cc00d007`. Exact-head CI is pending.
- The preceding null-argument test commit `09255ce119398856c38ba5c4bea476d4867d47d0` passed host tests: PR [52627493227](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52627493227), push [52627485773](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52627485773), and docs-head [52627510752](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52627510752). Its platform build [52627493297](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52627493297) was still in progress when this entry was added.
- This remains isolated helper-level validation; no OPZ hardware I/O, audio-slot allocator integration, or physical TX81Z test is implied.


### OPZ key/register exhaustive byte-domain regression — 2026-12-29

- Extended `tests/tx81zfirmwareopzkey_test.cpp` to exhaust all 256 cached-register byte values for Key On and Key Off across all eight OPZ slots. Each operation must change only bit 6 and retain the correct slot address.
- Exhaustively checked every invalid Output Assign byte (4..255) and every invalid Algorithm/Feedback byte (8..255), confirming rejection preserves caller output sentinels.
- Test commit: `d656e40a8c93a52b9181a7b7665f3f4c1ca988d0`. Exact-head host tests and platform build are pending; do not claim validation until they complete.
- This is exhaustive pure-helper domain coverage only; it does not exercise hardware writes, IRQ handling, audio-slot ownership, or a physical TX81Z.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


### OPZ sparse single-mode allocation regressions — 2026-12-29

- Added single-mode slot-register tests for a sparse two-instrument-editor allocation where only instrument zero owns slots and the unused instrument's voice pointer is null. The builder must succeed, set only the first four valid-mask bits, and leave unallocated register values zero.
- Added the all-zero single-mode allocation case with every voice pointer null; it must succeed with a zero valid mask and zero staged register values.
- Test commit: `46553e6bcad141ace7397db638a77dd1c0690420`. Exact-head host tests and platform build are pending.
- These cases validate only the pure slot-register builder's allocation contract; no audio allocator or hardware OPZ writes are involved.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.

### OPZ slot-allocation partition exhaustive regression — 2026-12-29

- Extended `tests/tx81zfirmwareopzkey_test.cpp` to enumerate every eight-part allocation vector whose total fits the eight physical OPZ slots (12,870 valid vectors). Each vector is checked against an independent part-order oracle, including the unallocated `-1` tail.
- Enumerated every per-part-valid allocation vector totaling exactly nine slots (11,432 overflow vectors). The generator explicitly excludes shorter totals. Each must be rejected without modifying the caller's slot map.
- Test commit: `5b560e1ab24ed1002ad70f8827739518151b57e3`.
- This is exhaustive pure slot-map validation; it does not change production behavior or establish audio allocator integration, hardware OPZ I/O, or physical TX81Z operation.
- Exact-head host tests and Raspberry Pi platform build are pending; do not claim validation until they complete.
- PR #2 remains open/draft, targeting `DX11`; no merge or retarget action.


## 2026-12-30 continuation: validated chord pitch expansion

- Added `TEffectMemoryBank::GetChordNotes(memory, playedNote, notes, count)`.
- It selects the DX11 chord row by MIDI pitch class (`playedNote % 12`), decodes each stored value as `playedNote + encodedValue - 24`, and returns the four absolute MIDI pitches.
- Expansion is transactional: if any pitch would leave MIDI range 0..127, the helper returns false without modifying the output array or count. This is a safe data-layer contract, not a claim about the original DX11's edge-note behavior.
- Regression tests cover the documented candidate EFG1 C3 row: input 48 expands to 40/43/48/73; the same interval set at input 60 expands to 52/55/60/85. Out-of-range input, unloaded memory, and null arguments are rejected.
- This remains a tested data/translation helper only. It does not yet create chord voices, track duplicate note-on ownership, release all chord tones on note-off, or settle MIDI range handling in the hardware emulation.
- Latest code head: `eb14750d634252d70d785412a4857b5825fe4f4a`.
- CI queued for that exact head: host tests run 52647203568; Pi build run 52647203560. Do not report these as passed until completed.
- Previous exact-head validation: host tests and Pi 4 32/64-bit build both passed at `a306f0d298659272242851fd9673124ac14c2a9c` (runs 52644332825 and 52644332862).
- PR #3 remains open and unmerged; no merge performed.

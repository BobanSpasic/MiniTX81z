# MiniTX81z development continuation log

Last updated: 2026-12-29 (resume after OPZ upper-clamp test correction)  
Repository: https://github.com/BobanSpasic/MiniTX81z  
Working branch: `research/three-reference-improvements`  
Latest code commit: `ab95337cde0205c8d2fcb74784b28983dc7e8176` (the continuation-log update itself will advance HEAD)  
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
- **Next single action:** inspect the corrected host test run and, if it passes, continue the pitch audit with fixed-frequency operator key-code independence and authoritative evidence for transpose/detune ranges.

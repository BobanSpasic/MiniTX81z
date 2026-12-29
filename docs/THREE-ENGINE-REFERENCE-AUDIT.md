# DX11 reference audit for MiniTX81z

This document records how the external projects should inform MiniTX81z. They are references for different layers; none is a replacement engine. The active baseline is the `DX11` branch.

## Reference roles

| Reference | Use in MiniTX81z | Do not copy blindly |
|---|---|---|
| DeicsOnze | Software synthesis behaviour: TX81Z/DX11 parameter interpretation, pitch envelope, LFO, envelopes, modulation and effect behaviour. | Desktop-plugin architecture, unfinished features, or formulas whose comments and implementation disagree. |
| iflyhigh/ym2414b | Physical YM2414B programming: register addresses/bit fields, key code/fraction encoding, OPZ initialization, TL algorithm structure, velocity/key-level scaling, LFO conversion and tuning. | AVR GPIO timing, Arduino note allocation, raw 84-byte patch assumptions, or code with no declared repository license. |
| Synth_Dexed | Portamento trajectory: logarithmic pitch, fixed-point increments, rate curves, target clamping, glissando quantization and state transfer. | DX7 six-operator assumptions and its known incorrect Fingered/Full-time mode handling. |
| M-VAVE FM1 custom firmwares: Melodee, VintageS and Patchwerk | Patchwerk's FM-DX module is a direct TX81Z/YM2414 four-operator software reference. The three projects also contain CZ-family ring/noise implementations, useful as separate CZ research references but not as DX11 features. | FM1-specific UI, patch formats, MIDI mapping, effects, modulation semantics or hardware assumptions unless independently shown to match DX11. Do not confuse CZ ring/noise modes with OPZ/DX11 capabilities. Review exact source and dependency licenses before reuse. |

### M-VAVE FM1 firmware reference set

Keep all three firmwares in the active research set:

- **Melodee** — https://github.com/keremimo/melodee
- **VintageS** — firmware by jazzfolderPARLA; its current source link is exposed by the FM1 firmware hub: https://github.com/jazzfolderPARLA/VintageS
- **Patchwerk** — firmware by Matt Kuebrich; its source link is exposed by the FM1 firmware hub: https://github.com/MattKuebrich/patchwerk

The user's earlier research identified ring and noise functions in this FM1 firmware family. Source inspection confirms these are CZ-engine features, not TX81Z/YM2414 features: Melodee's `firmware/src/cz_edit.h` exposes `OFF`, `RING` and `NOISE`; VintageS's `firmware/src/cz_edit.h` exposes the same CZ mode names. Patchwerk includes a separate CZ module, but its README explicitly credits that module as a port of Melodee's CZ engine, so it is not independent confirmation. Keep all three repositories in the research set, but do not count the same Melodee-derived implementation multiple times. These are useful MiniCZ1 references, not DX11 features. Keep the lead, but do not add these functions to MiniTX81z's DX11 engine. The matrix must distinguish:
1. feature present in source;
2. feature reachable through the firmware UI or patch format;
3. feature actually emitted by the sound engine;
4. feature whose behaviour is independently verified.

The FM1 community's firmware emulator/reference index is also useful for locating exact source versions and comparing firmware behaviour. Patchwerk's separate FM-DX module (GPL-3.0-only, inspected at commit `39c010f385d0c31d116c8a4e0fc96ecdd7cb51cc`) is especially relevant: its source identifies the Yamaha YM2414/OPZ and TX81Z VMEM voice format, documents its register mapping, sorted coarse-frequency table, DT1/DT2 mapping, output-level curve and LFO. Its own source explicitly notes that velocity, envelope bias and pitch EG are not played and that level scaling/LFO are not verified against a real TX81Z. Treat it as a useful comparison implementation, not ground truth. Source: https://github.com/MattKuebrich/patchwerk/blob/3e55960d83cf45ad0c3956d0803e6a715c5e8699/app/core/pw_fmdx.inc. The FM1 community's firmware emulator/reference index is also useful for locating exact source versions and comparing firmware behaviour: https://github.com/joakimeriksson/fm1-emu and https://github.com/cicloid/awesome-fm-1.

## Findings against MiniTX81z

### Register programming and level calculation

The OPZ driver now implements the nonlinear TX81Z OUT-to-TL curve below OUT=20, the documented algorithm-dependent offsets (algorithms 5, 6–7 and 8), and carrier-only performance-volume attenuation. It also uses measured KVS attenuation sampled at 17 velocity anchors from the published 128-row table, with integer interpolation between anchors, and measured KLS attenuation sampled at five LS anchors (0, 25, 50, 75, 99) across the documented 27 note groups. The KLS curve is asymmetric and anchored around MIDI note 30; it no longer uses the previous symmetric distance-from-note-60 approximation. Positive and negative KVS/KLS directions are handled separately. Regression tests cover OUT breakpoints, all algorithm offset patterns, carrier-only volume scaling, KVS low/mid/high velocity and sign behaviour, and KLS note/LS anchors and sign behaviour. The OUT, algorithm, KVS and KLS data come from an independent TX81Z hardware reverse-engineering analysis (https://nornand.hatenablog.com/entry/2020/11/21/201911); the OUT curve agrees with Patchwerk's separate FM-DX comparison implementation. KVS/KLS are still compact anchor-interpolated approximations; full-table lookup and real-instrument calibration remain open.

The total-level path is still incomplete. A more faithful TX81Z path also needs:

- base OUT-to-TL mapping is nonlinear;
- algorithm/operator-dependent offsets are applied;
- MIDI volume is applied only where the algorithm requires it;
- KVS velocity curves differ from KVS=0;
- KLS curves depend on key position and KVS mode;
- attenuation is clamped to the chip's 7-bit TL range.

This is a high-priority improvement because errors affect the sound level and velocity response of almost every patch. The reference tables are useful evidence, but the upstream repository has no declared license, so its table data and implementation must not be copied into this GPL-3.0-or-later project without resolving provenance and licensing. Implement a clean, independently derived TX81Z mapping and validate it against the DX11 specification and the user's TX81Z.

### Pitch, ratio and tuning

The operator frequency decoder had another important issue: TX81Z coarse ratio values 0–63 are a sorted sequence of MULT/DT2 combinations, not a direct low-nibble MULT/high-bits DT2 field. The decoder now maps all 64 values using the sorted products of MULT={0.5, 1..15} and DT2={1, √2, π/2, √3}. This independently derived map agrees with Patchwerk's FM-DX reference. The TX81Z DET=0..6 field is also mapped to the YM2414 DT1 encoding {7,6,5,0,1,2,3}; in fixed-frequency mode, CRS uses bits 2–5 of the 0–63 parameter because its bottom two bits are ignored. Host regression tests cover all 64 ratio values, all seven DET values and fixed-mode CRS.

ym2414b uses both the OPZ key-code register and the fractional-pitch register. It also demonstrates that note conversion and microtuning must be considered together. MiniTX81z already writes both registers in SetPitch(); its conversion must be tested for:

- every semitone and octave boundary;
- lowest and highest supported notes;
- fractional pitch values and rounding;
- transpose and part note shift;
- pitch-bend extremes and asymmetric MIDI range;
- fixed-frequency operators, which must not follow keyboard pitch;
- output assignment bits in the fractional-pitch register.

The OPZ output-routing encoding has now been cross-checked against the TX81Z PCED definition and independent chip notes. Yamaha's PCED table defines Output Assign as 0=off, 1=Output I, 2=Output II, 3=I+II. The driver represents this using the channel register's bit 7 plus bit 0 of the 0x30+channel register; the six key-fraction bits remain in bits 7..2. The TX81Z LLE wrapper initializes OPZ registers 0x15=0x01 and 0x0A=0x04. Under that mode, an independent Japanese reverse-engineering note describes bit 0 of 0x30 as the stereo/mono route selector and channel-register bit 7 as the R/L selector in mono routing. The mapping is therefore consistent with the four PCED values, but the exact routing semantics remain an unofficial reverse-engineering result and should still be checked on a real instrument. The OPZ register notes in ax81z and MAME both caution that the panning/mono fields are not fully documented. The driver tests now assert the channel-register output bit and 0x30 routing bit for all four output assignments, rather than testing only the fraction field.

Fixed-frequency handling received a further regression check: with the operator in FIX mode, the channel key-code/fraction registers may change under pitch bend, but that operator's fixed coarse/range, fine and FIX-enable register values remain unchanged. This agrees with the independent MAME YM2414 implementation's fixed-mode phase-step branch, which derives frequency from the operator's fixed-frequency, fine and range fields instead of the channel frequency. This is software/register-level corroboration, not proof of analog output equivalence.

Do not change note-number offsets until these tests are compared with authoritative DX11/TX81Z dumps or a physical instrument.

### Portamento and pitch envelope

The voice model decodes portamento and pitch-envelope parameters. The DX11 engine's PEG path runs from `CMiniDexed::GenerateTX81ZMono()` before each chip audio render; this is the existing bounded audio update point, so no second timer or uncalled scheduler is needed. The pitch-level conversion now follows DeicsOnze's logarithmic reference range (PL=0 corresponds to 1/8 frequency, PL=50 normal, PL=100 corresponds to 8x), represented as -36 to approximately +35.3 semitones for the DX11 0..99 parameter range. PR1 and PR2 advance while the key is held; PL2 is held until key-off, then PR3 moves from the current level to PL3 while the YM2414 amplitude envelope releases. Audio frames carry across successive stages, and the code retains released-slot pitch state until PR3 completes or the slot is reused. Regression tests cover multi-stage carry, intermediate pitch interpolation, both PEG extremes, and PR3 after key-off. The current rate-to-duration curve remains an approximation (PR=0 about 3.05 s, PR=99 about 50 ms), and both timing and pitch range still need real-hardware confirmation. The method still acquires the engine lock while writing pitch registers, so lock contention and worst-case update cost across all active slots must be checked before extending it.

Synth_Dexed provides a useful model for representing portamento pitch in logarithmic space and advancing current pitch toward a target with a bounded fixed-point increment. DeicsOnze provides a second software reference for pitch-envelope stage behaviour and parameter interpretation. Portamento should extend the existing audio-chunk update path and schedule key-code/fraction updates for the four-operator OPZ voice while preserving fixed-frequency operator behaviour.

The first engine-side portamento implementation is now in place. On each new note, the engine reads the active voice's Portamento Enable, Portamento Mode and Portamento Time fields, and determines Mono/Poly behaviour from both the voice Mono Mode bit and the performance `AssignMode` set by the existing MiniDexed UI. Poly mode uses Full-time glide; Mono Fingered mode starts a glide only while a previous physical key is still down; Mono Full-time mode glides regardless of overlap. MIDI CC65 now overrides the voice's Portamento Enable for subsequent notes (the default before CC65 is received remains the voice setting). The pitch trajectory advances in the existing audio-chunk update path and is combined with pitch bend and PEG at the YM2414 key-code/fraction register boundary. Releasing a note cancels its portamento trajectory, while normal note-off history remains available for Full-time transitions. All Notes Off, performance/voice-bank reloads and program/part voice changes clear the remembered prior note.

The duration curve is deliberately provisional: the implementation maps Portamento Time 99 to approximately 30 seconds for a three-octave interval and scales duration with interval size in logarithmic pitch space. This gives a smooth, bounded and testable trajectory, but the exact 0..99 curve and interaction with mono note priority still require comparison against the DX11 manual/hardware. Host tests cover a 12-semitone Full-time glide at its midpoint and endpoint, plus Fingered eligibility with and without a physically held prior key. The implementation does **not yet** implement the Mono note-priority stack/return behaviour (latest note sounds, previous held notes are restored), nor the selectable sustain compatibility policies described below; do not describe mono mode as fully implemented yet.

The note state machine must distinguish:
- Fingered portamento: glide only when a previous key is still held;
- Full-time portamento: glide between successive notes regardless of overlap;
- disabled portamento: immediate pitch change.

Do not reproduce Synth_Dexed's known incomplete Fingered/Full-time mode handling.

### M-VAVE ring/noise investigation (scope boundary)

The ring/noise lead is confirmed in the CZ-family engines within the FM1 firmware ecosystem, not in the FM-DX/OPZ engine. Melodee's `firmware/src/cz_edit.h` exposes `OFF`, `RING` and `NOISE` modes; its CZ native renderer selects multiplication of the two lines for ring mode and a separate noise-modulated path. Patchwerk's `CHANGELOG.txt` describes CZ ring modulation as multiplication of the two lines after their loudness, while its CZ module has its own noise source. VintageS contains a CZ-1 engine and credits Melodee. These are valuable MiniCZ1 references, but they are explicitly out of scope for MiniTX81z unless Yamaha DX11 documentation or hardware proves an analogous OPZ feature.

For MiniTX81z, use Patchwerk's `app/core/pw_fmdx.inc` only as a TX81Z/YM2414 comparison. Record its limitations alongside every comparison: velocity, envelope bias and pitch EG are not played; its level scaling and LFO are described by its author as close but not checked against a real TX81Z. Do not infer full DX11 compatibility from it.

For every candidate feature or comparison, record:
- firmware repository and exact commit/tag;
- source path and symbol;
- how the feature is selected;
- whether it changes the audio engine or only UI/patch metadata;
- expected operator/algorithm constraints;
- tests or listening/emulator evidence;
- license and dependency provenance.

Do not port FM1-specific behaviour into DX11 unless the behaviour is confirmed to exist on the DX11/YM2414 target. Use the FM1 implementations to discover plausible undocumented capabilities and then verify against authoritative Yamaha documentation, known hardware behaviour, or controlled register-level experiments.

## Implementation sequence

1. **DX11 regression baseline:** repair stale tests and test the complete 64-value ratio map, DET-to-DT1 mapping, fixed-frequency CRS, OPZ note-code/fraction conversion, pitch bend, transpose, operator fixed-frequency behaviour, and register bit fields.
2. **Loudness/velocity:** replace the interpolated KVS/KLS anchors with full measured tables, verify the relationship between MIDI/PCED part volume and the hardware master-volume curve, then add EG-bias sensitivity. Keep the calculation isolated and table-testable.
3. **FM1 feature matrix:** inspect Melodee, VintageS and Patchwerk at pinned commits. Map ring/noise and any other potentially relevant OPZ features to exact source symbols and evidence. Do not copy code until license/dependency review is complete.
4. **PEG audit:** validate the existing `GenerateTX81ZMono()` → `AdvancePitchEnvelope()` path, especially the approximate rate curve, the DeicsOnze-derived pitch span, PR3 release behaviour, lock duration and worst-case register-write cost. Host tests cover stage carry, interpolation, extreme pitch levels and release; compare timing and pitch response against real hardware.
5. **Portamento:** extend that same audio-chunk update path with a bounded logarithmic pitch trajectory and independent rate tests; integrate Fingered and Full-time note-state rules with note allocation, sustain, retrigger and voice stealing.
6. **LFO and initialization:** compare LFO speed/depth/waveform conversion and reset/power-on register values against documented and software references.
7. **Hardware validation:** compare representative DX11 patches, loudness, velocity response, pitch, PEG, portamento and tuning against the user's TX81Z where applicable. Host tests alone cannot establish hardware equivalence.

## Architectural constraints

- Keep the YM2414-LLE backend as the reference backend.
- Keep MiniDexed/Circle hardware, display and INI configuration infrastructure.
- Do not move voice, performance or synthesis patch parameters into INI; those remain in SysEx/edit buffers and the UI.
- Do not add DeicsOnze or Synth_Dexed as runtime dependencies.
- Do not copy code or data from iflyhigh/ym2414b until its license is clarified.
- Treat FM1 firmware sources as research references, not as proof of DX11 compatibility; review exact licenses and third-party dependencies before any reuse.
- Every functional change must have host-side regression tests and preserve the Raspberry Pi 4 build.


## Sustain / portamento interaction — hardware validation backlog

**Status: unresolved; do not assume DX7II behaviour is identical to DX11.**

The DX11 documentation establishes separate Sustain (MIDI CC64) and Portamento (MIDI CC65) controls, plus Fingered and Full-time portamento modes. The voice data also contains a separate voice-level Sustain Enable parameter. However, the documentation reviewed so far does not establish how sustain-latched notes interact with mono note priority and portamento pitch tracking. In particular, it does not establish whether a note held only by the sustain pedal:
- remains eligible as the previous note in the mono note-priority stack;
- acts as a held note for Fingered-portamento eligibility;
- retains its original pitch during a subsequent glide or follows that glide;
- is restored when the most recently played key is released while the pedal remains down;
- is removed from note priority immediately or only when sustain is released.

The DX7II has explicit Sustain Key Pitch Retain / Sustain Key Pitch Follow behaviours. These are useful comparison hypotheses only; **do not assume they are DX11 features or silently apply DX7II semantics to MiniTX81z**.

### Real-instrument test required

The user will test these cases on a real Yamaha TX81Z at a later date and report the observed behaviour. Keep this item open until those results are received. Do not ask the user to test before they are ready.

Suggested test sequence (Mono mode, a sustained patch, portamento enabled):
1. Hold note A, press sustain, release A, then press note B. Observe whether B glides from A and whether A remains in the priority history.
2. While sustain remains down, hold B and press C; release C. Observe whether pitch returns to B or A.
3. Release the sustain pedal while B (or C) is still physically held. Observe note priority and pitch.
4. Repeat with Fingered and Full-time modes, and with portamento disabled/enabled.
5. Repeat with the voice-level Sustain Enable parameter off, to verify that CC64 does not sustain a voice that disallows sustain.
6. Where possible, compare the same sequences in Poly mode.

Record exact voice settings, Mono/Poly mode, portamento mode/time, pedal state, MIDI event order and audible result. Distinguish a note continuing to sound from a note remaining eligible for mono priority or glide tracking.

### Configuration-driven compatibility design

Implement the sustain/portamento state machine so that uncertain policy choices are selected through hardware/runtime configuration, not hard-coded throughout note allocation. Add a dedicated INI section (proposed name `[SustainPortamento]`) for **engine behaviour compatibility overrides only**. This is an intentional exception for runtime behaviour selection; it must not become a place for voice, performance, PEG, portamento-time, or other patch parameters. Those remain in SysEx and the UI.

Proposed options to support independently:
- `SustainNotePriority = PhysicalKeysOnly | IncludeSustainedNotes`
  - Determines whether pedal-latched notes participate in mono return/priority selection.
- `FingeredPortamentoUses = PhysicalKeysOnly | SoundingNotes`
  - Determines whether a sustain-latched note qualifies as the previous held note for Fingered glide.
- `SustainPitchBehaviour = Retain | Follow`
  - Determines whether sustain-latched notes retain their pitch or follow subsequent mono pitch changes, if the hardware tests show this distinction is meaningful.
- `SustainReleasePriority = RestoreHeldNote | RestoreNewestEligible | ReleaseAllLatched`
  - Makes the note chosen when CC64 goes up explicit and testable.

These are candidate compatibility policies, not claims that all four correspond to actual DX11 front-panel parameters. Keep each policy independent so test results can select the matching combination without rewriting the allocator. Use a conservative documented default matching verified DX11 behaviour once known; until then, choose and document a deterministic provisional default and make every alternative selectable. Invalid or missing INI values must fall back safely to defaults.

The implementation should:
- keep physical key-down state separate from sustain-latched/sounding state;
- keep note-priority history separate from allocated chip slots;
- centralize policy decisions behind a small configuration/state-machine interface;
- apply the same rules consistently to Mono note return, Fingered eligibility, pedal-up handling and voice cleanup;
- preserve the voice-level Sustain Enable gate;
- test every policy combination that is supported, including overlapping notes, repeated same-note presses, pedal-down before/after key release, pedal-up with keys still held, All Notes Off and slot stealing;
- keep the portamento trajectory itself independent of the selected sustain policy.

Do not add these options to synth voice SysEx or UI patch editing. They are system compatibility settings in `MiniTX81z.ini`, consistent with the existing hardware/runtime configuration role of that file.

**Acceptance condition:** host tests cover the selectable policies and a real TX81Z test report is recorded before declaring the default sustain/portamento interaction hardware-verified.


## Voice allocation, release tails and EG Forced Damp — implementation backlog

**Status: architecture defined; implementation and hardware equivalence not yet verified.**

The current engine has four OPZ instances with eight channels each and one shared 32-slot allocator. Each performance part also has its own `MaxNotes` limit. Allocation currently prefers a free slot, steals the oldest slot belonging to the requesting part when that part reaches its limit, and otherwise steals the globally oldest active slot.

The current slot state is not sufficient to implement selectable release-tail policies correctly. In particular, `ReleaseSlotUnlocked(..., true)` sends Key Off and marks the slot inactive while retaining PEG release state; the allocator can immediately reuse that channel. The YM2414 amplitude envelope may still be in its release phase, but the software allocator no longer represents that tail as an occupied/reclaimable voice. This means the current implementation can cut a release tail when a new note is assigned to the same channel. Do not mistake `PitchEGRelease` for an amplitude-envelope tail state.

### Runtime policy configuration

Add a dedicated `[VoiceAllocation]` section to `MiniTX81z.ini`. These are runtime engine policies, not voice/performance patch parameters:

- `StealPolicy = OldestActive | ReleaseTailFirst | WaitForFree`
  - `OldestActive`: preserve the current oldest-note-first behaviour, with the existing per-part limit applied before the global pool.
  - `ReleaseTailFirst`: prefer the oldest voice already in its amplitude-envelope release phase. A physically held note or sustain-latched note must not be classified as an ordinary release tail. The fallback when no release-tail voice exists must be explicit and independently testable; do not silently choose it.
  - `WaitForFree`: do not steal a sounding voice. Keep the new note pending until a channel becomes available.
- `EGForcedDamp = On | Off`
  - Separate from `StealPolicy`. It controls the envelope restart behaviour when a voice is reused, not which voice is selected for reuse.
  - The DX7II manual describes Forced Damp in connection with voice stealing: with it enabled, the replacement note receives a fresh attack; with it disabled, the envelope progression is continued rather than restarting from the initial attack segment. Treat this as a related DX7II reference, not proof that the TX81Z exposes or implements an identical option. Keep the setting selectable for controlled compatibility experiments.

Do not combine EG Forced Damp with Fingered Portamento. Fingered Portamento controls pitch glide eligibility and trajectory; EG Forced Damp controls amplitude-envelope behaviour during voice reuse. They may both affect the impression of a legato transition, but they are independent mechanisms.

### Allocator state model

Track these conditions separately for every slot:

- physically held note (`KeyDown`);
- sustain-latched note (`Sustained`);
- amplitude-envelope release tail (new explicit state, with age);
- software PEG release progression (`PitchEGRelease`);
- allocated hardware channel and note identity.

Do not infer amplitude-envelope release completion from PEG completion. The YM2414 amplitude envelope is generated by the chip, so software needs a bounded and documented estimate or an explicit policy for when a release-tail channel is considered reusable. A conservative implementation may keep release tails allocated for a configured/derived release interval, but must not claim exact envelope-stage detection unless the chip backend actually provides it.

### Pending-note queue requirements

`WaitForFree` requires a bounded pending-note queue. Each entry must preserve part, MIDI channel/source identity where available, note, velocity and age. A Note Off received before allocation must cancel the matching pending Note On so it cannot sound later. Sustain, All Notes Off / All Sound Off, part reconfiguration, program changes and queue overflow must have deterministic behaviour. Queue overflow must be observable and must never overwrite a physically held or sustain-latched voice silently.

### Tests and acceptance

Current host-test coverage on the existing `OldestActive` implementation:
- the per-part `MaxNotes` boundary and exact oldest-note victim;
- the shared 32-slot pool across all four OPZ instances, including the part-local victim and preservation of another channel;
- repeated same-note events, with Note Off releasing the oldest matching key-down instance;
- sustain-latched occupancy and the current oldest-active stealing behaviour;
- PEG progression and release state independently of active-voice accounting.

Additional host tests remain gated on implementing the corresponding policies and state:
- global oldest-note selection across all four OPZ instances (the current valid performance voice-budget limit means per-part limits are reached before a 32-slot pool can be full without a part-local victim);
- release-tail preference without stealing held or sustain-latched notes first, plus the explicit fallback when no release tail exists;
- WaitForFree queue order, cancellation by Note Off, sustain changes, All Notes Off, overflow and slot release;
- EG Forced Damp on/off independently of victim selection;
- interleaved-part stealing and release-tail interaction, without treating PEG release as proof that the amplitude envelope has finished.

The DX7II reference documents oldest-note-first stealing and the separate EG Forced Damp behaviour. It does not establish that the DX11/TX81Z supports selectable `ReleaseTailFirst` or `WaitForFree` policies. Keep these as MiniTX81z runtime compatibility/extension policies until confirmed on the user's real TX81Z. Record real-hardware observations before selecting a hardware-faithful default.


## Mono note-priority stack implementation (2026-12-28)

The engine now has an initial Performance-mode mono note-priority implementation:

- Each performance part keeps a bounded five-entry note history, matching the documented five remembered notes for Performance mode.
- The newest eligible entry is the sounding note. Releasing it restores the most recently pressed entry that is still physically held or sustain-latched.
- Each entry retains pitch, velocity, physical-key state, sustain-latch state, and a monotonically assigned age. The active chip slot records the age of the exact stack entry it is rendering, so repeated pitches are distinguishable.
- A mono part uses one active chip slot; Poly mode continues to use the shared voice allocator.
- CC64 / sustain-enabled voice behaviour keeps released notes eligible until the pedal is lifted. Lifting the pedal removes sustain-latched entries and restores the newest remaining physical key.
- All Notes Off, voice changes, and performance reloads clear the note history.
- Host tests have been added for C4-E4-G4 LIFO restoration, repeated same-pitch Note Off handling, sustain-latched restoration, pedal release, and five-entry overflow.

This is an initial software implementation, not yet hardware-verified against a TX81Z. The sustain eligibility and priority policy is currently fixed to physical keys plus sustain-latched notes; the planned INI-selectable policies (including Retain/Follow pitch behaviour and sustain-release priority) remain future work. The implementation should not be described as fully validated until the host-test workflow completes and the user compares it with the real instrument.


## Model-family boundary correction — DX11 vs V50

The Yamaha DX11 Service Manual specifies KVS 0..7 and ACED2 bytes 4..9 as reserved. The current DX11 engine must therefore not treat VMEM byte-9 bits 5/6 as negative KVS/LS flags, nor ACED2 bytes 4..8 as fixed-frequency-range or level-scaling sign controls. These are outside the DX11 specification and are retained only as possible future V50-family extensions.

The DX11 implementation has been corrected accordingly:
- KVS is now limited to 0..7 in VCED and parameter editing.
- VMEM byte-9 bits 5..7 are rejected as reserved in DX11.
- ACED2 bytes 4..9 are preserved opaquely and round-trip without changing operator flags.
- ACED operator bit 6 is no longer interpreted as a fixed-frequency-range mode in DX11.

The previous notes about negative KVS/KLS describe an optional family extension, not a verified DX11 capability. Do not use them as DX11 conformance claims. A separate V50 profile is required before enabling those features.

## VCED / ACED / ACED2 parameter lineage and composition

Yamaha's own manuals make the compatibility layers explicit. The TX81Z service manual labels VCED as the voice parameters compatible with DX21/27/100 and labels ACED as additional TX81Z voice parameters. The DX11 service manual says ACED2 contains parameters added to the TX81Z parameter set. Treat these groups as a layered voice model, not as mutually exclusive voice formats.

### Base VCED layer (DX21-compatible core)

The common VCED operator block carries the original envelope, level, velocity, scaling, and frequency controls: AR/D1R/D2R/RR/D1L, LS, RS, EBS, AME, KVS, OUT, CRS and DET. The global block carries algorithm/feedback, LFO, transpose, pitch bend, portamento, controller depths, breath controls, and voice name. These fields remain authoritative base parameters in TX81Z/DX11; their legacy origin does not make them obsolete.

There are also model-generation additions inside the VCED address space itself:
- TX81Z marks sustain (parameter 68) as an added parameter. The TX81Z manual says parameters 87–92 are unused.
- DX11 uses VCED parameters 87–92 for its six-stage pitch envelope (PR1–PR3 and PL1–PL3). Thus the same 93-byte VCED container has model-specific use of positions that were unused on TX81Z; this is not ACED2 data.

### ACED layer (TX81Z additions)

ACED adds per-operator fixed-frequency enable, fixed-frequency range, the four-bit FIN (RATIO) value, operator waveform and EG shift, plus global reverb rate and foot-controller pitch/amplitude. The important coarse/fine relationship is explicit: VCED CRS supplies the base ratio code, while ACED FIN supplies an additional ratio component. The OPZ driver writes these as separate banked operator-frequency values; the pinned YM2414-LLE reference consumes them through its `pg_multi1` and `pg_multi2` paths. This is a real layered parameter pair, not a replacement of VCED CRS. Fixed-frequency enable/range select the alternate fixed-frequency path, and the precise role of FIN in that mode remains a separate verification point. The engine must combine the fields according to mode rather than choosing one entire group as a replacement for the other.

### ACED2 layer (DX11 additions)

DX11 ACED2 is ten bytes: aftertouch pitch, aftertouch amplitude, aftertouch pitch bias and aftertouch EG bias occupy bytes 0–3; bytes 4–9 are explicitly reserved. ACED2 adds a direct aftertouch control path alongside the BC pitch/amplitude/bias controls already carried in VCED. It must not be mistaken for a replacement of the VCED breath-control settings. How the BC and direct-AT EG-bias paths combine in the final operator-level EBS calculation remains a separate synthesis question; do not infer precedence or sum rules from the file layout alone.

### Family boundary

ACED3 is not defined by the DX11 service manual and remains outside the DX11 profile (current research associates it with the V50 family). Preserve the existing opaque/raw-data strategy where needed, but do not activate ACED3 or V50-specific signed KVS/KLS interpretations in DX11.

### Yamaha bulk receive semantics

The DX11 service manual specifies the consecutive-group rules:

| Received sequence | Result |
|---|---|
| VCED | Set VCED; initialize ACED and ACED2 |
| ACED | Set ACED; initialize ACED2; leave VCED unchanged |
| ACED → VCED | Set both; initialize ACED2 |
| ACED2 → ACED → VCED | Set all three |
| ACED2 alone | Set ACED2; leave other groups unchanged |

The final row is intentionally different from the other reset cases: ACED2 alone does not clear ACED or VCED. The groups are only treated as a combined dump when the documented order is consecutive. Any unrelated SysEx message interrupts the pending combination. A VMEM voice-memory dump is already a complete combined record and is handled independently.

Implementation note: keep the low-level VCED decoder capable of preserving extension bytes, because it cannot know whether the message is the final member of a combined dump. Apply resets transactionally at the MIDI receive boundary after validating the incoming group. ACED3 is not part of the DX11 reset matrix.

Primary references:
- Yamaha TX81Z Service Manual, printed pages 18–20: VCED/ACED names, parameter tables and data formats: https://mgregory22.me/tx81z/files/Yamaha_TX81Z_ServiceManual.pdf
- Yamaha DX11 Service Manual, printed pages 46–50: consecutive ACED2 → ACED → VCED order, receive cases, and VCED/ACED/ACED2 parameter tables: https://analogpolyphonic.com/public/files/yamaha-dx11-service-manual.pdf
## TX81Z firmware EBS execution-path cross-check

A useful additional reference is the public TX81Z firmware disassembly at https://github.com/raybellis/TX81Z (hi.asm). This is a reverse-engineering reference; do not copy its ROM lookup tables or assembly verbatim into MiniTX81z.

Trace findings:
- `F_9D68` maps the per-operator EBS setting through the eight-value sensitivity map `D_9D89` and writes the per-operator/channel values into `$7853`.
- `F_A110` reads VCED offset `$4C` (the BC EG Bias range parameter, 76), scales it through `MUL_660`, and stores the per-channel range in `$7D33`.
- `F_A100` separately reads VCED offset `$43` (Foot Controller Volume, parameter 67) and stores its range in `$7D1B`.
- `F_A68F` is the dynamic operator-level update path. It uses the current `INST_BREATH` value, the per-channel BC EG Bias range, the per-operator EBS sensitivity, and nonlinear curve `D_A82B`; it then combines this with the existing per-operator level buffer and an additional controller-volume contribution before writing operator total level. It is called from the periodic controller/update path and again during note-on handling.
- `F_A155` is the note-on base-level calculation path for KLS/KVS. The separate `F_A68F` path confirms that EBS must be refreshed dynamically, not folded into the KVS/KLS-only note-on calculation.
- `RX_AFTERTOUCH` routes aftertouch into `INST_BREATH` when the TX81Z system setting `SYS_AT` is enabled. `RX_CC_BREATH` ignores CC#2 in that mode. For TX81Z, aftertouch-to-breath is therefore a controller-source selection feeding the existing BC/EBS path, not a second independent EBS control.
- The 256-entry `D_A82B` curve is reproduced by `floor(256 - 32*log2(x))` for x>=2, with x=0/1 returning 255 and eleven one-step exceptions. The implementation uses deterministic Q24 integer arithmetic and those corrections rather than embedding the ROM table.

Implementation implications:
- This was the implementation gap at the time of the initial firmware trace. The current branch now computes EBS in `SetLevel`, applies it before key-on in mono and poly paths, and refreshes active-note TL on CC#2/CC#4/CC#7/CC#11.
- The BC EG Bias value, EBS sensitivity mapping, nonlinear attenuation curve and carrier-only FC-volume contribution are now implemented. Remaining fidelity gaps are the periodic update/ramp timing and the M776B/M7767-dependent final half-TL rounding.
- DX11 ACED2's direct AT EG Bias is not present in this TX81Z firmware disassembly. Treat it as a separate DX11 extension and establish how it combines with the TX81Z-style BC path from DX11 firmware or hardware evidence.
- `$7D23` is the per-channel remaining BC EG Bias range after breath scaling; `$7D2B` is the per-channel FC-volume range contribution after foot scaling. The EBS/foot combination and algorithm-dependent carrier branches are implemented and covered by tests. Next target is the periodic update/ramp path and exact final rounding.
## TX81Z EBS execution model — implementation status

The TX81Z firmware disassembly (`raybellis/TX81Z/hi.asm`, routines `F_9D68`, `F_A100`, `F_A110`, `F_A68F`) has now been traced far enough to implement the breath/foot contribution to operator total level without embedding Yamaha's 256-byte ROM curve.

Derived arithmetic:
- EBS sensitivity 0..7 maps through the firmware's eight-value sensitivity scale `[0,37,73,110,146,183,219,255]`.
- VCED Breath Controller EG Bias and Foot Controller Volume each map through `MUL_660`: `range = floor(parameter * 660 / 256)`.
- The controller bytes are doubled by the firmware before multiplication. The remaining BC range is `range - floor(range * 2 * breath / 256)`.
- The ROM attenuation curve is `floor(256 - 32*log2(x))` for input `x >= 2`, with `x=0/1` returning 255. Only eleven one-step input corrections differ from that rule; the implementation calculates the logarithm using deterministic Q24 integer repeated-squaring and applies those corrections. The ROM table itself is not copied.
- EBS attenuation is `curve(255 - floor(sensitivity * remainingBCrange / 256))`.
- Foot Controller Volume adds `floor(footRange * 2 * foot / 256)` to carrier operators only. The algorithm/carrier selection agrees with the existing operator map and is tested for algorithms 0 and 4.
- The firmware stores dynamic level contributions in half-TL units, adds them to the base TL, saturates and rounds to the YM2414 7-bit level. Current code uses round-up (`(delta+1)/2`) as the default. The original routine selects the RORA carry from `M776B` bit 1 and the `M7767` countdown state; the timer path decrements that countdown and temporarily skips `F_A68F`. The exact timing/conditions for entering and leaving this state remain open.

Implementation on `research/three-reference-improvements`:
- `src/tx81zopzdriver.cpp` now computes EBS and foot-volume attenuation in `SetLevel` using integer arithmetic; no ROM table or floating-point math is used.
- `src/tx81zengine.cpp` reapplies levels when live CC#2 (breath), CC#4 (foot), CC#7 (volume) or CC#11 (expression) changes. Initial EBS levels are now applied before key-on on both the mono-note and polyphonic note-on paths.
- Driver tests cover zero/half/full breath, foot-volume attenuation and carrier selection for algorithms 0 and 4. Engine tests cover live breath/foot updates while notes are sounding.

Scope and remaining model differences:
- This implements the TX81Z BC EG Bias + EBS path. The TX81Z system option A.Touch→BC routes channel aftertouch into the same breath-controller input; when enabled, incoming CC#2 is ignored. The owner manual also defines Cont. Change modes `off`, `norm`, and `G1–G16` (a global controller input channel). Firmware checks both `SYS_AT` and `SYS_COINF` before routing aftertouch. MiniTX81z still needs runtime system settings for this routing and global-controller mode; these belong in the synthesizer/system UI, not the hardware INI file. Reference: https://www.thesnowfields.com/manuals/Yamaha%20TX81Z.pdf#page=26.
- DX11 ACED2 AT EG Bias is a separate direct-aftertouch extension and is not yet combined with BC EGBias. Do not silently route DX11 aftertouch through TX81Z's A.Touch→BC behavior.
- The TX81Z firmware calls the dynamic update routine periodically and during note handling. MiniTX81z currently refreshes the calculated TL on MIDI controller changes and note-on; firmware slew/ramp timing still needs a separate trace and possible audio-time update implementation.
- The firmware reset path writes `$FE` to its doubled foot-controller buffer, i.e. CC value 127. Both engine constructors now initialise `Foot=127` to match that reset state. The exact scope of firmware resets during program/part changes still needs tracing. The final carry/rounding mode also remains state-dependent and needs device confirmation.

Next steps: finish the F_A68F periodic update/ramp and M776B/M7767 rounding trace; verify foot-controller reset triggers during part/program changes; add runtime TX81Z Cont. Change/A.Touch→BC settings; then research the DX11 ACED2 direct AT EG Bias path independently. Hardware captures remain the best validation for the final TL rounding and live response timing.

## TX81Z EBS update cadence and YM2414 TL ramp control (2026-12-29)

Primary sources:
- TX81Z firmware disassembly: https://github.com/raybellis/TX81Z (hi.asm, routines CMI, F_E963, F_A68F and the MIDI/poll update path).
- Pinned YM2414 reference: https://github.com/nukeykt/YM2414-LLE/blob/8f41d04858a008dae4ac09d99cdfae28d187b6ba/opz_lle.c (TL ramp datapath around lines 1775–1790).

The firmware sets `M776B` bit 1 when an enabled operator has active EBS sensitivity. The Timer-2 counter-match interrupt checks that bit and the `M7767` countdown. While the countdown is nonzero, it decrements it and skips the normal controller/EBS update. At zero, it calls `F_ECFE` and `F_A68F`. The MIDI/poll path arms a count of three, performs the immediate update (with a conditional `F_ECFE` call), and calls `F_A68F` twice. This is a three-interrupt settling window, not a three-stage interpolation.

The final `RORA` in `F_A68F` carries a control bit into bit 7 of the outgoing YM2414 TL register. The LLE confirms bit 7 selects the ramp datapath: set means use the ramp accumulator; clear means load the direct target level. Accordingly, firmware selects direct TL writes while the EBS countdown is nonzero and ramped TL writes once it reaches zero. The lower seven bits are the half-TL accumulator shifted right (floor division); the carry-in is not a rounding-up bit.

Implementation warning: MiniTX81z currently rounds half-TL EBS contributions upward and writes only seven-bit TL values. This is not yet bit-exact. The next change should expose explicit direct/ramped TL writes, use floor half-TL conversion, preserve direct programming on note-on, and model the three-interrupt settling interval before steady-state ramp updates. The exact timer period must be derived from the timer clock and counter configuration before mapping it to software audio frames. No claim of audible equivalence should be made until validated against hardware.


### MiniTX81z implementation update — 2026-12-29

The OPZ driver now has an explicit `SetLevel(..., ramp)` mode. Initial note programming uses direct TL writes (register bit 7 clear); live controller-driven level refreshes set bit 7 to select the YM2414 ramp accumulator. The EBS half-TL contribution now uses floor division, not round-up. Regression coverage checks the full register byte for direct/ramped writes and the corrected midpoint. The engine does not yet reproduce the TX81Z firmware's three Timer-2 interrupt settling window or exact periodic update cadence, so this is a register-mode correction rather than a claim of full timing equivalence. Exact-head CI was pending at commit `59ed38fcd5459352cb2966c495b665d18e44d5ec`.


### TX81Z System Setup bulk SysEx field positions (2026-12-29)

The service manual defines the 27-byte SYS data record following the 10-byte `LM..8976S0` header. Relevant fields are byte 4 Cont. Change (0=off, 1=norm, 2..17=G1..G16), byte 5 Pitch Bend switch (same encoding), and byte 10 AT enable (0/1). Byte 10 maps to firmware `SYS_AT` / A.Touch→BC. The remaining fields are tune (0), basic receive channel (1), transmit channel (2), program-change switch (3), note switch (6), SysEx enable (7), memory protect (8), combine (9), and 16-byte device ID (11..26). Complete bulk message size is 45 bytes: 8 framing/header bytes + 10-byte ASCII ID + 27 data bytes. The separate Parameter Change message uses group 4/subgroup 0 and parameter 123 for System Parameter (124 for Effect Parameter); the single-byte parameter-change payload semantics still need firmware tracing.

Integration direction: add a typed TX81Z System Setup data structure and bulk SysEx codec, then wire byte 4 and byte 10 to the new runtime controller settings and byte 5 to an independent pitch-bend routing setting. Do not add these synthesizer system settings to hardware INI.


### System Setup runtime integration (2026-12-29)

The TX81Z SYS bulk settings now drive the native engine. Cont. Change (SYS byte 4) and Pitch Bend (byte 5) are independent Off/Normal/Global-G1..G16 routes; A.Touch→BC (byte 10) is applied as a separate switch. Global routing channels are encoded as switch values 2..17 → MIDI channels 0..15. `ApplySystemSetup()` validates and updates all three under one engine lock. Pitch bend is no longer routed unconditionally: it now follows its own switch. The SysEx receive path recognizes the System Setup bulk dump before voice-edit formats and breaks the pending ACED/VCED sequence. Firmware's `RX_AFTERTOUCH` checks both `SYS_AT` and `SYS_COINF`; CC#2 is suppressed by `RX_CC_BREATH` when `SYS_AT` is active. This confirms aftertouch-to-breath is dependent on both the AT enable and controller reception switch, not an independent override.


### System Setup UI controls (2026-12-29)

The three verified runtime fields are now editable per tone generator in the encoder UI under MIDI System: Cont. Change, Pitch Bend, and A.Touch→BC. Values are Off/Norm/G1..G16 for the two routing switches, and Off/On for aftertouch conversion. The application retains received settings and applies UI edits immediately to the engine; hardware INI remains unchanged. Other SYS fields are intentionally not exposed until their engine semantics are implemented.


### Cont. Change Off exceptions (firmware refinement, 2026-12-29)

The firmware's `RX_CTL_CHANGE` handler checks CC64 Sustain, CC123 All Notes Off, CC126 Mono On and CC127 Poly On before checking `SYS_COINF`; these four messages bypass the controller-off gate. CC120 All Sound Off is not in the exception list. The engine now preserves these four messages when Cont. Change is Off and suppresses CC120/ordinary controllers. CC126/127 are recognized in the performance engine but their `VCED_POLYMODE` effect is not yet emulated.


### SYS byte 6 — Note Switch

The service manual defines SYS byte 6 as Note On/Off switch: 0=All, 1=Odd, 2=Even. The engine now filters both Note On and Note Off by note-number parity, and the runtime/UI setting is available per tone generator. The filter is applied only to MIDI-channel note entry points; direct internal part-level note calls remain unaffected. This is intended to reproduce the TX81Z's system-level MIDI input filter.


### SYS byte 7 — Exclusive On/Off

SYS byte 7 is `SYS_SYSAVL`, the System Exclusive enable switch. The application retains it and exposes it as MIDI System → Exclusive. When disabled, the current receive callback rejects SysEx. Firmware analysis distinguishes the bulk-data receive gate from parameter-change handling; once parameter-change SysEx is supported, the application must allow that path to change SYS_SYSAVL even while bulk SysEx is disabled.


### TX81Z System Parameter Change message codec (2026-12-29)

The TX81Z Owner's Manual, System Exclusive Data Format (p. 67), defines System Parameter Change as `F0 43 1n 20 7B k d F7`: group 4/subgroup 0, selector 123 for System Parameter, one parameter index byte and one 7-bit data byte. This message has no checksum. The SYS parameter index addresses one of the 27 bytes in the System Setup record.

The codec now exposes typed parse/build helpers and validates the complete framing, channel nibble, selector, index range (0..26), and 7-bit data. Host tests exercise all 16 MIDI channels and all 27 SYS parameter indices, plus malformed and out-of-range inputs. Application routing is intentionally not part of this codec commit; it remains to be integrated with the System Setup runtime/UI state. In particular, SYS byte 7 must be allowed to turn Exclusive back on even when bulk SysEx reception is disabled, so the receive gate must distinguish this short parameter-change format from bulk messages.


### System Parameter Change runtime routing (2026-12-29)

The application now recognizes System Parameter Change before checking the bulk SysEx enable flag. It applies the currently implemented System Setup bytes 4, 5, 6, 7, and 10 via the existing runtime/UI state setter. This specifically preserves the ability to re-enable bulk reception using SYS byte 7 while bulk dumps are disabled. Unsupported SYS byte indices are rejected until their behavior is implemented; no patch data or hardware INI is modified.

## System Parameter Change receive-channel semantics — 2026-12-29

The Yamaha TX81Z Owner's Manual (System Exclusive Data Format, printed p.67) and Service Manual define the `1n` byte in the System Parameter Change message as the **Basic Receive Channel**, not merely an arbitrary MIDI channel tag. The message is `F0 43 1n 20 7B k d F7`. References:
- Owner's Manual: https://www.stanleyhallstudios.co.uk/manuals/docs/yamaha/tx_81z_manual.pdf#page=68
- Service Manual: https://mgregory22.me/tx81z/files/Yamaha_TX81Z_ServiceManual.pdf#page=16

The parser retains this nibble in `TSystemParameterChange::Channel`. The current application handler does not yet enforce it; it applies the parameter to the tone generator selected by the MiniDexed SysEx callback. This is an open compatibility issue, not a confirmed defect in a known callback configuration.

The firmware disassembly has distinct `SYS_MIDBCH` (basic receive channel) and `SYS_MIDTCH` (basic transmit channel) fields. This confirms that the receive/transmit system channels are separate settings. MiniTX81z's existing `m_nMIDIChannel[t]` is used by MiniDexed as a per-tone-generator MIDI input filter and must not be assumed to represent Yamaha's Basic Receive Channel without tracing callback dispatch and performance-mode semantics.

**Do not add a simple `parameterChange.Channel == m_nMIDIChannel[t]` check yet.** First establish how Yamaha's Basic Receive Channel interacts with performance-part receive channels and how MiniDexed assigns incoming SysEx to tone generators. Then model SYS byte 1 and test matching, nonmatching, Omni/disabled states and the bulk-Exclusive-off exception. The current System Parameter Change implementation deliberately supports only SYS bytes 4, 5, 6, 7 and 10; all other indices remain rejected.


## Basic Receive Channel dispatch correction — 2026-12-29

Firmware disassembly confirms that `SYSEX_CHK_CHAN` checks the low nibble of Yamaha SysEx channel byte against `SYS_MIDBCH`; `SYS_MIDBCH == 16` accepts all channels. The same routine accepts the Yamaha 0n bulk-data and 1n parameter-change families before comparing the channel. `SYS_MIDBCH` and `SYS_MIDTCH` are distinct RAM symbols for Basic Receive Channel and Transmit Channel.

MiniTX81z previously routed every SysEx message to every TX81Z tone generator because the MiniDexed MIDI dispatch condition included an unconditional TX81Z exception. This was broader than Yamaha behavior. The branch now keeps a per-TG Basic Receive Channel (default raw value 0/channel 1), matches SysEx against it, and treats raw value 16 as Omni. SYS bulk byte 1 and System Parameter Change index 1 update this state; the channel is checked against the old setting before a parameter-change update is accepted.

The Basic Receive Channel is not the same as a performance part's MIDI Receive Channel. Performance note routing remains per part; the new system setting gates SysEx. Single-mode note/program-change behavior remains outside the current TX81Z performance-engine model.

The MIDI System UI had a separate guard defect: the handler returned for parameter indices >=3, leaving Note Switch and Exclusive visible but nonfunctional. The guard now permits all six exposed controls, and Basic Rcv Ch is added as the sixth menu entry. Helper tests cover every legal basic channel against all 16 incoming channels and invalid values. Exact-head host and Pi CI are pending; see the continuation log before treating this change as validated.


## Resume checkpoint — Basic Receive Channel validation complete (2026-12-29)

- Exact source head: `f2f4b4d13626f685c6207aec999384ae9b3ffac9`.
- Host tests: [52423302381](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423302381) **SUCCESS**.
- Raspberry Pi matrix: [52423302380](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52423302380) **SUCCESS**. Both 32-bit and 64-bit kernel build jobs passed and artifact combination completed successfully.
- This validates compilation and host regression coverage for Basic Receive Channel matching, per-TG SysEx dispatch, runtime SYS byte 1, and the MIDI System UI guard correction. It does not establish audio equivalence or physical MIDI/audio behavior on the user's Pi and TX81Z.
- Next priority: trace and implement the remaining System Setup fields one at a time, beginning with Transmit Channel and Program Change Switch only after confirming firmware behavior. Preserve the distinction between Basic Receive Channel, performance-part receive channels, and MiniDexed's hardware MIDI input mapping. Add focused application-level tests around the SysEx dispatch seam if possible.
- Do not change hardware INI semantics; do not merge or retarget PR #2. PR #2 remains open/draft against `DX11`.


## Follow-on firmware trace — Transmit Channel and Program Change Switch (2026-12-29)

Reference source: `raybellis/TX81Z`, pinned commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, files `inc/ram.asm` and `hi.asm`.

- `SYS_MIDTCH` is explicitly labelled Transmit Channel in `inc/ram.asm`; firmware masks it to 0..15 during system-parameter validation. MIDI transmit routines use it as the channel nibble for Program Change, Control Change, and multiple outgoing Yamaha SysEx headers. This is not the Basic Receive Channel and must not be conflated with MiniDexed's incoming MIDI channel mapping.
- `SYS_PCINF` is Program Change Switch, with valid values 0..2 (from `T_PARAM_RANGE`). Firmware reset sanitization clamps values >=3 to Off.
- In `RX_PGM_CHANGE`, value 0 exits immediately. Value 1 follows the common path: it requires the incoming channel to match `SYS_MIDBCH` (or Omni), then uses the stored per-channel `PROG_CHANGES` entry and current mode/assignment state to invoke program-change handling.
- Value 2 takes a distinct branch before that Basic Receive Channel comparison. It checks per-channel program-change state and the active part/assignment mask, then iterates selected parts and applies the stored program selection to them. This is materially different from value 1; do not implement both as the same per-part program-change action.
- This trace establishes distinct firmware paths but does not yet fully establish the user-facing Com/Ind semantics or every mode transition. Do not expose or implement SYS byte 3 until the branch behavior is reconciled with the Owner's Manual's Off/Com/Ind descriptions and MiniTX81z's performance assignment model.
- No source behavior was changed in this audit. Next: trace `F_D052`, `F_C95A`, `F_C972`, `F_8A08`, `F_8A64`, and `F_8A81`, then model SYS byte 2 transmit-channel effects across outgoing MIDI and SysEx paths. Keep the settings in runtime/UI, never hardware INI.


## Firmware trace — Program Change modes and transmit-channel coverage (2026-12-29)

Reference: `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, principally `hi.asm` and `inc/ram.asm`; Owner's Manual System Setup, pp.25–26: https://audioschematics.dk/wp-content/uploads/media/manuals/instruments/tx_81z_manual.pdf#page=26.

### Program Change Switch (SYS byte 3)

The Owner's Manual defines the values as Off, Common and Individual, which correspond to firmware `SYS_PCINF` values 0, 1 and 2:

- **Off (0):** ignore incoming Program Change.
- **Common (1):** the incoming Program Change is checked against the Basic Receive Channel (`SYS_MIDBCH`, with Omni accepted), then looked up in the common Program Change Table. In Single mode, the table selects a voice or performance. In Performance mode, a mapped voice/performance can change the overall selection, including switching to Single mode for a voice selection.
- **Individual (2):** the firmware takes a distinct path before the Basic Receive Channel check. In Performance mode it uses the current part/assignment mask (`M00DA`) and applies the table's voice selection separately to selected instruments. Performance-number entries are ignored in this mode while already in Performance mode, as stated in the Owner's Manual. In Single mode it falls back to the common path.

The assembly supports this distinction: `RX_PGM_CHANGE` branches on `SYS_PCINF`; the Individual path iterates the active assignment mask and calls `F_D052`. `F_D052` updates the selected part's voice-number field in `PFM_EDIT_BUF`, marks the performance edited when it changes, and reloads the part's voice. The Common path checks `SYS_MIDBCH`/Omni and follows the common table-selection path. This is now sufficient to identify the user-facing semantics; it is not sufficient to port the original front-panel selection machinery wholesale. The `F_8A08`, `F_8A64`, `F_8A81`, `F_C95A`, and `F_C972` helpers also manage mode-dependent selection/refresh state and should not be copied without further isolation.

### Transmit Channel (SYS byte 2)

`SYS_MIDTCH` is a 0..15 channel index (MIDI channels 1..16 in the UI). The pinned firmware uses it in these transmit paths:

- Program Change status byte: `SYS_MIDTCH | 0xC0` in `MIDI_SEND_PGM_CNG`.
- Control Change status byte: `SYS_MIDTCH | 0xB0` in `MIDI_SEND_CC`.
- Yamaha SysEx channel/header byte in the SCED/VCED, PMEM, PCED, MCOCT/MCRTE, and SYS bulk transmit routines.
- System Setup dumps transmit the Transmit Channel value in the Yamaha channel/header position and include all SYS parameter bytes in the payload.

The outgoing Program Change helper also suppresses transmission when Program Change Switch is Off, when Exclusive is enabled, or while the internal `M00CC` receive/edit guard is active. Control Change output has its own Cont. Change switch behavior and special-message exceptions. Therefore a future runtime Transmit Channel implementation must route all Yamaha-generated MIDI and SysEx headers through one per-TG channel source; changing only Program Change output would be incomplete. It must not alter the incoming MIDI hardware mapping or Basic Receive Channel.

No runtime code was changed in this research checkpoint. Next implementation step: locate every MiniTX81z outgoing MIDI status and Yamaha SysEx header construction point, introduce a narrowly scoped per-TG TX81Z Transmit Channel accessor, and add host tests for channel values 1..16 across Program Change, Control Change and representative SysEx output paths. Then expose SYS byte 2 as runtime/UI state and verify bulk System Setup load plus System Parameter Change routing. Keep it out of hardware INI and voice/performance payloads.


## Implementation checkpoint — Transmit Channel (SYS byte 2), exact-head CI passed (2026-12-29)

Exact branch head `bd97e145fc1f65792332a84a09867347023ae93d` passed host workflow [52426477475](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52426477475) and complete Raspberry Pi matrix workflow [52426483658](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52426483658). The Pi workflow built 32-bit Pi 1/2 and 64-bit Pi 3/4/5 kernels, combined the artifacts, and completed successfully.

The application now retains SYS byte 2 in per-TG runtime state, loads it from System Setup bulk data, applies System Parameter Change index 2, and exposes it in MIDI System UI as Transmit Ch (raw 0..15, displayed channels 1..16). The existing voice-edit SysEx export path uses this state for the Yamaha channel nibble. Tests exercise VCED message building for every channel and preserve Transmit Channel in a System Setup codec round trip.

**Coverage warning:** this is not yet full outbound Transmit Channel emulation. The application-level outgoing voice-edit SysEx path is covered, but no integrated Program Change or Control Change transmitter has been wired to this state, and other bulk-dump emission paths must be inventoried before claiming complete coverage. Codec builders accepting a channel argument do not prove that runtime emission paths select the configured channel.

SYS byte 3 Program Change Switch remains research-only. Firmware shows genuinely different Off/Common/Individual paths; the existing app's MIDI Program Change dispatch does not yet implement the common table or firmware's active-part assignment mask. Keep the feature disabled/unimplemented until that behavior is modelled rather than approximated.


## Program Change Table S1 codec and firmware semantics — 2026-12-29

Firmware reference pinned to `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad` (`hi.asm`, `inc/ram.asm`).

- `PROG_CHANGES` is a 128-byte table at firmware RAM address `$7571`, initialized as identity mapping 0..127.
- S1 bulk SysEx identifier is `LM  8976S1`. The universal-edit header uses subtype `0x7E`, size fields `0x02 0x0A`, with 10-byte identifier plus 256 packed data bytes (266-byte payload; 274-byte complete message).
- Each 8-bit entry is encoded as two 7-bit bytes in this order: first byte is the original high-bit flag (0 or 1), second byte is the low seven bits. Decode as `(firstByte << 7) | secondByte`. Firmware sender and receiver routines independently confirm this order.
- Table values 0..0x9f select voices; 0xa0..0xb7 select performances 0..23; values >=0xb8 are sanitized to zero during firmware initialization.
- Firmware Program Change Switch is SYS byte 3: Off (0), Common (1), Individual (2). Common applies Basic Receive Channel/Omni filtering and the common table path. Individual in Performance mode uses the channel-to-part assignment mask and applies table-selected voice numbers to selected parts; performance targets are ignored in that mode. Individual falls back to the common path in Single mode.
- Normal channel-to-part mask construction selects performance parts with `MaxNotes > 0` whose Receive Channel matches the incoming channel, with Omni parts included for all channels. MiniTX81z's current per-part loop matches this normal construction. The special firmware `PFM_EDIT_ASSIGN` branch stops after the first eligible part and is not yet modelled.
- Individual voice changes flow through `F_D052`, which updates the part's voice-number field in `PFM_EDIT_BUF`, marks the performance edited if changed, and reloads the selected voice. Related selection helpers have additional mode/UI side effects and should not be copied wholesale.

Implementation status at code HEAD `28031198359dec16fa99ba8c460673b35606810b`: S1 parser/builder codec and host tests are present; runtime table storage, incoming S1 dispatch, and Program Change Switch integration are not. The codec round-trip tests cover all 128 entries and malformed marker/checksum/length cases. See `docs/DEVELOPMENT-CONTINUATION.md` for exact CI run state and the next implementation sequence.


## Runtime S1 Program Change Table receive path — 2026-12-29

Code HEAD `3516684e324fcb2ea05b9015fbd492ef0ca6143f` adds an identity-initialized `CTX81ZSysEx::TProgramChangeTable` object per tone generator. It supports bounded lookup, reset, and atomic S1 SysEx loading (parse into a temporary buffer before replacing the active table). `CMiniDexed::checkSystemExclusive()` now dispatches valid S1 dumps after the bulk Exclusive gate, with the existing Basic Receive Channel/SysEx channel check applied first; successful S1 receipt breaks the pending ACED2/ACED/VCED sequence. Invalid dumps do not change the table. Tests cover defaults, full-table load, reset, bounds/null handling and invalid-load preservation.

Host CI passed on the code HEAD: push run 52474874643 and PR run 52474881823. Pi build run 52474881787 was still running when this entry was written: Pi 2 32-bit and Pi 3/4/5 64-bit builds succeeded; Pi 1 and final 32-bit artifact packaging were pending. See `docs/DEVELOPMENT-CONTINUATION.md` for the exact continuation backlog.

Firmware receive-path detail from `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`:
- SYS byte 3 (`SYS_PCINF`) values: 0 Off, 1 Common, 2 Individual.
- Common checks Basic Receive Channel/Omni and looks up `PROG_CHANGES`; values >=0xA0 select a performance, while lower values enter the voice path. Single and Performance modes have distinct helper paths.
- Individual in Single mode falls back to Common. In Performance mode values >=0xA0 are ignored; lower values are applied to parts selected by the current channel mask `M00DA`.
- `F_995A` constructs per-channel masks from nonzero-MaxNotes parts and Receive Channel/Omni. `PFM_EDIT_ASSIGN` terminates the part scan early.
- `F_D052` writes the target to part PCED offset +2 (voice LSB), marks the performance edited and reloads the voice; it does not directly update offset +1. This differs from the application's current combined bank/voice abstraction unless further firmware packing/indexing analysis proves equivalence. Resolve `GET_VOICE_PTR_A`, PCED/PMEM encoding and targets 128..159 before implementing Individual mode.

Program Change runtime handling is not yet connected to the newly received table. SYS byte 3 state/UI and Common/Individual mode semantics remain backlog items. PR #2 remains open/draft against DX11. No physical hardware test has been performed.


## SYS Program Change Switch state and UI — 2026-12-29

The firmware's reset routine `F_96C4` in `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad` sets `SYS_PCINF` to 1. Therefore MiniTX81z initializes the new per-TG Program Change Switch state to **Common (1)**. The application now applies SYS byte 3 from System Setup, handles System Parameter Change index 3 (values 0..2), and exposes Off / Com / Ind in the MIDI System menu.

Host CI passed on code HEAD `399ba3f228eab22b077a1241ce05e1e8ef1590a6`: push run 52475546355 and PR run 52475553791. Pi matrix run 52475553759 was still in submodule retrieval at the time of this note. The previous S1 table receive integration code HEAD `3516684e324fcb2ea05b9015fbd492ef0ca6143f` has a complete successful Pi 1/2/3/4/5 matrix and combined artifact (run 52474881787).

Important limitation: Program Change Switch state is not yet consulted by the MIDI Program Change receive handler, and the S1 table is not yet used for program lookup. Off/Common/Individual behavior remains unimplemented. Resolve the firmware's Common/Individual mode paths, Single/Performance transitions, `F_D052` voice field semantics and `PFM_EDIT_ASSIGN` handling before implementing it. PR #2 remains open/draft against DX11; no hardware audio/MIDI test has been performed.


## Flat Program Change voice index — 2026-12-29

Firmware `GET_PVOICE_PTR_B` in `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad` establishes the S1 voice target range as a flat 160-entry index: 0..31 addresses the 32 user voices; 32..159 addresses the 128 ROM presets (subtract 32 to index ROM); >=160 resolves to the INIT voice. Thus the valid S1 voice target range 0..0x9f corresponds exactly to MiniTX81z's five 32-voice banks. The app's combined part index `VoiceNumberMSB * 128 + VoiceNumber` and UI bank/program pair can represent this flat index as `bank=target/32`, `program=target%32`.

Correction/clarification: `GET_VOICE_PTR_A` is the destination pointer for a part's VCED edit buffer (part index × 110), not the voice lookup. `GET_PVOICE_PTR_B` is the voice lookup used by `F_D06A` after `F_D052` writes the table target to PCED part offset +2. MiniTX81z's existing `ProgramChangeChannel(channel, program, bankOffset)` is not equivalent because it applies the part's CC bank state as an offset and accepts only a 0..31 program. A TX81Z-specific absolute flat-target method will be required.

Unresolved compatibility detail: the firmware's PCED sender masks every raw edit-buffer byte with 0x7f, while `F_D052` writes the full 0..159 target to offset +2 and does not directly modify offset +1. Verify how targets 128..159 are serialized into PCED/PMEM and reloaded before deciding how to map them into MiniTX81z's separate VoiceNumberMSB/VoiceNumber fields.


## TX81Z microtuning — stored data exists, synthesis application is missing

The performance model already preserves the TX81Z microtuning fields:
- PCED part parameter 11: per-instrument Micro Tune Enable.
- PCED global parameter 96: Micro Tune Table (0..12).
- PCED global parameter 99: Key for Micro Tune (C..B).
- PMEM packing/unpacking preserves these fields, and the generic SysEx layer already recognizes the user Octave (`LM  MCRTE0`, 24 bytes) and Full Keyboard (`LM  MCRTE1`, 256 bytes) bulk formats.

The current engine does **not** apply these fields to note pitch. `CTX81ZOPZDriver::SetPitch()` receives the note, pitch bend, PEG and portamento offsets, but no microtuning table or key. The per-TG storage and receive path are now implemented: `TUserMicroTuning` retains the raw 12-entry and 128-entry user tables, loads each transactionally, and exposes indexed entries; `checkSystemExclusive()` dispatches `MCRTE0` / `MCRTE1` only after the normal TX81Z channel and bulk-Exclusive gates. The bytes are intentionally preserved as received; semantic normalization and pitch lookup are not yet implemented. Do not describe microtuning as synthesis-supported merely because the user tables are retained.

### Yamaha manual and firmware findings

- The TX81Z Owner's Manual says there are 13 tables: 11 presets plus editable User Octave and User Full tables. A performance selects one table and each of its eight instruments independently enables/disables its use. When enabled, the instrument plays the pitch specified by that table; when disabled, it uses equal temperament. The table-selection parameter is 0..12, and the root key is a separate C..B field.
- The Service Manual's bulk format gives User Octave as 12 two-byte entries (24 bytes) and User Full as 128 two-byte entries (256 bytes). These are not arbitrary opaque byte arrays.
- In pinned firmware `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, routine `F_C7A1` clamps the first byte of each pair to `0x0D..0x6C` and masks the second byte to six bits. Routine `F_890E` indexes the Full table by MIDI note (two bytes per key), or the Octave table by pitch class, and shifts the second byte left by two before returning the pitch pair. This strongly indicates an encoded target pitch of semitone number plus a six-bit fractional semitone (1/64-semitone resolution), with the first byte biased by 13. It is a firmware-derived representation, not an assumption about the SysEx bytes.
- The selector mapping is now established from firmware: PCED value 0 selects User Octave, value 1 selects User Full, and values 2..12 select the 11 ROM presets. In performance mode, `HI_CALL_03` routes values below 2 to the user-table path; values 2..12 are reduced by 2 and passed to `F_969B`, whose `DVEC_9703` contains exactly 11 preset-table pointers (`D_9719` through `D_9809`). `F_890E` indexes the Full table by note number when selector=1; otherwise it uses the 12-entry octave working table.
- The preset path passes PCED Key (0..11) to `F_969B` for root-key transformation. The user-table path bypasses that preset transformation, so do not apply the Key field to User Octave/Full by assumption. The exact four-group key-transform table `D_9821` and its arithmetic are still being decoded; preset names/order beyond the firmware pointer order also need to be mapped before implementing lookup behavior.

### Next implementation gates

1. Add a typed, validated runtime representation for the 12-entry Octave and 128-entry Full tables. Validate each pair against the firmware's bounds and preserve all data transactionally on malformed SysEx.
2. Add per-tone-generator table storage and receive dispatch for `MCRTE0` / `MCRTE1`, respecting the existing TX81Z SysEx channel and Exclusive gates.
3. Trace all 13 table selector values, root-key mapping and octave-table transposition from `F_969B`, `HI_CALL_02`, `F_890E` and the firmware preset data. Do not approximate the presets with a generic cents table.
4. Only then pass a resolved microtuning pitch offset into the common SetPitch path so note-on, pitch bend, PEG and portamento remain composable. Microtuning must be per part and must not alter voice or performance SysEx data.
5. Keep microtuning data out of hardware INI. No real TX81Z comparison has been performed.


## PCED SysEx voice-number packing — firmware trace (2026-12-29)

The TX81Z firmware's `SEND_SYSEX_PCED` does not transmit the 110-byte internal performance edit buffer verbatim. For each of the eight 12-byte part records, it shifts raw byte 1 left and carries raw byte 2 bit 7 into wire byte 1 bit 0. Firmware receive routine `C_D830` reverses that packing. The codec now performs the same conversion in `ParsePerformanceEdit` and `BuildPerformanceEdit`.

Equations:
- Wire: `w1 = (r1 << 1) | (r2 >> 7)`; `w2 = r2 & 0x7f`.
- Raw: `r1 = w1 >> 1`; `r2 = w2 | ((w1 & 1) << 7)`.

This is why a raw voice target 128..159 is represented by raw byte 1 = 1 and raw byte 2 = 0..31, but its SysEx wire bytes are byte 1 = 2 and byte 2 = 0..31. The codec tests now cover 0, 127, 128, and 159 and reject invalid packed byte-1 values. The reference is pinned at `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm` routines `SEND_SYSEX_PCED` and `C_D830`.

This corrects the PCED codec representation only; incoming Program Change behavior remains incomplete.


## Absolute Program Change target primitive and routing trace (2026-12-29)

The engine now exposes `ProgramChangeVoiceTarget(partNumber, voiceTarget)`, which selects one part using the TX81Z's absolute flat 0..159 voice index rather than the MiniDexed bank-offset API. It is lock-protected, preserves all other part fields, releases notes on voice change, validates the performance voice budget, and rejects targets >=160. Host tests cover 127, 128, 159, 160, and invalid part indices. Host push run `52478368153` and host PR run `52478375901` both passed.

Firmware `F_995A` builds the Performance-mode channel mask from active parts (`MaxNotes != 0)), including omni parts in every channel. If `PFM_EDIT_ASSIGN` is nonzero, the firmware exits the part scan after the first iteration, so this is a special assignment mode that must not be treated as normal channel matching. In Individual Program Change mode, firmware ignores S1 table values >=0xA0 and applies the absolute voice target to each part selected by `M00DA`. The application still lacks an explicit Single/Performance operating-mode state, so no incoming Program Change behavior has been claimed complete.


## PCED/PMEM voice-target field mapping correction (2026-12-29)

Firmware source `inc/ram.asm` and `hi.asm` proves that the complete 0..159 voice target is stored in raw PCED part byte +2; raw byte +1 is clamped to zero. `F_D052` writes the table target to +2 and `LOAD_INSTRUMENTS` reads +2. `D_CLAMP_PCED` confirms the maximum of +2 is `0x9F`. The PCED SysEx serializer carries +2 bit 7 in wire byte +1 bit 0, and receive routine `C_D830` restores it.

Firmware `LOAD_PFM` maps PMEM byte 0 bit 4 into raw PCED byte +2 bit 7 and PMEM byte 1 low seven bits into raw PCED byte +2 bits 0..6; `SAVE_PFM` reverses this. The application model has been corrected accordingly: `TPart::VoiceNumberMSB` is derived from raw byte +2 bit 7, `VoiceNumber` from its low seven bits, raw byte +1 remains zero, and PMEM continues to store the split representation. This supersedes the earlier mistaken interpretation that raw PCED byte +1 itself held the voice MSB.

Host push run `52479309181` and host PR run `52479319534` both passed at code/test head `f8df2393a3fbb3d53f7c4a23c1828ad56f3f6d89`. Individual-mode engine routing now has a tested channel-mask primitive including Omni, inactive parts, and Assign Mode early termination; MIDI dispatch is not yet wired to it.


## Common-mode Program Change firmware path (2026-12-29)

Firmware trace: `RX_PGM_CHANGE` → `F_8A81` → `F_B784` for Common voice targets 0..159. `F_B784` sends the outbound Program Change, updates the global current voice index via `HI_CALL_19`, loads that voice into global `VCED`, refreshes edit-buffer/range/display state, and recalculates the voice engine. It does not write the eight per-part voice targets in `PFM_EDIT_BUF`; Common mode must not be implemented as an all-parts assignment.

For Common performance targets 160..183, firmware routes through `F_8A64` → `F_B7C3`: it sends outbound PC program `target + 32 - 160`, loads the selected PMEM performance using `F_AEFF` and `LOAD_PFM_X`, emits PCED, and reloads all eight part instruments. Individual mode in Performance mode ignores performance targets and uses `M00DA`; Individual in Single mode falls back to Common.

The application still lacks an explicit Single/Performance mode state and a global Single-mode VCED selection state. Common mode remains unimplemented until those are added. The SYS Program Change Switch is not a substitute for operating mode.


## Common voice-selection primitive

`CTX81ZEngine::ProgramChangeCommonVoiceTarget(0..159)` now loads the selected flat user/ROM voice into the global VCED edit buffer, without changing any of the eight PCED part voice assignments. This matches the firmware `F_B784` Common voice-selection path. Host push run `52479810881` and host PR run `52479819490` passed at code/test head `75f3f4e017f2cd587776ccdfba6ee67946644cf2`.

This remains a primitive, not an incoming MIDI dispatch implementation. Single/Performance operating mode is not yet modelled, and the engine's note path does not yet use the global edit buffer as a Single-mode sound source.


## Operating-mode research update (2026-12-29)

Firmware `RX_NOTE_ON/OFF` filters by SYS Note Switch and then iterates the firmware's `M00DA` part mask. `M7772` controls the current operating/UI mode; Program Change accepts only values `0x02` and `0x06`, while note-on has a distinct branch when `M7772 & 3 == 2`. This is not yet safely reducible to a Single/Performance boolean. The C++ engine's NoteOnChannel currently scans the current performance's eight parts and does not render from the global VCED edit buffer. Do not connect S1 table dispatch until mode transitions, M00DA mask construction, and Single-mode note rendering are established.

## Performance and Single-mode note-mask refinement (2026-12-29)

The pinned firmware disassembly provides a more exact boundary between the two routing paths:

- `PFM_EDIT_ASSIGN` is explicitly the Performance Edit buffer's Assign Mode field (`inc/ram.asm`: `PFM_EDIT_ASSIGN = PFM_EDIT_INST_END + 1`). It is not an unrelated UI flag.
- In Performance mode (`M7772 & 0x04 != 0`), `F_995A` scans the eight 12-byte part records. A part contributes its bit only when its enable byte is nonzero. A Receive Channel of 16 (Omni) invokes `F_99DE`, adding that part bit to all 16 channel masks; otherwise its bit is added only to its selected channel mask.
- The firmware checks `PFM_EDIT_ASSIGN` after each part iteration and terminates the scan when it is nonzero. This includes the first iteration even if part 0 is disabled or its receive channel does not match. `RX_NOTE_ON` and `RX_NOTE_OFF` both consume the resulting `M00DA` mask.
- The engine now mirrors that rule in both `NoteOnChannel` and `NoteOffChannel`. The same early-stop rule was already applied to the Individual Program Change mask primitive. Regression coverage verifies the two-part match and the nonmatching first-part cases.
- Host push workflow `52480929359` for exact head `46cc5c9967f6cbdb2b1f8d6c7618af849319a68e` passed (`host-tests` job SUCCESS). PR host workflow `52480938989` was still in progress at the last check. Pi build workflow `52480938987` was queued and is not being awaited.

Single/non-Performance mode is still a separate unresolved path, not a special case that can safely be represented by the current eight-part loop:

- When `M7772 & 0x04 == 0`, `F_995A` builds channel masks from `SYS_MIDBCH` (Basic Receive Channel/Omni), rather than each performance part's Receive Channel.
- In that branch the firmware normally adds the first part bit; it conditionally adds a second bit only when `M7774 == 0x1A` and `M7788 != 0`. The exact user-visible mode/state that makes this combination active still needs to be identified.
- `NOTE_START` uses `GET_VOICE_PTR_A`, which resolves to `VCED + instrument * 110`. The note-start path has distinct logic depending on the Performance bit and Assign mode. The application currently stores a global edit-buffer voice but does not yet render Single-mode notes from it.
- `RX_NOTE_ON` also has a UI transition branch when `M7772 & 3 == 2` (writes `M006E`, `M00AE`, and clears LED2). This is another reason not to collapse `M7772` into a simple two-state enum.
- Do not wire incoming S1 Program Change or Common-mode MIDI dispatch into the note engine until the Single-mode mask, instrument/VCED buffer ownership, and mode transition states are traced end-to-end.

## CC#126/127 mode scope (2026-12-29)

The firmware trace for the previously open Mono On / Poly On behavior is now narrowed:

- `RX_CTL_CHANGE` exempts CC64, CC123, CC126 and CC127 from the `SYS_COINF` Cont. Change Off gate. CC120 remains suppressed by that gate.
- `RX_CC_MONO_ON` and `RX_CC_POLY_ON` immediately return when `M7772 & 0x04` indicates Performance mode. These messages affect the Single/global voice path only; they are not per-performance-part mode switches.
- In Single mode, both handlers accept only the `SYS_MIDBCH` Basic Receive Channel, unless that setting is Omni (16).
- CC126 requires data value exactly 1. If the current `VCED_POLYMODE` is already nonzero, or the data value is not 1, firmware routes to `RX_CC_ALL_NOTES_OFF`; otherwise it sets `VCED_POLYMODE=1`.
- CC127 clears `VCED_POLYMODE` only when it is currently nonzero; otherwise it routes to `RX_CC_ALL_NOTES_OFF`.
- A successful mode change runs `HI_CALL_00`, `HI_CALL_01`, clears `M005A`, then enters `C_CE92` for voice-engine refresh.
- `inc/ram.asm` defines `VCED_POLYMODE = VCED_PARAMS + 11` (the live global VCED buffer), confirming that this is not a Performance part's Assign Mode field. Do not map CC126/127 to `TGlobals::AssignMode` or apply them to all eight performance parts.
- The current engine accepts CC126/127 as controller exceptions while Cont. Change is Off, but does not yet implement this Single-mode `VCED_POLYMODE` state transition. Keep it on the backlog until Single-mode note rendering and global edit-buffer ownership are implemented.

## Single-mode live-voice buffer layout: implementation boundary (2026-12-29)

A further source check establishes why the existing Performance allocator cannot simply be reused for Single mode:

- The firmware RAM map labels `VCED` as **8 × 110 bytes of live voice data** (`inc/ram.asm`, around lines 58–71), not a lone 110-byte global voice object. `VCED_OPS` and `VCED_PARAMS` are offsets within the currently selected 110-byte instrument record; `VCED_POLYMODE` is at `VCED_PARAMS + 11`.
- In the Single/non-Performance branch, `F_995A` builds the receive-channel mask from `SYS_MIDBCH` (or all 16 channels for Omni). The normal path activates the first instrument bit. It may activate a second instrument bit only when `M7774 == 0x1A` and `M7788 != 0`; it then stops after two bits.
- `RX_NOTE_ON` iterates the resulting `M00DA` bitmask and calls `NOTE_START` once per selected instrument. The note-start helper resolves the voice pointer through `GET_VOICE_PTR_A`, which addresses the corresponding 110-byte record inside the eight-record `VCED` area.
- This is materially different from the current software model's single `m_EditBufferVoice` plus eight Performance part voices. A faithful Single-mode implementation needs an explicit representation and lifecycle for the live instrument records, and a grounded interpretation of the second-instrument condition; it must not alias these records to Performance part assignments.
- `M7774` is a broad UI/editor state variable, and `M7788` is a context-dependent editor field/state. Their condition at `F_995A` cannot yet be safely exposed as a simple Dual/Split switch. Trace the transitions that set these fields and their relationship to the relevant edit screen before modeling the second instrument.
- Consequently, Basic Receive Channel (SYS byte 1) is currently parsed and retained by `CMiniDexed`, but its Single-mode note-routing effect is not yet applied in the engine. Do not apply it globally to Performance-mode note reception, where per-part Receive Channel and the Performance Assign mask are authoritative.
- Firmware locations: pinned `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`; `inc/ram.asm` VCED definitions, `hi.asm` `F_995A`, `RX_NOTE_ON`, `NOTE_START`, and `GET_VOICE_PTR_A`.

## Live-instrument voice storage foundation (2026-12-29)

The engine now has an explicit eight-slot live-instrument voice store, separate from both `m_EditBufferVoice` and `m_CurrentPerformance`:

- `SetLiveInstrumentVoice(instrument, voice)` validates the supplied decoded voice's global and four operator parameter views, then atomically replaces only the requested live slot.
- `GetLiveInstrumentVoice(instrument, out)` returns a copy only when that slot has been initialized.
- Slot indices are 0..7; invalid indices and null output pointers are rejected.
- The store is intentionally not automatically populated from `LoadVoiceEdit`, Performance PCED, or incoming MIDI. The firmware's live-record lifecycle and its Single/Performance mode transitions still need to be traced before defining those relationships.
- Tests cover all eight independent records, uninitialized reads, invalid indices, and isolation from the global edit buffer and Performance part voice assignments.

This is a decoded voice-object storage layer, **not** a byte-for-byte implementation of the firmware's internal 110-byte VCED records and not yet a Single-mode note allocator. The internal 110-byte layout, including derived/runtime fields, still needs a separate mapping before claiming firmware memory-layout equivalence.

### Performance-to-live-record refresh semantics

The firmware trace was extended to `F_B805` / `LOAD_INSTRUMENTS` (`hi.asm`, lines 7380–7412):

- `F_B805` disables the relevant timer interrupt, calls `LOAD_INSTRUMENTS`, then recalculates ranges and refreshes the engine.
- `LOAD_INSTRUMENTS` iterates all eight instrument indices, reads each raw PCED voice target from part record offset +2, resolves the stored voice through `GET_PVOICE_PTR_B`, resolves the destination live record through `GET_VOICE_PTR_A`, and calls `LOAD_VOICE_X`.
- `GET_VOICE_PTR_A` computes `VCED + instrument * 110`. `GET_PVOICE_PTR_B` maps targets 0..31 to user voices, 32..159 to ROM voices, and >=160 to the firmware INIT voice.
- The engine now exposes `RefreshLiveInstrumentVoicesFromPerformance()`, which mirrors the eight-part selection as decoded `CTX81ZVoice` objects. It stages all eight voices before replacing any slot, so a missing bank voice cannot leave a partially refreshed array.
- This refresh is explicit rather than automatically called from every performance/edit transition. The exact set of firmware call sites and their relationship to all app mode transitions still need to be mapped before automatic synchronization is added.
- The software refresh requires the referenced voices to be present in the loaded banks; unlike firmware, it currently returns failure rather than synthesizing the INIT voice fallback. This is intentional and transactional.

The eight-slot object store remains a high-level decoded model; it does not claim to reproduce the firmware's complete 110-byte internal record layout or derived fields.

Additional refresh call-site evidence at the same pinned firmware revision:

- Startup calls `LOAD_INSTRUMENTS` only when the current mode has the Performance bit set (`hi.asm` around lines 317–324).
- The principal refresh wrapper is `F_B805`; callers include the performance-selection/edit flows around `C_B1AE`, `F_B7C3`-related UI paths, `C_C14B` / `C_C16C`, and voice/performance editor update paths around lines 11767 and 11856.
- This confirms that live-record refresh is tied to Performance-mode entry and selected Performance/editor transitions, not every generic edit-buffer update. The emulator therefore keeps refresh explicit pending a full mode-transition map.

A further cross-check found that `HI_CALL_0F` also consumes the same `M7774 == 0x1A && M7788 != 0` condition while constructing per-instrument note-limit state (`M00F6`, around lines 2755–2800). This independently corroborates that the second instrument is an active note-routing/edit context, not merely an incidental branch in `F_995A`. It still does not identify a stable public Dual/Split parameter, so the emulator does not expose one based on this evidence alone.


## Firmware UI/editor state is a dispatch context, not a binary mode (2026-12-29)

At pinned `raybellis/TX81Z` commit `0e79f4c32c78cc1a2602a201be62350299cad5ad`, further cross-references show that `M7772` is a shared UI/editor state:

- `F_AF7B` masks the value to three bits, normalizes selected values, and dispatches through a key/action jump table. State setters include `C_B06E` (0), `F_B084` (1), `C_B09E` / `C_B0C0` (2), `C_B136` (4), `C_B14E` (5), and `C_B168` / `C_B179` (6).
- The SysEx/editor dispatch routines `F_DDD7`, `F_DE08`, `F_DE39`, and `F_DE65` independently mask and dispatch on the same state. The associated tables accept or route commands differently for different values. This confirms the state is used as a UI/action context beyond MIDI note handling.
- Bit 2 (`M7772 & 0x04`) is used as a Performance-context test in the MIDI note/controller paths, but values 4, 5, and 6 are separate states inside that context. Values 0, 1, and 2 are separate states in the non-Performance context.
- `RX_PGM_CHANGE` checks exact values 2 and 6, not simply bit 2. It is therefore incorrect to accept Program Change in every state whose bit 2 is set or to use a binary mode enum as a direct replacement.
- State 6 has multiple entry paths with different side effects. `C_B168` enters state 6 after `F_B1C6`; `C_B179` enters state 6, saves the live VCED record, and conditionally invokes `F_B805` to reload Performance instruments. Do not infer that every transition into state 6 refreshes live instruments.

Consequences:
- Keep the application's eventual operating-mode enum separate from firmware's `M7772` state.
- Do not auto-refresh live instrument voices solely because the state becomes 6.
- Do not implement Single-mode MIDI note allocation or Program Change acceptance from a guessed boolean until the state-entry paths and their editor ownership are mapped.
- Next: trace the key/menu callers for state 2 and state 6, then trace the conditions that set `M7774=0x1A` and nonzero `M7788` to identify the second live-instrument context.


## Second live-instrument editor operation: clone and alternate edit path (2026-12-29)

At the pinned TX81Z firmware revision:

1. `F_B931` dispatches editor actions according to `M7774`; selector `0x1A` routes to `C_B9DE`.
2. On the affirmative action (`A == 1`), `C_B9DE` sets `M7788=1`, calls `F_B90E`, and then enters the common editor action path.
3. `F_B90E` copies 110 bytes from `VCED` to `VCED+110`, then recalculates ranges and refreshes the engine. This directly initializes the second live VCED record as a copy of the first.
4. `F_B1DD` checks `M7788`: zero uses the normal editor action dispatch; nonzero routes to the alternate dispatch table at `C_B339`.
5. The non-Performance note mask and `HI_CALL_0F` note-limit construction both use `M7774=0x1A` plus nonzero `M7788` to activate two live-instrument records. The independent paths agree that this is an active two-record editor context.

The low-bank firmware data also contains named standard Performance templates SINGLE, DUAL, SPLIT, MONO8 and POLY4. These labels belong to Performance templates. Their presence alone does not establish that the editor's second-live-record operation is identical to selecting a DUAL or SPLIT Performance template.

**Conclusion:** The evidence now supports describing this as an explicit second-live-voice editor context whose entry clones the first 110-byte live VCED record into the second. It does not yet establish the public UI label, key split, note priority, activation lifetime, or whether it corresponds to a particular Performance template. Do not expose it as a Dual/Split toggle or add note allocation behavior until deactivation and subsequent edit/commit paths are traced.

Important routines: `F_B931`, `C_B9DE`, `F_B90E`, `F_B1DD`, `C_B339`, `HI_CALL_0F`, and the non-Performance branch of `F_995A`.


## Software mirror of firmware second-record clone
The engine now has `CloneLiveInstrumentVoice(source,destination)`, a lock-protected decoded-object copy primitive corresponding at a high level to the firmware's `F_B90E` 110-byte `VCED` → `VCED+110` copy. It validates both indices, rejects same-slot copies, requires an initialized source, and atomically marks the destination initialized. Regression tests cover successful clone, copied voice name, invalid indices, same-slot rejection, and an uninitialized source.

This is intentionally only the storage-copy primitive. It does not model `M7788`, activate the second instrument in the MIDI note mask, implement key split/priority, or assert a Dual/Split public mode. Those behaviors remain deferred until the editor's exit/clear and note allocation paths are traced.


## Two-live-voice MIDI note dispatch: layered, not split-key

The receive path confirms how the second live record participates:

- `F_995A` creates the channel mask in `M00DA`. In non-Performance context it selects instrument 0 for Basic Receive Channel/Omni; when `M7774=0x1A` and `M7788 != 0`, it adds instrument 1 as well.
- `RX_NOTE_ON` walks every set bit in `M00DA` and invokes `NOTE_START` once per selected instrument index.
- `NOTE_START` resolves the corresponding live voice using `GET_VOICE_PTR_A`, which computes `VCED + instrument*110`.
- `TEST_NOTE_LIMIT` only checks PCED low/high note limits when `M7772 & 4` (Performance context) is set. The non-Performance two-live-voice route bypasses that Performance range test. The same incoming note is therefore dispatched to both live voices; this is a layered two-voice path, not a split-key path.
- `HI_CALL_0F` builds separate per-instrument note-allocation limits for the selected records. The detailed note-age and voice-stealing algorithm remains to be modeled.

This makes the clone primitive useful groundwork, but it is not sufficient to implement the layered path: the engine still needs explicit second-record active state, independent per-layer allocation limits, and correct release/stealing behavior. Do not reuse Performance-part note ranges in this non-Performance path.


## Firmware note allocation for the non-Performance two-live-voice context (2026-12-29)

Pinned source: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, files `hi.asm` and `inc/ram.asm`.

### Per-instrument note budgets and ranges
- `HI_CALL_0F` sets `M00F6[0]=8` when only the first live instrument is active.
- When `M7774=0x1A` and `M7788 != 0`, it sets `M00F6[0]=4` and `M00F6[1]=4`; all other instrument budgets are zero.
- `F_98A1` converts `M00F6` into contiguous slot ranges. `M7EF1` stores each range's first index; `M7EF9` stores its last index. For the two-live-voice state, instrument 0 receives slots 0..3 and instrument 1 receives slots 4..7. In the one-live-voice state, instrument 0 receives slots 0..7.
- `F_87CA` restores per-instrument range bounds and queue cursors from `M7F09`. `NOTE_START` scans only that instrument's range, checks per-slot state in `M7CE3`, chooses a hardware voice, writes the note/voice association, and advances the per-instrument queue state.
- The software consequence is a verified four-note cap per live instrument in the layered context. The firmware uses eight note-table entries overall for these two voices, but this is not evidence that the emulator's shared 32-channel OPZ pool must be reduced to eight physical channels; the 4+4 per-layer caps and the emulator's physical pool are separate constraints.

### Note-off, sustain and reuse
- `NOTE_STOP` searches only the current instrument's allocated range, so a note-off for one layer does not release a same-pitch note belonging only to the other layer.
- `F_85FA` consults `M0049[instrument]` bit 7. If sustain is active, it marks the note slot as released-but-sustained (sets status bit 0 and clears bit 1) rather than immediately freeing it.
- Without sustain, `F_85FA` clears the slot's status, sends the OPZ key-off, and calls `F_8664` to remove the note from the instrument's queue and update its cursors.
- When `NOTE_START` cannot find a free entry in the instrument's range, it reuses the slot at that instrument's current queue cursor. The implementation therefore needs per-layer queue/cursor state; a single global oldest-note counter is not an exact substitute.

### Alternate voice-mode allocator
- `NOTE_START` checks the current live VCED record at offset `$3F`; if nonzero, it diverts to `F_8406` instead of the ordinary `M7CE3` queue path.
- The corresponding release helpers (`F_E78F`, `F_E821`) also branch on the same live-record field and use per-instrument `M7F39` state.
- The exact decoded parameter represented by this byte and the full `F_8406` note-stack/priority behavior still need to be reconciled with the VCED parameter map. Do not assume the ordinary poly allocator alone is sufficient.

### Software implementation requirements
Keep the non-Performance layered allocator distinct from Performance-part allocation. Model:
1. explicit activation of live instruments 0 and 1;
2. four-note budget per live instrument, with an eight-entry logical note table partitioned 4+4;
3. per-instrument note identity and independent allocation cursors/queue order;
4. sustain-deferred note release and correct queue cleanup;
5. the alternate `$3F != 0` voice-mode path once its VCED parameter semantics are verified.

The existing decoded live-instrument store and clone API are groundwork only. No layered note allocator has been implemented or wired to MIDI yet.


## Mono-mode allocator identity: VCED byte $3F (2026-12-29)

The alternate path is identified as the TX81Z mono-mode path, not an unknown feature:
- `inc/ram.asm` defines `VCED_POLYMODE = VCED_PARAMS + 11`; `VCED_PARAMS = VCED + 52`, so the field is live VCED byte offset `$3F` (decimal 63).
- The current voice codec maps VCED data byte 63 to `TGlobal::MonoMode`. This matches firmware `NOTE_START` testing `$3F,X` before branching to `F_8406`.
- `F_E78F` and `F_E821` are related mono-mode note-release/controller paths.
- Firmware configures `M006C=8` outside Performance context and `M006C=5` in Performance context. `F_8406` allocates `M006C` entries per instrument in the `M7F39` mono-note history. The current engine's fixed five-entry mono history is consistent with its Performance path, but cannot be reused unchanged for Single mode.
- Therefore a layered Single-mode mono implementation needs two independent eight-entry mono histories (one per live instrument), in addition to the ordinary poly path's 4+4 active-note budgets.

Priority behavior remains open: `F_84EB` and `F_8787` use per-instrument `M005B` state and note comparisons to choose a history entry. The exact priority/portamento behavior is not yet equivalent to the current software's newest-note restoration. Trace those rules before claiming full MonoMode compatibility.


### Mono note priority: directional extreme policy
- `F_8406` establishes `M005B[instrument]` from the first two held notes: set when the second note is at or above the first; clear when it is lower. `M005B+8` holds the directional pivot.
- Further note-ons move the pivot only if they continue in that established direction. A note in the opposite direction does not flip the priority policy.
- `F_8787` restores the priority note after release: set direction chooses the highest held note; clear direction chooses the lowest held note.
- `F_84EB` performs the complementary selection when the mono history is full: set direction replaces the lowest note; clear direction replaces the highest. This retains the priority extreme and discards the opposite extreme.
- This is not the current software engine's unconditional newest-note priority. The live mono implementation needs one direction/pivot state per instrument, plus independent eight-entry histories.

### MonoMode codec regression and validation
A focused test now covers the exact wire-format mapping: VCED byte 63 set to 1 decodes as `TGlobal::MonoMode=1`, round-trips back to byte 63, and clears when the wire byte is zero. The initial fixture failed because its voice-name bytes were not printable; the corrected fixture uses ten spaces. No production codec change was needed.

- Test commit: `6cb8f584bd99411a639464bdbc50589b9ab93d36`.
- Host workflow `52485686830`: SUCCESS, all host test groups.
- PR #2 remains open/draft on base `DX11`; no merge or retarget action was taken.


## Follow-up: mono-history selection and editor-state lifetime

Pinned firmware: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.

### Per-instrument mono history
- `F_8406` indexes `M7F39) by instrument and `M006C), using eight note/status entries per instrument outside Performance mode and five in Performance mode. `M7F01[instrument]` is the occupied-entry count.
- On the second note, the firmware initializes a direction flag in `M005B[instrument]` and a pivot at offset +8. Later notes update the pivot only when continuing in the established direction.
- When full, `F_84EB` chooses a replacement entry according to the direction flag. On release, `F_8787` chooses the opposite priority extreme to restore. `F_876B) matches note and MIDI channel/status bits; `F_86E4` / `F_8731` remove the entry and restore a surviving note.
- Sustain is not an immediate release: `F_E78F` and `F_E821` scan the selected instrument's history and use the status bits to defer or complete release. Each layer therefore needs independent history, direction/pivot, and sustain state.
- Consequence: the current engine's newest-note mono stack is not a faithful implementation of the non-Performance TX81Z mono allocator. Do not alter the Performance five-entry path to approximate the non-Performance eight-entry path.

### Editor context lifetime
- `C_B9DE` sets `M7788=1) only on affirmative action for selector `0x1A), clones the first 110-byte VCED record via `F_B90E), and enters alternate editor dispatch.
- `M7788) has more than two-state boolean semantics: `1) is the cloned second-live-voice editor context; `2) is used by other editor subcontexts such as `C_BB7A). `F_8C06) clears `M7788) and `M7789) when the current editor selection crosses its allowed boundary; `C_BB34) / `C_BB7A) also transition or clear these contexts.
- This is editor-navigation state, not a public Dual/Split mode. Software must model a higher-level explicit live-instrument context and connect its activation/deactivation only after application transition paths are mapped.

### Porting boundary
A faithful Single-mode implementation requires two independent eight-entry mono histories (when each live instrument is mono), note-source/status-context identity (not MIDI-channel identity), directional pivot/replacement/restoration, and sustain-aware release. The existing five-entry Performance mono stack remains separate. The decoded clone API does not implement any of these behaviors.


## Implementation note — isolated mono-history policy

Added a header-only `CTX81ZMonoNoteHistory` primitive and dedicated host regression test. The primitive is one history per instance (capacity eight), records channel/pitch identity and key-down/sustain-latched state, uses the second note to establish a direction, updates a counter-direction pivot (lower notes in ascending mode, higher notes in descending mode), and when full overwrites the same directional extreme selected for note restoration (highest in ascending mode, lowest in descending mode). Repeated same-pitch events are distinguished by age so Note Off releases the oldest matching key-down instance. Two independent instances are tested to represent the two possible live mono instruments.

This is intentionally not yet an engine integration or a firmware-equivalence claim. The exact pivot comparison, firmware status-byte transitions, sustain edge cases, and interaction with note-slot queues still need assembly-level verification. The existing Performance five-entry allocator is untouched. The host test runner now invokes the new test; validation is pending a new exact-head Actions run.


### Firmware cross-check correction — pivot and full-history replacement

A direct reread of the pinned `hi.asm` routines `F_8406`, `F_84EB`, and `F_8787` corrected two assumptions in the first policy draft:
- The direction flag is set by comparing the second note with the first: nondecreasing establishes the zero/ascending flag; decreasing establishes the nonzero/descending flag.
- The pivot is updated on the counter-direction side, not along the established direction: ascending tracks a lower pivot; descending tracks a higher pivot.
- When the history is full, `F_84EB` selects and overwrites the same directional extreme that `F_8787` uses for note restoration: highest note in ascending mode, lowest in descending mode. It does **not** replace the opposite extreme.
- `F_876B` matches Note Off by pitch and masked channel/status bits (`(M0058 XOR entryStatus) AND 0x7C == 0`), so an exact software model should preserve the relevant status bits rather than treating a four-bit channel as the entire identity. The current primitive's channel-only matching remains provisional and is not firmware-exact.
- Sustain routines `F_E78F` and `F_E821` inspect entry status bits and instrument state, and interact with note-engine slots via `F_85FA` / `F_8731`; the current pedal-latch abstraction is not yet a complete firmware model.

The policy implementation and tests were corrected for pivot/replacement behavior. A new exact-head host run is required. Keep this component isolated until status-bit and sustain semantics are modeled faithfully.



## Mono note identity and sustain: assembly-level refinement (2026-12-29)

Pinned reference: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`.

`F_876B` confirms that mono Note Off matches both pitch and a masked status comparison:
`(M0058 XOR entryStatus) AND 0x7C == 0`.
The mask compares bits 2..6 only; bits 0, 1 and 7 do not participate. The current C++ history's pitch + four-bit channel comparison is therefore provisional, not an exact translation. The receive-side construction of `M0058` still needs tracing before assigning meaning to those bits or introducing a replacement status type.

Sustain is more involved than a pedal Boolean:
- `F_85FA` checks the per-instrument sustain flag at `M0049[instrument]`, bit 7. With sustain clear, `F_8609` clears the slot, sends OPZ key-off, and updates queue/cursor state via `F_8631` and `F_8664`. With sustain set, it marks the slot released-but-sustained by setting status bit 0 and clearing bit 1.
- Mono history routines `F_E78F` and `F_E821` inspect entry status flags and current instrument state. The latter filters by `M0058 & 0x78`, decrements the mono-history count, and routes through `F_8703` / `F_8731`.
- `F_8731` invokes `F_8787` to select and restore the surviving priority note. Sustain release therefore interacts with priority restoration and note-engine slot lifecycle; deleting latched entries in a generic loop is not a faithful model.

The isolated `CTX81ZMonoNoteHistory` remains a deliberately simplified policy primitive. Do not wire it into the engine until the receive-side `M0058` encoding, per-entry status transitions, and exact sustain release ordering are established. The corrected pivot revision `5f541b449d10d3b2cffe660480610ab772d13414` passed host runs [52490975525](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52490975525) and [52490983493](https://github.com/BobanSpasic/MiniTX81z/actions/runs/52490983493).



## Correction: `M0058` represents note-source context, not MIDI channel (2026-12-29)

The normal MIDI ingress path resolves channel routing before the mono history:
- `POLL` extracts the MIDI channel nibble and loads `M00DA) from the per-channel mask table.
- `RX_NOTE_ON` / `RX_NOTE_OFF` iterate the set bits in `M00DA), invoking the note engine separately for each selected instrument.
- Both paths set `M0058 = 0x04` immediately before the note-engine call.
- `NOTE_START` stores the history status byte as `0x02 OR M0058 = 0x06`. `NOTE_STOP` passes `M0058 = 0x04`. `F_876B` compares `(M0058 XOR entryStatus) AND 0x7C), so bit 1 (the key-down marker) is ignored while the masked note-source context must match.
- Thus the two-byte history entry is per instrument and contains note plus status flags/context; it does not contain the MIDI channel. The previous description of the mask as channel/status matching was inaccurate and is superseded.

The primitive now stores a status byte, sets bit 1 on Note On, and applies the firmware's `0x7C` comparison on Note Off. Its normal MIDI default context is `0x04`. This does not yet implement the firmware's complete sustain transition and note restoration sequence; keep the primitive isolated.


## CC64 sustain dispatch and engine transition (2026-12-29)

Reference: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`.

### MIDI dispatch
- `RX_CTL_CHANGE` gives CC64, CC123, CC126 and CC127 explicit bypasses around the `SYS_COINF` Controller Change Switch. Other CCs are gated by that switch.
- `RX_CC_SUSTAIN` iterates the already-selected `M00DA` instrument bitmask. It does not select every performance part and does not decode the MIDI channel itself.
- Values `0..63` clear bit 7 of `M0041[instrument]`; values `64..127` set it. Each selected instrument is processed separately.

### Requested versus applied state
- `M0041[instrument]` bit 7 is the controller/requested sustain state.
- `M0049[instrument]` bit 7 is the engine-side applied sustain state. `F_885F` compares the requested state with the applied state and synchronizes the latter after processing.
- When sustain changes from up to down, no note slot is released; the applied state is simply updated so subsequent Note Off operations can mark slots as released-but-sustained.
- When sustain changes from down to up, `F_885F` scans the instrument's note-slot records for the released/sustained status bit, sends OPZ key-off for those slots, clears the status, and updates the slot queue/cursors through `F_8631` and `F_8664`. Still-key-down slots are not indiscriminately stopped.
- The regular Note Off path calls `F_85FA`: if applied sustain (`M0049` bit 7) is clear, it immediately keys off and removes the slot; if set, it sets slot status bit 0 and clears key-down bit 1. This is the complementary half of the CC64 behavior.

### Mono-history boundary
The per-slot CC64 release scan does not by itself finish the separate mono-history bookkeeping. Mono helpers `F_E78F` and `F_E821` inspect the per-instrument history and status context; `F_8731` restores the surviving priority note via `F_8787`. Do not replace these paths with a global list erase or assume that slot cleanup and history cleanup are interchangeable.

**Implementation consequence:** the C++ model needs distinct per-instrument requested/applied sustain state and an explicit down-to-up transition that releases only latched slots. The mono-history release/restoration sequence remains a separate unresolved integration task. The existing `SetSustain()` is still a placeholder and must not be described as firmware-equivalent or wired into audio allocation yet.


### Call-graph correction: CC64 does not directly invoke mono-history helpers (2026-12-29)

A complete call-site search of the pinned `hi.asm` establishes:
- `RX_CC_SUSTAIN` calls `F_885F` for each selected instrument, but does not call `F_E78F` or `F_E821`.
- The only direct `F_885F` call sites are the two CC64 branches and `F_D099` (voice/instrument replacement).
- `F_E78F` is called from All Notes Off and `F_D099`; `F_E821` is called from `F_D099` and the effect/chord-related `F_EA0E` path.
- Therefore the direct CC64 path updates per-instrument requested/applied sustain state and releases latched note-engine slots. It does not directly delete mono-history entries or call the mono priority restoration routines.

Keep the CC64 slot-state transition and mono-history maintenance as distinct mechanisms. Any coupling between them must be established from an actual call path; do not infer it from the fact that both operate on notes for the same instrument.


### Isolated software primitive: CC64 state only

`src/tx81zsustain.h` now contains `CTX81ZSustainState`, one instance per instrument. It tracks requested and applied sustain state, uses the firmware's threshold of 64, and reports only the transition kind. Tests cover values 0, 63, 64, and 127, repeated values, invalid values above 127, reset behavior, and independence between two instrument instances.

This is intentionally not a slot allocator. It does not implement the `F_885F` scan of sustained note slots, does not alter mono-history entries, and is not connected to the Performance part sustain path. The host runner includes this dedicated test; exact-head validation is pending.


### Engine-owned live-instrument CC64 state

Eight `CTX81ZSustainState` instances are now owned by `CTX81ZEngine`, independent of the eight Performance `TPartState` sustain flags. The caller supplies the firmware-selected live-instrument mask. The engine applies CC64 only to selected instances and returns a pedal-up transition mask for a future note-slot release stage. No audio slot or mono-history entry is changed by this API.

Tests verify selected-mask behavior, independent sustain states, transition masks, 7-bit validation, and invalid API arguments. This is an intermediate state/routing model only; it does not yet implement firmware `F_885F` slot scanning or connect the live-instrument records to the audio allocator.


### F_885F context split and F_D099 cleanup sequence

The sustain transition routine is mode/context-sensitive. After detecting a requested/applied mismatch and calling `F_87CA`, `F_885F` selects either the `M7CE3` per-instrument slot-record scan or an alternate `M7F39`-based ownership path. The former clears the slot's sustained status and updates the queue/cursors via `F_8631` and `F_8664`; the latter follows the alternate record path and updates its queue via `F_8631`. Both paths finally synchronize `M0049[instrument]` with requested state in `M0041[instrument]`. A single universal slot-list policy is not faithful.

The separate `F_D099` caller clears requested sustain bit 7, invokes `F_885F`, then `F_E78F`; for instrument zero it additionally calls `HI_CALL_16`, sets `M0058=0x7C`, and calls `F_E821`. PCED target changes reach this cleanup through `F_D052` → `F_D06A` → `F_D099` before voice loading. UI voice edit routes `C_C10E` and `C_C125` also invoke `F_D099`. This cleanup sequence is distinct from ordinary CC64 receive.

The C++ live-instrument sustain state API is intentionally not connected to either hardware slot structure or voice replacement yet. Do not reset it automatically on live voice set/clone/refresh until application replacement call sites and slot ownership are mapped. The software eight-slot decoded-voice store is not proven to correspond one-to-one with the firmware's `M7CE3` or `M7F39` records.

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


## 2026-12-29: F_885F ordinary sustain-release audit

Pinned reference: `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, `hi.asm`, `F_885F`, `F_87CA`, `F_8631`, and `F_8664`.

- `F_885F` compares requested sustain (`M0041[instrument].bit7`) and applied sustain (`M0049[instrument].bit7`). No transition means no slot changes. Pedal-down only synchronizes state; pedal-up performs release processing.
- Path selection checks VCED byte `$3F` for Mono when Performance context is off, and also when Performance context is on with Assign off. Performance context with Assign active bypasses that test and forces ordinary `M7CE3`; Poly voices use ordinary slots in either context.
- `F_87CA` loads the per-instrument queue boundaries and cursors. `M7EF1[instrument]` is the first ordinary history index and `M7EF9[instrument]` is the inclusive final index. Empty/uninitialized state is represented by invalid/negative boundary values and normalized to the `M00E7` empty pointer.
- Ordinary history records are two bytes at `M7CE3 + 2*index`. The scan is inclusive from first through last. A status-byte bit0 marks a released/sustained slot eligible for pedal-up processing.
- For each eligible slot, firmware performs OPZ key-off, clears the status byte, calls `F_8631` to clear the active-note bitmap and send the mapped OPZ operation, then calls `F_8664` to remove the doubled slot identifier from the per-instrument queue and maintain its cursors/saved state.
- `F_8664` compacts queue entries between the removal point and tail, handles wraparound using `M0077`/`M0079`, advances or retreats `M00E3`/`M00E5`, stores them to `M7F09`, and writes `0xFF` into the freed queue position.
- The mono branch uses a separate `M7F39` slot region sized by `M006C`; this routine clears the matching sustained slot, issues OPZ key-off and calls `F_8631`, but does not invoke ordinary queue compaction `F_8664`.
- Consequently, the current C++ pedal-up mask is not yet safe to connect to a generic audio-slot release loop. The software model must first represent slot status, instrument-specific queue ownership, OPZ voice mapping, active-note bitmap and distinct ordinary/mono release paths.

Host validation checkpoint: commit `23c1333a3f4909724e40429d6b0d3cafbd8adea2`; workflow `52500165728` SUCCESS across all host-test stages. This is host validation only, not Pi or physical-hardware validation.


### Ordinary queue insertion cross-check
The ordinary note-start path appends the allocated slot's doubled identifier to the per-instrument queue at `M00E5`. The tail advances and wraps at `M0079` to `M0077`; `M00E3` and `M00E5` are then saved in the per-instrument `M7F09` record. `F_83C0` updates the active-note bitmap `M00EF` and OPZ mapping separately. This pairs with `F_8664`, which removes a specific doubled slot identifier, compacts queue entries, and updates the cursors. The queue therefore has ordered, instrument-local semantics, not merely membership semantics.


### F_98A1: ordinary queue partition initialization
`F_98A1` builds the per-instrument ordinary history windows from the eight `M00F6` MaxNotes counts. Each nonempty instrument receives a contiguous prefix-sum start index in `M7EF1` and an inclusive end index in `M7EF9`; empty instruments receive `0xFF` markers. Performance Assign overrides instrument 0's window to span the combined MaxNotes capacity. It then initializes both per-instrument `M7F09` queue cursors to `M00E7 + start`, or to `M00E7` for an empty range. This establishes contiguous per-instrument queue partitions with a combined shared window in Assign mode.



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


## OPZ key register mapping and ordinary-slot integration — 2026-12-29

- Pinned firmware source `raybellis/TX81Z@0e79f4c32c78cc1a2602a201be62350299cad5ad`, routines `F_83C0` and `F_8631`: Key On writes `M7913[slot] | 0x40` to register `0x20 + slot`; Key Off writes `M7913[slot] & 0xBF` to the same register.
- `src/tx81zfirmwareopzkey.h` implements the pure register-write encoding. Its regression suite covers all eight slots, bit preservation, and invalid arguments.
- `src/tx81zfirmwareordinaryslots.h` now exposes `BuildKeyOnWrite` and `BuildKeyOffWrite`, checking configured-window membership and active-bitmap state before delegating to the encoder. The caller must provide the current `M7913` byte; the model does not synthesize that byte.
- Tests cover Key On for an active slot, Key Off after immediate Note Off, and Key Off after sustain release, including invalid state/window requests.
- Host workflow `52505222859` passed exact commit `ff5e3210027699e5fe512aaff46a4571d7c3414a` for the helper and its initial regression suite. The later ordinary-slot integration commits `74615355b4cf39a904d7f9c5423026f89fb5d595` and `7f4d4c388c6986aade1ab70fa175233c7e546367` require their own exact-head CI.
- Hardware register I/O, `M7913` generation/ownership, OPZ handshake timing, and live audio allocator integration remain explicitly out of scope.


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

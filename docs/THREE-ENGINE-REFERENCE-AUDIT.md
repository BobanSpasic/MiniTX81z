# DX11 reference audit for MiniTX81z

This document records how the external projects should inform MiniTX81z. They are references for different layers; none is a replacement engine. The active baseline is the `DX11` branch.

## Reference roles

| Reference | Use in MiniTX81z | Do not copy blindly |
|---|---|---|
| DeicsOnze | Software synthesis behaviour: TX81Z/DX11 parameter interpretation, pitch envelope, LFO, envelopes, modulation and effect behaviour. | Desktop-plugin architecture, unfinished features, or formulas whose comments and implementation disagree. |
| iflyhigh/ym2414b | Physical YM2414B programming: register addresses/bit fields, key code/fraction encoding, OPZ initialization, TL algorithm structure, velocity/key-level scaling, LFO conversion and tuning. | AVR GPIO timing, Arduino note allocation, raw 84-byte patch assumptions, or code with no declared repository license. |
| Synth_Dexed | Portamento trajectory: logarithmic pitch, fixed-point increments, rate curves, target clamping, glissando quantization and state transfer. | DX7 six-operator assumptions and its known incorrect Fingered/Full-time mode handling. |
| M-VAVE FM1 custom firmwares: Melodee, VintageS and Patchwerk | Independent implementation references for FM-1's shared 4-op/OPZ-related engine environment, undocumented or under-documented functions, register/parameter behaviour, and experiments involving ring/noise functions. Use as corroborating evidence and reverse-engineering leads, not as DX11 specifications. | FM1-specific UI, patch formats, MIDI mapping, effects, modulation semantics or hardware assumptions unless independently shown to match DX11. Firmware GPL licensing does not automatically permit importing dependencies or data into MiniTX81z; review each source and dependency license separately. |

### M-VAVE FM1 firmware reference set

Keep all three firmwares in the active research set:

- **Melodee** — https://github.com/swe24-phon/fm1-melodee
- **VintageS** — firmware by jazzfolderPARLA; its current source link is exposed by the FM1 firmware hub: https://sloppyloops.io/hub/m-vave/fm-1/vintages
- **Patchwerk** — firmware by Matt Kuebrich; its source link is exposed by the FM1 firmware hub: https://sloppyloops.io/hub/m-vave/fm-1/patchwerk

The user's earlier research identified undocumented ring and noise functions in at least one of these firmware families. Do not lose this lead. Build a feature-provenance matrix that names the exact firmware, source file/function, relevant parameter or register behaviour, and confidence level for each ring/noise discovery. Do not attribute either function to all three firmwares until the source confirms it. The matrix must distinguish:
1. feature present in source;
2. feature reachable through the firmware UI or patch format;
3. feature actually emitted by the sound engine;
4. feature whose behaviour is independently verified.

The FM1 community's firmware emulator/reference index is also useful for locating exact source versions and comparing firmware behaviour: https://github.com/joakimeriksson/fm1-emu and https://github.com/cicloid/awesome-fm-1.

## Findings against MiniTX81z

### Register programming and level calculation

The OPZ driver currently uses a simplified operator total-level calculation. The ym2414b reference shows that a more faithful TX81Z path is considerably more involved:

- base OUT-to-TL mapping is nonlinear;
- algorithm/operator-dependent offsets are applied;
- MIDI volume is applied only where the algorithm requires it;
- KVS velocity curves differ from KVS=0;
- KLS curves depend on key position and KVS mode;
- attenuation is clamped to the chip's 7-bit TL range.

This is a high-priority improvement because errors affect the sound level and velocity response of almost every patch. The reference tables are useful evidence, but the upstream repository has no declared license, so its table data and implementation must not be copied into this GPL-3.0-or-later project without resolving provenance and licensing. Implement a clean, independently derived TX81Z mapping and validate it against the DX11 specification and the user's TX81Z.

### Pitch and tuning

ym2414b uses both the OPZ key-code register and the fractional-pitch register. It also demonstrates that note conversion and microtuning must be considered together. MiniTX81z already writes both registers in SetPitch(); its conversion must be tested for:

- every semitone and octave boundary;
- lowest and highest supported notes;
- fractional pitch values and rounding;
- transpose and part note shift;
- pitch-bend extremes and asymmetric MIDI range;
- fixed-frequency operators, which must not follow keyboard pitch;
- output assignment bits in the fractional-pitch register.

Do not change note-number offsets until these tests are compared with authoritative DX11/TX81Z dumps or a physical instrument.

### Portamento and pitch envelope

The voice model decodes portamento and pitch-envelope parameters, but the OPZ driver/engine must be audited for a continuous pitch trajectory and an audio-safe update point.

Synth_Dexed provides a useful model for representing pitch in logarithmic space and advancing current pitch toward a target with a bounded fixed-point increment. DeicsOnze provides a second software reference for pitch-envelope stage behaviour and parameter interpretation. The YM2414 implementation must schedule key-code/fraction updates for the four-operator OPZ voice and preserve fixed-frequency operator behaviour.

The note state machine must distinguish:
- Fingered portamento: glide only when a previous key is still held;
- Full-time portamento: glide between successive notes regardless of overlap;
- disabled portamento: immediate pitch change.

Do not reproduce Synth_Dexed's known incomplete Fingered/Full-time mode handling.

### M-VAVE ring/noise investigation

Treat the three FM1 firmwares as independent research subjects. Search each source tree for ring modulation, noise generators, noise waveforms, operator mode flags, phase sources, waveform selectors and any hidden/undocumented patch fields. Trace each candidate from UI or SysEx/patch decoding through parameter storage to the actual synthesis/register implementation. A UI label alone is not evidence that the engine implements the feature.

For every candidate, record:
- firmware repository and exact commit/tag;
- source path and symbol;
- how the feature is selected;
- whether it changes the audio engine or only UI/patch metadata;
- expected operator/algorithm constraints;
- tests or listening/emulator evidence;
- license and dependency provenance.

Do not port FM1-specific behaviour into DX11 unless the behaviour is confirmed to exist on the DX11/YM2414 target. Use the FM1 implementations to discover plausible undocumented capabilities and then verify against authoritative Yamaha documentation, known hardware behaviour, or controlled register-level experiments.

## Implementation sequence

1. **DX11 regression baseline:** inspect and repair stale tests first; add exhaustive tests for OPZ note-code/fraction conversion, pitch bend, transpose, operator fixed-frequency behaviour, and register bit fields.
2. **Loudness/velocity:** replace the simplified total-level calculation with an independently implemented TX81Z OUT, algorithm, MIDI-volume, KVS and KLS model. Keep the calculation isolated and table-testable.
3. **FM1 feature matrix:** inspect Melodee, VintageS and Patchwerk at pinned commits. Map ring/noise and any other potentially relevant OPZ features to exact source symbols and evidence. Do not copy code until license/dependency review is complete.
4. **Pitch update service:** identify a bounded, audio-safe update path in the existing DX11 audio scheduling path before adding time-dependent PEG/portamento behaviour.
5. **Portamento and PEG:** add independent rate/trajectory tests, then integrate Fingered and Full-time note-state rules with note allocation, sustain, retrigger and voice stealing.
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

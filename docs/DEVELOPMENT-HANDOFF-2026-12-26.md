# MiniTX81z DX11 — Development Handoff

Last updated: 2026-12-26  
Working repository: https://github.com/BobanSpasic/MiniTX81z  
Working branch: `DX11`  
Branch HEAD at handoff: `c3847242e48f1070b2f61ea7c80118b971ec0f40`

## Project target and boundaries

MiniTX81z is an independent MiniDexed-based Raspberry Pi 4 project targeting the **Yamaha DX11**. DX11 is the specification and compatibility target; the TX81Z is a useful real-instrument comparison reference at the end of development. The user owns a TX81Z and can perform sound comparisons after a usable MiniTX81z build is available.

The Yamaha FB-01 is **not** TX81Z/DX11 SysEx or software compatible, even though it uses a related Yamaha sound IC. Do not treat it as a compatibility target. The user's Casio CZ-1000 and Yamaha PSS-780 are unrelated to this project.

Keep MiniTX81z separate from MiniRefaceDX and MiniCZ1. Do not add features that are not part of the DX11. Preserve MiniDexed hardware support, display/input support, MIDI/audio platform integration, and INI-based hardware configuration. INI is for hardware/platform configuration, not voice/performance/synth patch parameters; those come from SysEx or the UI.

Do not reintroduce generic DELAY or EFEDS sections from other Yamaha synth families. DX11 has its own four effect memories, each of which can be Delay, Pan, or Chord.

## Latest verified repository state

Branch HEAD: `c3847242e48f1070b2f61ea7c80118b971ec0f40`  
HEAD commit message: `Remove unrelated EFEDS reference from ACED2 mapping`

Recent work on this branch:
- Corrected PMEM effect selection and microtuning field packing.
- Implemented all 12 DX11 effect selectors and added round-trip tests.
- Updated the performance UI to expose the full selector range and show names (Delay 1, Pan 1, Chord 1, …, Chord 4).
- Removed unrelated DELAY/EFEDS voice-extension APIs, SysEx parsers and their tests.
- Updated documentation and README to identify DX11 as the target.
- Added a Raspberry Pi 4 image artifact upload step to the Pi build workflow.
- Adjusted an OPZ driver test fixture's detune centre value and linked the voice-extension implementation in its test script.

### CI status at handoff

For HEAD `c3847242e48f1070b2f61ea7c80118b971ec0f40`:
- **Raspberry Pi 4 build: SUCCESS** — workflow run https://github.com/BobanSpasic/MiniTX81z/actions/runs/51965419926
- **Host tests: FAILURE** — workflow run https://github.com/BobanSpasic/MiniTX81z/actions/runs/51965419993

The host-test failure is currently understood: `tests/tx81zvoice_test.cpp` still calls the removed `CTX81ZVoice::LoadDelay`, `ExportDelay`, `LoadEFEDS`, and `ExportEFEDS` methods (compiler errors around lines 151–169). These are stale tests for functionality intentionally removed because it is not part of the DX11 target. Remove/update those tests, then rerun the full host suite. Do not claim host tests pass until verified.

The Pi 4 build succeeded, but confirm that the workflow artifact was uploaded and download it from the Actions run before asking the user to flash/test it. A successful cross-build is not proof of runtime audio correctness.

## DX11 SysEx material already examined

The user's archive `DX11syx.zip` in the public `4OP_SysEX` repository contained:
- `SingleVoices.syx`: 32-voice VMEM bank, checksum valid.
- `Performances.syx`: 32-performance PMEM bank, checksum valid.
- `SystemSetUp.syx`: 274-byte `LM__MCRTE1` Full Keyboard Micro Tuning Edit Buffer, checksum valid. It is not the Program Change Table.
  
Relevant headers:
- `LM__8976PM`: DX11 PMEM performance bank.
- `LM__MCRTE1`: Full Keyboard Micro Tuning Edit Buffer.
- `LM__8976S1`: DX11 Program Change Table.

The PMEM bank has 32 records of 76 bytes, plus the 10-byte model tag. The first 12 performance names are grouped by tonal centre/quality (Amol, Adur, Edur, Gmol) and instrument variant (Flute, Organ, Brass). Their PMEM effect fields select Chord memories 1–4:
- Slots 1–3: Chord memory 1 (Amol group).
- Slots 4–6: Chord memory 2 (Adur group).
- Slots 7–9: Chord memory 3 (Edur group).
- Slots 10–12: Chord memory 4 (Gmol group).
- Slots 13–32: effect off.

The user's observation is that names such as Amol likely imply that the chord memory maps played notes to notes forming thirds within that tonal scale. This is a useful hypothesis to test against the actual DX11 chord-memory tables. Do not hard-code the assumption without inspecting authentic effect-memory SysEx.

PMEM field mapping established from Yamaha service documentation:
- Byte 64 low nibble: microtuning table selector.
- Byte 64 bits 4–5: EFSEL2 (effect memory index).
- Byte 65 bit 0: assignment mode.
- Byte 65 bits 1–2: EFSEL1 (effect type).
- Byte 65 bits 3–6: key.
- Selector formula: EFSEL2 * 3 + EFSEL1.
- Per memory, EFSEL1 1 = Delay, 2 = Pan, 3 = Chord.
- Thus selectors 3, 6, 9, 12 select Chord memories 1–4.

Important distinction: PMEM stores which effect memory is selected, not the contents of the chord tables. Actual chord-memory parameter data is separate effect-memory data (EF group).

## Known implementation state and outstanding work

Existing code areas include:
- `src/tx81zengine.*`
- `src/tx81zopzdriver.*`
- `src/tx81zperformance.*`
- `src/tx81zsysex.*`
- `src/tx81zvoice.*` and `src/tx81zvoiceext.*`

Performance PCED/PMEM conversion is present. The latest PMEM codec fix separates microtuning selection from the effect-memory selection and preserves all 12 effect selector values. Performance UI now exposes those values.

The DX11 SysEx framing/parsing and round-trip builders for microtuning/effect groups have been worked on, but **actual sound-engine playback integration is incomplete**:
1. Decode authentic DX11 effect-memory SysEx (EF groups) and map the four Delay/Pan/Chord memories correctly.
2. Implement DX11 Chord effect in note generation: each played key can map to the DX11's stored chord-note set. Preserve key/part/channel/voice allocation semantics; do not replace it with an invented interval harmonizer.
3. Test whether the four supplied named performance groups' chord tables correspond to scale/third mappings; validate using real Yamaha effect-memory dumps or documented factory data.
4. Complete DX11 microtuning playback: preset tables plus Octave and Full Keyboard user tables, including correct pitch calculation in the OPZ driver.
5. Implement and verify the DX11 Delay and Pan effect memories using DX11-native semantics, not generic MiniDexed effects or DELAY/EFEDS structures.
6. Audit stereo/output routing, MIDI performance behaviour, program-change table support and SysEx request/reply behaviour against DX11 documentation.
7. Add regression fixtures from authentic DX11 SysEx data and round-trip tests.
8. Update README and docs only to reflect verified functionality.

The sound engine has a shared 32-note software polyphony pool and an OPZ driver baseline, but sound equivalence still requires calibration (level/velocity scaling, pitch, envelopes, modulation and output) and real-hardware comparison.

## Immediate next actions for the next development session

1. Fetch the current `DX11` branch and confirm it is still at or ahead of the handoff SHA.
2. Fix `tests/tx81zvoice_test.cpp` stale DELAY/EFEDS references; run `sh tests/run_tx81z_tests.sh` and resolve any further failures.
3. Check the successful Pi 4 Actions run and confirm the `MiniTX81z-DX11-Raspberry-Pi-4` artifact exists. If not, inspect the artifact upload step and correct it.
4. Publish a clearly labelled test image/artifact only after confirming it is built from the current branch HEAD.
5. Continue with authentic DX11 EF effect-memory parsing and Chord table implementation; use the supplied PMEM bank as a regression fixture.
6. Before the user's hardware session, provide concise flashing/boot instructions and a test checklist covering boot, display, MIDI input, note playback, voice allocation, sustain, program changes and audio stability.

## Planned real-hardware validation

The user is currently away from home on vacation and expects to be able to test on their own MiniDexed/Raspberry Pi hardware in approximately two weeks (around 2027-01-09; date is approximate). Do not ask them to perform hardware tests while they are away. Continue code-side implementation and CI validation in the meantime.

When available, the user's TX81Z can be used for basic sound-engine comparison after MiniTX81z is bootable. The user's FB-01 is not a compatible reference. The CZ-1000 and PSS-780 are outside this project's scope.

## Development discipline

- Work on `BobanSpasic/MiniTX81z`, branch `DX11`.
- Refresh branch/file SHAs before editing.
- Do not claim builds/tests pass unless current CI results verify them.
- Do not invent DX11 parameter mappings when source documentation or authentic SysEx is needed.
- Preserve MiniDexed hardware and INI configuration support.
- Do not put synth patch/performance data in the INI file.
- Do not reintroduce non-DX11 DELAY/EFEDS formats.

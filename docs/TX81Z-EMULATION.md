# TX81Z / DX11 engine development

This work is isolated on `feature/tx81z-opz-emulation`. The existing DX7 engine remains the default and is not replaced or converted.

## Current implementation

- `src/tx81zsysex.*` validates and extracts native TX81Z VMEM, PMEM, VCED, ACED and PCED bulk messages. VMEM and PMEM are retained in their native 128-byte and 76-byte record layouts.
- `src/tx81zvoice.*` decodes native VMEM operator/global fields and converts to/from the 93-byte VCED and 23-byte ACED edit buffers.
- `src/tx81zperformance.*` models the 110-byte PCED edit buffer, converts 76-byte PMEM records to/from PCED and enforces the TX81Z eight-note total budget when loading a performance.
- `sh tests/run_tx81z_tests.sh` runs the parser, voice, performance and LLE-wrapper tests. The LLE smoke test requires the submodule to be initialized.
- `src/tx81zopz.*` provides a fast YMFM-based YM2414/OPZ wrapper and native-rate resampling.
- `src/tx81zlle.*` provides a gate-level YM2414 bus/DAC wrapper, queued register writes and native-rate resampling; MiniDexed currently uses this LLE backend.
- `src/tx81zopzdriver.*` programs channel/operator registers from decoded TX81Z voices, including key-on, waveform/fine fields, fixed-frequency mode, EG shift, pitch, LFO and live controller depth/level updates.
- `src/tx81zengine.*` provides an eight-part performance engine, five 32-voice banks, channel-aware note allocation/stealing, program/bank selection, sustain, pitch bend, controller handling and VCED/ACED edit-buffer operations.
- `ymfm` is pinned as a BSD-3-Clause submodule for the fast experimental backend.
- `YM2414-LLE` is pinned as a GPL-2.0-or-later gate-level core and is the current reference backend. It is connected to MiniDexed's tone-generator audio path.

## Accuracy and engine design notes

The TX81Z uses the YM2414 (OPZ), not the six-operator DX7 tone generator. The TX81Z engine must therefore load native TX81Z voice and performance records and program a four-operator/eight-channel OPZ core. No DX7 voice conversion is part of this design.

The upstream YMFM OPZ implementation is a useful fast core, but its own source documents several incompletely understood OPZ features. A recent real-chip and gate-level comparison also reports key-on and output-routing differences (see [YMFM issue #80](https://github.com/aaronsgiles/ymfm/issues/80)). The YMFM wrapper is therefore experimental, not a claim of TX81Z compatibility. The gate-level [YM2414-LLE](https://github.com/nukeykt/YM2414-LLE) core is now wrapped by `CTX81ZLLEChip` and is the reference for validating the register driver; its CPU cost still needs profiling on Raspberry Pi 4.

## Planned integration sequence

1. Validate VMEM/VCED/ACED conversion against real TX81Z dumps, including operator enable state and edit-buffer edge cases.
2. Calibrate OPZ output-level, velocity, level-scaling, LFO and controller behavior; implement note allocation and voice stealing.
3. Validate MIDI routing and controller behavior against a real TX81Z, including multi-part channel assignment and bank/program selection.
4. Add TX81Z-specific performance/voice pages while retaining the existing MiniDexed UI navigation and DX7 engine.
5. Preserve native TX81Z stereo output assignment and implement remaining performance controls.
6. Build and profile on Raspberry Pi 4; compare the fast YMFM backend against the LLE reference before choosing the default backend.

## Host tests

From the repository root, run the aggregate suite:

```sh
tests/run_tx81z_tests.sh
```

The LLE smoke test requires the `YM2414-LLE` submodule; individual parser, voice, performance and register-driver runners can also be run separately.

The tests validate message framing, 7-bit data, checksums, EOX, native bulk payload sizes, VMEM/VCED/ACED field mapping and round trips, PCED/PMEM conversion, part limits, the eight-note performance budget and the initial OPZ register write sequence. The LLE smoke test checks wrapper reset, register queueing, output-rate changes and finite bounded samples. They exercise performance note limits, voice stealing, sustain, pitch bend, edit-buffer storage and register-write sequencing. They do not yet test hardware-calibrated level scaling, real-chip register equivalence or Raspberry Pi 4 timing.


**Current driver limitation:** the operator register mapping is in place, but total-level calculation currently uses a linear approximation for OUT, part volume, velocity sensitivity and note level scaling. It is not yet a calibrated TX81Z loudness/velocity implementation. LFO delay and several performance/controller behaviors also remain to be implemented.


**Integration status:** `EngineType=4` selects the native engine; MiniDexed's MIDI note, pitch-bend, channel-aftertouch, selected controllers, SysEx path and audio mixer now route to it. The DX7 engine remains the default for existing EngineType values. The current audio path folds OPZ stereo to mono per tone generator before MiniDexed's pan/reverb mixer. The original DX7-oriented editor remains present, but dedicated TX81Z editing pages are not yet implemented.


## MiniDexed selection and runtime routing

Set `EngineType=4` in the MiniDexed configuration to select the native TX81Z/OPZ backend. Existing values remain unchanged: 1 (MSFA), 2 (Mk I), and 3 (OPL). The backend is selected per configured tone generator, so each TX81Z tone generator has its own OPZ chip instance and eight-voice performance allocator.

TX81Z voice-bank SysEx uploads populate successive 32-voice slots (up to five slots per tone generator). MIDI channel note, note-off, pitch-bend, program-change, channel-aftertouch and the implemented controllers are routed to performance parts by their receive channel. CC32 selects a loaded 32-voice slot; Program Change selects a voice within that slot. PMEM performance-bank uploads populate the 32 performance slots, and Program Change on the Performance Select Channel recalls a PMEM performance.

The OPZ backend is currently mixed into MiniDexed as mono per tone generator and then uses MiniDexed's existing pan/reverb mixer. Native TX81Z stereo output assignment is not yet preserved. The existing DX7-oriented parameter editor remains visible; TX81Z voice/performance edit buffers are currently exposed through the engine and SysEx path, not yet through dedicated TX81Z UI pages.


**Initial startup state:** until a native VMEM bank or PMEM performance bank is uploaded over MIDI SysEx, the TX81Z engine has no loaded patch data. The default edit performance assigns one note to each of the eight parts on MIDI channels 1–8; it does not fabricate or convert DX7 voices.

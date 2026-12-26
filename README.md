# MiniTX81z

**MiniTX81z** is an independent Raspberry Pi software synthesizer project focused on native Yamaha TX81Z / YM2414 (OPZ) emulation.

The initial implementation is based on the MiniDexed bare-metal Raspberry Pi codebase, with a separate TX81Z engine and its own development roadmap. This repository is maintained independently; it is not a GitHub fork of MiniDexed.

## Current implementation

- Native TX81Z/DX11 4-op voice data handling (VMEM, VCED, ACED and DX11 ACED2 extensions).
- Bidirectional compact/expanded edit-buffer conversion, signed key-velocity sensitivity and 32-voice bank SysEx import/export builders.
- Native TX81Z performance data structures (PCED and PMEM).
- YM2414/OPZ synthesis driver and LLE audio integration.
- Eight performance parts with MIDI channel routing and a shared 32-note polyphony pool (four virtual eight-channel OPZ cores).
- MIDI note, program, pitch bend, sustain and selected controller handling.
- TX81Z/DX11 SysEx parsing/validation and builders for VMEM/PMEM banks plus VCED/PCED and supported ACED/ACED2 edit dumps (hardware request/reply interoperability remains in progress).
- On-device editing for all eight performance parts, four-operator voice parameters, global voice parameters, and 10-character voice/performance names.
- DX11 branch: three-rate/three-level Pitch Envelope Generator, software pitch modulation, PEG-aware VCED/VMEM SysEx validation, dedicated PEG menu entries, and shared 32-note polyphony.
- Host-side tests and a successful Raspberry Pi 4 64-bit cross-build workflow.

See [TX81Z emulation notes](docs/TX81Z-EMULATION.md) for implementation details and known limitations. The Pascal reference mappings are documented in [MDX_Tool_4OP mapping notes](docs/MDX-TOOL-4OP-MAPPING.md).


## Current status and limitations

The merged TX81Z baseline passed host tests and a Raspberry Pi 4 cross-build.
The DX11 PEG additions include new host tests, but a fresh CI run for this branch
has not yet been confirmed. Physical testing on a Raspberry Pi 4 with the
original hardware interface is still required. This is an actively developed TX81Z/OPZ implementation, not yet a
claim of complete real-instrument equivalence.

Known gaps include calibrated TX81Z loudness/velocity and level-scaling
behavior, some LFO/controller details, native stereo output routing, and
complete TX81Z bulk SysEx request/reply interoperability. See
[TX81Z implementation notes](docs/TX81Z-EMULATION.md) for details.

## Target hardware

- Raspberry Pi 4 (64-bit build target)
- Original MiniDexed user interface and hardware configuration

## Build

The project uses the Circle bare-metal environment and pinned Git submodules. On a prepared build environment, run:

```sh
bash -ex ./submod.sh
RPI=4 bash -ex ./build.sh
```

Host-side TX81Z tests can be run with:

```sh
sh tests/run_tx81z_tests.sh
```

## Upstream and licensing

This project contains code derived from MiniDexed and retains the applicable upstream copyright notices and license. See [LICENSE](LICENSE) and the upstream MiniDexed project for the original platform and runtime foundations.

- TX81Z SysEx bulk parsing and voice dump serialization.
- Host-side unit tests and Raspberry Pi 4 build workflow.

See [TX81Z emulation notes](docs/TX81Z-EMULATION.md) for implementation details and known limitations.

## Target hardware

- Raspberry Pi 4 (64-bit build target)
- Original MiniDexed user interface and hardware configuration

## Build

The project uses the Circle bare-metal environment and pinned Git submodules. On a prepared build environment, run:

```sh
bash -ex ./submod.sh
RPI=4 bash -ex ./build.sh
```

Host-side TX81Z tests can be run with:

```sh
sh tests/run_tx81z_tests.sh
```

## Upstream and licensing

This project contains code derived from MiniDexed and retains the applicable upstream copyright notices and license. See [LICENSE](LICENSE) and the upstream MiniDexed project for the original platform and runtime foundations.

The TX81Z-specific implementation is developed in this repository.

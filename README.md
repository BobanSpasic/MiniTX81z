# MiniTX81z

**MiniTX81z** is an independent Raspberry Pi software synthesizer project focused on native Yamaha TX81Z / YM2414 (OPZ) emulation.

The initial implementation is based on the MiniDexed bare-metal Raspberry Pi codebase, with a separate TX81Z engine and its own development roadmap. This repository is maintained independently; it is not a GitHub fork of MiniDexed.

## Current implementation

- Native TX81Z voice data handling (VMEM, VCED and ACED).
- Native TX81Z performance data structures (PCED and PMEM).
- YM2414/OPZ synthesis driver and LLE audio integration.
- Eight performance parts with MIDI channel routing.
- MIDI note, program, pitch bend, sustain and selected controller handling.
- TX81Z SysEx bulk parsing and active-part voice dump serialization.
- On-device editing for all eight performance parts, four-operator voice parameters, global voice parameters, and 10-character voice/performance names.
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

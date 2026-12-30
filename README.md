# MiniTX81z

**MiniTX81z** is a Raspberry Pi bare-metal synthesizer project targeting the
Yamaha **DX11**. It is built on the MiniDexed hardware and audio platform and
uses the Yamaha YM2414/OPZ 4-operator FM sound IC. The TX81Z is a useful
reference for validating the shared sound-generation architecture, but the
DX11 is the specification and compatibility target.

The repository is maintained independently; it is not a GitHub fork of
MiniDexed.

## Current implementation

- DX11/TX81Z-family 4-op voice data handling: VMEM, VCED, ACED and DX11 ACED2.
- Bidirectional compact/expanded voice conversion and 32-voice VMEM SysEx
  import/export.
- DX11 performance structures and PMEM/PCED conversion, including all twelve
  Delay/Pan/Chord memory selectors and the four Chord-memory selections.
- YM2414/OPZ synthesis driver and gate-level LLE audio integration.
- Eight performance parts with MIDI channel routing and a shared 32-note
  software polyphony pool.
- MIDI note, program, pitch bend, sustain and selected controller handling.
- DX11 PEG voice parameters, software pitch-envelope playback and SysEx
  validation.
- DX11 microtuning and effect-group SysEx framing/parsing and round-trip
  builders. Full playback integration of the tuning tables and DX11 effects
  is still under development.
- MiniDexed display, buttons, MIDI, audio and hardware configuration retained.
- Host-side regression tests and a Raspberry Pi 4 64-bit cross-build workflow.

See [DX11 implementation notes](docs/TX81Z-EMULATION.md) for implementation
details and known limitations. The hardware and runtime settings are explained
in the [INI configuration reference](docs/INI-OPTIONS.md). Provisional sound-engine calibration settings are described in the [tuning configuration guide](docs/TUNING-CONFIGURATION.md). Pascal reference
mappings are documented in [MDX_Tool_4OP mapping notes](docs/MDX-TOOL-4OP-MAPPING.md).

## Current status and limitations

This is an actively developed DX11 implementation, not yet a claim of complete
real-instrument equivalence. The shared TX81Z/OPZ sound engine still needs
calibration for loudness, velocity and level scaling. DX11-specific effect
processing, microtuning playback, native stereo routing and complete hardware
SysEx request/reply interoperability remain unfinished. A successful
cross-build does not replace real-time audio and interface testing on a
Raspberry Pi 4.

## Target hardware

- Raspberry Pi 4 (64-bit build target)
- Original MiniDexed user interface and hardware configuration

## Build

On a prepared Circle build environment:

```sh
bash -ex ./submod.sh
RPI=4 bash -ex ./build.sh
```

Host-side tests:

```sh
sh tests/run_tx81z_tests.sh
```

## Upstream and licensing

MiniTX81z contains code derived from MiniDexed and retains applicable upstream
copyright notices and license terms. See [LICENSE](LICENSE) and the individual
submodule licenses.

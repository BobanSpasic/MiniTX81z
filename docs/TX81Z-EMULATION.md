# MiniTX81z implementation notes

This document describes the DX11 development branch and the shared TX81Z/OPZ
engine baseline. MiniTX81z is an independent TX81Z / YM2414 (OPZ) synthesizer project
derived from the MiniDexed bare-metal Raspberry Pi platform code. The original
MiniDexed repository is not modified by this work.

## Target platform

- Raspberry Pi 4, 64-bit build.
- Original MiniDexed display, buttons and hardware interface.
- Eight-part TX81Z-style performance engine.
- YM2414/OPZ synthesis, using the gate-level YM2414-LLE implementation in the
  current MiniDexed audio path.

## Implemented

### Native TX81Z data and engine

- Native TX81Z voice and performance data structures and conversion:
  VMEM, VCED, ACED, PMEM and PCED.
- Five banks of 32 voices (160 voice slots) and 32 performance slots.
- Eight performance parts with MIDI receive-channel routing.
- Per-part note range, note shift, detune, volume, output assignment, voice
  bank/program selection and microtuning-related settings.
- Note allocation and voice stealing, sustain, pitch bend, program/bank
  selection, channel aftertouch and supported MIDI controllers.
- Native four-operator voice editing. Operator pages expose envelope rates and
  levels, output level, scaling/sensitivity, frequency, detune, fixed-frequency
  mode and waveform.
- Voice-global editing includes algorithm, feedback, oscillator sync, LFO,
  pitch envelope, pitch-bend and controller-related parameters.
- Ten-character voice and performance name editing.

### DX11 Pitch Envelope Generator

The DX11-only PEG is represented by six voice parameters: PR1, PR2 and PR3
(rate segments), followed by PL1, PL2 and PL3 (pitch levels). All six values
use the DX11 0–99 range.

- VMEM offsets 67–72 carry PR1–PR3 and PL1–PL3.
- VCED parameters 87–92 carry the same six values. VCED import/export maps
  these extension bytes to the VMEM fields without disturbing the controller
  parameters or voice name.
- The voice editor exposes six separate PEG menu entries.
- The SysEx parser validates PEG values in both 32-voice VMEM banks and
  single-voice VCED edit-buffer dumps.
- The audio path advances a per-note three-stage software pitch envelope and
  updates the OPZ key-frequency registers while the note is held.

**Sound-engine accuracy note:** the YM2414/OPZ has no native DX11 PEG block.
The current implementation emulates the envelope in software. Rate-to-time
mapping and pitch-depth scaling are approximations, not measured reproductions
of Yamaha's internal DX11 firmware. The stage model uses a centered pitch
level of 50 and a software excursion of up to ±24 semitones. Further
calibration against a DX11 and reference PEG test patches is required.

### User interface

The existing MiniDexed navigation and display hardware are retained, but the
DX7 voice editor has been replaced by TX81Z-oriented pages. The menus provide
access to the eight performance parts, their voice selection and part
parameters, four operator pages, voice-global parameters, and performance
settings.

The menu depth has been increased to accommodate the TX81Z hierarchy. The
original DX7 voice-editing tables, handlers and DX7 SysEx voice loader are
removed from this branch.

### MIDI and SysEx

- MIDI note-on/note-off, program changes, pitch bend, sustain and selected
  controllers are routed to the native TX81Z engine.
- Native TX81Z bulk payload parsing and validation are implemented for voice
  and performance data, including the supported VMEM/PMEM and edit-buffer
  formats.
- Voice dump serialization uses the selected active performance part's voice
  data, with the edit buffer as a fallback.

**Limitation:** receiving/parsing native bulk data is not the same as full
hardware SysEx interoperability. TX81Z bulk-bank dump request/reply behavior
and round-trip validation against physical TX81Z/DX11 hardware are not yet
complete. Do not assume that every manufacturer-specific message or every
bulk-transfer sequence is supported.

### Audio and OPZ cores

- The YM2414-LLE gate-level core is wrapped by `CTX81ZLLEChip` and is the
  current reference backend in the tone-generator audio path.
- The YMFM OPZ wrapper remains available as an experimental fast backend.
- CMSIS DSP remains part of the build for audio-mixer support.
- OPZ output is currently folded to mono per tone generator before the existing
  MiniDexed pan/reverb mixer. Native TX81Z stereo output assignment is exposed
  in the performance data/editor but is not yet faithfully preserved in the
  final audio routing.

## Known limitations and validation still needed

The merged TX81Z baseline previously passed host-side tests and a Raspberry Pi 4
cross-build. The DX11 PEG changes add new tests, but this branch's latest changes
have not yet been confirmed by a fresh CI run. This is not a claim of complete
DX11/TX81Z hardware equivalence.

- Total-level calculation is still an approximation. OUT, part volume,
  velocity sensitivity and note-level scaling need calibration against a real
  instrument.
- LFO delay and some performance/controller behaviors need further
  implementation and verification.
- The OPZ stereo output assignment is not yet preserved through the complete
  audio path.
- Bulk-bank SysEx request/reply and full hardware transfer interoperability
  remain incomplete.
- Real-chip comparison is still needed for register mapping, envelopes,
  loudness, velocity response, controller response and edge cases.
- Raspberry Pi 4 timing/audio stability and operation with the original
  hardware interface still need physical-device testing. A successful
  cross-build does not replace this test.

## Build

On a prepared Circle build environment, initialize the pinned submodules and
build for Raspberry Pi 4:

```sh
bash -ex ./submod.sh
RPI=4 bash -ex ./build.sh
```

The GitHub Actions workflow also performs the Raspberry Pi 4 cross-build.

## Host tests

Run the aggregate TX81Z host test suite from the repository root:

```sh
sh tests/run_tx81z_tests.sh
```

The suite covers SysEx parsing, voice/edit-buffer conversion, performance
conversion and limits, OPZ register-driver behavior, engine behavior and the
LLE wrapper. The LLE smoke test requires the `YM2414-LLE` submodule to be
initialized.

Host tests validate software behavior and data handling; they do not prove
real-chip equivalence or real-time audio performance on the Pi.

## Important source areas

- `src/tx81zsysex.*` — native TX81Z SysEx parsing and validation.
- `src/tx81zvoice.*` — voice data and edit-buffer conversion.
- `src/tx81zperformance.*` — performance data conversion and part settings.
- `src/tx81zengine.*` — eight-part voice/performance engine.
- `src/tx81zopzdriver.*` — voice-to-OPZ register programming.
- `src/tx81zengine.*` — per-note software PEG state and timing.
- `src/tx81zlle.*` — gate-level YM2414-LLE wrapper.
- `src/tx81zopz.*` — experimental YMFM OPZ wrapper.
- `src/uimenu.cpp` — TX81Z-oriented user-interface menus and editing.

## Licensing and upstream code

MiniTX81z retains applicable copyright notices and licenses for code derived
from MiniDexed and for its bundled/submodule dependencies. See the repository
`LICENSE` file and the individual submodule licenses before redistribution.

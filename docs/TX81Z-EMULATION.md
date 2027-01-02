# MiniTX81z implementation notes

This document describes MiniTX81z's DX11 target and the shared TX81Z/OPZ
sound-engine baseline. MiniTX81z is an independent DX11 / YM2414 (OPZ) synthesizer project
derived from the MiniDexed bare-metal Raspberry Pi platform code. The original
MiniDexed repository is not modified by this work.

## Target platform

- Raspberry Pi 4, 64-bit build.
- Original MiniDexed display, buttons and hardware interface.
- Eight-part DX11 performance engine.
- YM2414/OPZ synthesis, using the gate-level YM2414-LLE implementation in the
  current MiniDexed audio path.

## Implemented

### Native TX81Z data and engine

- Native 4-op voice and performance data structures and conversion:
  VMEM, VCED, ACED, ACED2, ACED3, PMEM and PCED.
- Compact 128-byte VMEM/AMEM/AMEM3 record accessors for TX81Z/DX11-relevant
  fields, including signed KVS and ACED2 level-scaling sign/fixed-range flags.
  V50 ACED3 data is documented as a separate-family extension, not as native
  TX81Z voice functionality.
- The OPZ register programmer applies the KVS sign and level-scaling sign when
  calculating operator attenuation; curve calibration against real hardware
  remains outstanding.
- Yamaha universal-dump parsers for TX81Z/DX11-relevant ACED and ACED2 edit
  groups, plus VMEM/PMEM bank and VCED/PCED SysEx builders.
- The MiniDexed incoming SysEx dispatcher routes only supported TX81Z/DX11
  edit groups into the engine. DELAY and EFEDS are not dispatched to it.
- VCED and ACED import/export operator ordering corrected to OP4, OP2, OP3,
  OP1; supplementary edit groups are preserved when a VCED edit buffer is loaded.
- Five banks of 32 voices (160 voice slots) and 32 performance slots.
- Eight performance parts with MIDI receive-channel routing.
- Per-part note range, note shift, detune, volume, output assignment, voice
  bank/program selection and microtuning-related settings.
- A shared 32-note allocator across all eight performance parts, with per-part
  note limits, global oldest-note stealing, sustain, pitch bend, program/bank
  selection, channel aftertouch and supported MIDI controllers.

The 32-note capacity is a MiniTX81z software extension: the eight parts share
four virtual eight-channel OPZ cores. The native PMEM field stores a per-part
limit of 0–15 notes, while MiniTX81z enforces a 32-note aggregate budget. A
performance whose aggregate allocation exceeds the original TX81Z's eight-voice
budget is not expected to reproduce on physical TX81Z hardware.
- Native four-operator voice editing. Operator pages expose envelope rates and
  levels, output level, scaling/sensitivity, frequency, detune, fixed-frequency
  mode and waveform.
- Voice-global editing includes algorithm, feedback, oscillator sync, LFO,
  pitch envelope, pitch-bend and controller-related parameters.
- Ten-character voice and performance name editing.



The SysEx layer exposes a typed, transactional four-memory model
(`CTX81ZSysEx::TEffectMemoryBank`), and the runtime engine retains each
validated EFG group independently per tone generator when its bulk SysEx
message arrives. Each 55-byte EFG payload is decoded as:

- bytes 0–3: Delay time, pitch, feedback, and output level;
- bytes 4–6: Pan source, direction, and range;
- bytes 7–54: twelve four-entry chord maps, keyed C3 through B3.

The decoder validates the documented parameter ranges (including chord value
49 as the documented unused value) and retains Yamaha's encoded chord values;
it does not yet convert them into MIDI note offsets or schedule extra voices.
This is deliberately a data-model and SysEx-retention milestone, not a
claim that the native Delay/Pan/Chord audio and note-dispatch algorithms are
implemented. Runtime effect selection and playback still need to consume
these retained memories. The short DX11 Effect Parameter Change messages
(EFG1..EFG4 parameter-change selectors 124, 120, 121, and 122) are now
decoded and applied to an already-loaded memory with the same range checks;
updates to unloaded memories are rejected rather than creating guessed state.

### DX11 PMEM effect selection

DX11 PMEM stores the microtuning table and effect-memory selector in shared
packed bytes. Byte 64 uses its low nibble for the microtuning table and bits
4–5 for EFSEL2. Byte 65 uses bit 0 for assignment mode, bits 1–2 for EFSEL1,
and bits 3–6 for the key. The decoded effect selector is
EFSEL2 × 3 + EFSEL1: 0 is off; within each memory, selector values 1, 2
and 3 select Delay, Pan and Chord respectively. Thus selectors 3, 6, 9 and
12 select Chord memories 1–4. The PMEM codec preserves these fields independently of the
microtuning-table number; this is covered by round-trip regression tests.


The selector is only the performance's effect choice. The DX11 service manual
also defines four 55-byte effect-memory groups (EFG1–EFG4); each memory contains
the settings used by its Delay, Pan and Chord variants. The SysEx layer can
parse these groups as opaque payloads, but the runtime does not yet retain and
apply their parameters. This native DX11 performance-effect system is separate
from MiniDexed's host plate reverb and from voice-edit parameter groups.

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

- Four independent YM2414-LLE gate-level cores are wrapped by `CTX81ZLLEChip`
  per tone generator. Each core supplies eight hardware channels; the shared
  allocator routes its 32 note slots across the four cores.
- The Raspberry Pi multi-core runtime now renders both OPZ DAC outputs for each
  core and preserves them through per-tone-generator stereo buffers. Active
  cores are summed with the existing loudness compensation.
- The stereo tone-generator and reverb-send mixers now accept stereo sources.
  Their pan control acts as a balance control for stereo material: centre
  preserves both channels, while hard-left/right attenuates the opposite side.
- The mono fold-down is retained only for the legacy multi-channel DAC path
  and the non-multi-core fallback. The standard Raspberry Pi 4 stereo path no
  longer averages the OPZ outputs before mixing.
- The LLE reset sequence selects the OPZ stereo-capable mode; the existing
  register programmer supplies the per-channel output assignment. The exact
  SH1/SH2 channel polarity/order still needs confirmation against a DX11 or
  authoritative capture.
- The YMFM OPZ wrapper remains available as an experimental fast backend.
- CMSIS DSP remains part of the build for audio-mixer support.

## Known limitations and validation still needed

The merged TX81Z baseline previously passed host-side tests and a Raspberry Pi 4
cross-build. The DX11 PEG and 32-note changes add host regression coverage, but
the current branch changes still require a fresh CI run and Raspberry Pi 4
real-time audio benchmark. This is not a claim of complete
DX11/TX81Z hardware equivalence.

- Total-level calculation is still an approximation. OUT, part volume,
  velocity sensitivity and note-level scaling need calibration against a real
  instrument.
- LFO delay and some performance/controller behaviors need further
  implementation and verification.
- Stereo output routing has been connected through the Raspberry Pi
  multi-core audio path and has host tests for mixer balance behaviour. The
  exact SH1/SH2 polarity/order and DX11 output-assignment semantics still need
  real-instrument or trusted capture validation.
- Bulk-bank SysEx request/reply and full hardware transfer interoperability
  remain incomplete.
- Real-chip comparison is still needed for register mapping, envelopes,
  loudness, velocity response, controller response and edge cases.
- 32-note operation uses four gate-level YM2414-LLE instances per tone
  generator. Raspberry Pi 4 CPU headroom, audio underruns and worst-case
  register-queue behavior must be benchmarked with all 32 notes active.
- Operation with the original hardware interface still needs physical-device
  testing. A successful cross-build does not replace this test.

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
- `src/tx81zvoiceext.*` — packed voice extension mappings; model applicability is documented separately. DELAY/EFEDS are not TX81Z/DX11 engine features.
- `docs/MDX-TOOL-4OP-MAPPING.md` — field offsets, SysEx IDs and model applicability.
- `src/tx81zperformance.*` — performance data conversion and part settings.
- `src/tx81zengine.*` — eight-part performance engine and shared 32-note allocator.
- `src/tx81zopzdriver.*` — voice-to-OPZ register programming.
- `src/tx81zengine.*` — per-note software PEG state and timing.
- `src/tx81zlle.*` — gate-level YM2414-LLE wrapper.
- `src/tx81zopz.*` — experimental YMFM OPZ wrapper.
- `src/uimenu.cpp` — TX81Z-oriented user-interface menus and editing.

## Licensing and upstream code

MiniTX81z retains applicable copyright notices and licenses for code derived
from MiniDexed and for its bundled/submodule dependencies. See the repository
`LICENSE` file and the individual submodule licenses before redistribution.

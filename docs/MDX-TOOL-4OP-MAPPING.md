# 4-op voice data mapping reference

MiniTX81z uses a 128-byte compact voice record. The Pascal project
[MDX_Tool_4OP](https://github.com/BobanSpasic/MDX_Tool_4OP) is the reference
implementation for the expanded edit-buffer and packed bank conversion rules.
The relevant units are:

- `units/unt4OPVoice.pas`: VCED/ACED/ACED2/ACED3 structures and the
  bidirectional `VCEDtoVMEM` / `VMEMtoVCED` conversions.
- `units/unt4OPBank.pas`: 32-voice bank serialization and the 4104-byte
  Yamaha bulk-message envelope.
- `units/untDXUtils.pas`: Yamaha 4-op message identification and LM universal
  dump identifiers.
- `units/untParConst.pas`: parameter names, abbreviations, ranges and defaults.

## Compact bank record

Each voice occupies 128 bytes:

| Offset | Size | Representation | Expanded/edit view |
|---:|---:|---|---|
| 0 | 73 | VMEM | Core operator and global voice parameters |
| 73 | 11 | AMEM | ACED operator extensions and reverb/foot-controller data |
| 84 | 44 | AMEM3 | Model-specific extension fields and reserved bytes |

A 32-voice bank therefore has a 4096-byte data payload. The complete Yamaha
SysEx message is 4104 bytes: six header bytes, 4096 payload bytes, checksum,
and F7.

The 128-byte layout is a compact bulk representation, not a generic compressed
stream. The expanded edit messages are separate parameter views over parts of
the same voice record.

## VMEM operator order and expanded VCED order

The compact VMEM records are stored OP4, OP2, OP3, OP1. The expanded VCED
record in the Pascal structure uses the same block sequence. The user-facing
C++ operator accessor is numbered OP1 through OP4, so it intentionally maps
that numbering to compact offsets 30, 10, 20 and 0.

The DX11 branch previously used OP4, OP3, OP2, OP1 when importing/exporting
VCED, which swapped OP2 and OP3. The conversion now preserves OP4, OP2, OP3,
OP1 on both directions and has distinct-value regression coverage.

## Signed key velocity sensitivity and level-scaling sign

For the DX11/V50 family, key-velocity sensitivity values 8..14 represent the
negative range. VMEM stores the magnitude in the low three bits of the
operator's AME/EBS/KVS byte and the sign in bit 5 of its packed
LS2/KVS2/RS/DET byte. The C++ VCED conversion and operator accessor now
preserve this signed representation and expose a signed value to the audio
programmer. The driver applies the signed KVS direction and ACED2
level-scaling sign when calculating operator attenuation; the exact response
curve still requires calibration against hardware.

ACED2 carries the four level-scaling sign flags in one nibble. In the compact
bank, these flags occupy bit 6 of the four operator LS2/KVS2/RS/DET bytes.
ACED2 also carries four aftertouch parameters and four fixed-frequency range
mode flags. Those range-mode flags share the high bit of each operator's
AMEM extension byte; the remaining bits continue to carry ACED fields.

## Supplementary edit groups

- **ACED** (`LM  8976AE`, 23 parameters): fixed-frequency mode/range, fine
  frequency, waveform, EG shift, reverb rate and foot-controller pitch and
  amplitude. These are already exposed by the native voice object.
- **ACED2** (`LM  8023AE`, 10 parameters): aftertouch pitch, amplitude,
  pitch bias and EG bias; four fixed-range-mode bits; level-scaling sign nibble.
  This identifier is used by the DX11/YS family in the reference tool.
- **ACED3** (`LM  8073AE`, 20 parameters): V50 effect selection, balance,
  output level, stereo mix and three effect parameters, followed by the WT11 LFO
  control field (0..2) and 12 reserved edit-buffer bytes. The compact VMEM
  mapping has no locations for those 13 trailing fields; the Pascal reference
  emits them as zero on export. It is not assumed to be a TX81Z or DX11 feature.
- **DELAY** (`LM  8054DL`) and **EFEDS** (`LM  8036EF`) are formats for
  other Yamaha 4-op families. Their fields may occupy bytes in the shared
  reference-tool bulk layout, but they are not TX81Z or DX11 voice features.
  MiniTX81z must not expose them as engine parameters or route their edit dumps
  into the TX81Z/DX11 edit buffer.

## Model applicability

The reference project supports several related 4-op instruments. Do not infer
that every field is implemented or meaningful on every model:

- TX81Z/DS55: ACED (`LM  8976AE`).
- DX11/YS family: ACED2 (`LM  8023AE`).
- V50: ACED3 (`LM  8073AE`) and associated AMEM3 effects fields.
- DS55-family tools: DELAY (`LM  8054DL`).
- YS-series tools: EFEDS (`LM  8036EF`).

These are useful identifiers when reading or converting mixed Yamaha 4-op
libraries, but they are deliberately outside the MiniTX81z TX81Z/DX11 engine.
The engine neither imports nor exports these edit groups. The generic
reference-format notes here do not imply hardware support. V50's separate PCED2/PMEM2 performance
formats (43-byte PCED2 and 810-byte PMEM2 universal payloads) are not yet
converted into MiniTX81z's TX81Z PCED/PMEM structures; they need a separate
model-aware mapping rather than being treated as TX81Z performance dumps.

## Scope retained outside the embedded synth

MDX_Tool_4OP also includes collection hashing, file repair/cropping, directory
bank assembly, and MIDIQuest-specific file extraction. These are librarian and
offline collection-management functions rather than synthesizer runtime
features. They should be ported as a separate desktop utility if needed,
instead of adding filesystem repair or hashing code to the bare-metal audio
firmware.

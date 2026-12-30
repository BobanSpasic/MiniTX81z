# Numerical tuning configuration

MiniTX81z has two deliberately separate configuration layers:

- `minidexed.ini`: hardware/platform settings (audio device, sample rate,
  display, GPIO, MIDI, networking, and related MiniDexed options).
- `tx81z-tuning.ini`: provisional numerical models in the DX11/TX81Z
  sound/performance engine that may need calibration against a real
  instrument and measured audio. Place this file in the same SD-card root
  directory as `minidexed.ini`; the sample is `src/tx81z-tuning.ini` in the
  repository.

The tuning file is optional. If it is absent, or an individual setting is
missing or outside its documented range, the engine uses the compiled default.
Voice and performance patch parameters are not stored in either file: they
continue to come from SysEx data or the user interface.

## Current settings

| Setting | Default | Range | Meaning |
|---|---:|---:|---|
| `PEGSemitonesPer50Levels` | 36 | 1..72 semitones | Pitch distance from PL=50 to either PEG endpoint. The current model is +/-36 semitones. |
| `PEGFastestStageMs` | 50 | 1..2000 ms | PEG stage duration at PR=99. |
| `PEGLowRateStageMs` | 3050 | 50..60000 ms | PEG stage duration at PR=0; must not be below the fastest duration. |
| `DelayTimerTickMs` | 10 | 1..100 ms | Native Delay countdown tick; Yamaha specifies 10 ms per parameter step, adjustable for measured timing calibration. |
| `PanRangeScalePercent` | 100 | 0..200% | Scales the native Pan effect's Range before the current linear approximation; 100 preserves current behaviour. |
| `PortamentoMaximumDurationMs` | 30000 | 1..60000 ms | Portamento duration at PT=99 for the full configured interval. |
| `PortamentoMaximumIntervalSemitones` | 36 | 1..96 semitones | Interval used to scale portamento time; larger intervals are capped for timing calculation. |

These defaults intentionally reproduce the current provisional implementation.
They are not claimed to be Yamaha factory calibration values. The PEG rate
curve, PEG pitch span and portamento time law remain candidates for measurement.

## Calibration workflow

1. Keep a copy of the current tuning file as the baseline.
2. Change one parameter at a time and record the source patch, note range,
   performance setup, sample rate, and measurement method.
3. Compare the emulator with the corresponding real DX11/TX81Z output.
4. Record measured values and provenance in the sound-engine audit before
   changing defaults. Do not use tuning values to conceal a register-mapping
   or algorithmic correctness bug.

The file is read at startup. Restart the emulator after editing it.

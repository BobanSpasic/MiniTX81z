//
// tx81ztuning.h
//
// Provisional numerical calibration values for the DX11/TX81Z emulator.
// These are runtime emulation settings, not voice/performance patch data.
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81z_tuning_h
#define _tx81z_tuning_h

#include <stdint.h>

struct TTX81ZTuningParameters
{
    // Pitch-envelope level span from PL=0 to PL=100, expressed as the
    // semitone distance from the centre (PL=50) to either endpoint.
    // Current model: +/-36 semitones (six octaves end-to-end).
    uint8_t PEGSemitonesPer50Levels;

    // Provisional PEG stage duration at PR=99 and PR=0, respectively.
    // Firmware timing has not yet been calibrated against a DX11 capture.
    uint16_t PEGFastestStageMs;
    uint16_t PEGLowRateStageMs;

    // Native Delay countdown tick in milliseconds. The Yamaha parameter
    // table specifies 10 ms per step; this remains adjustable for clock/audio
    // calibration against a real instrument.
    uint8_t DelayTimerTickMs;

    // Scale applied to the documented Pan range before the provisional
    // linear transfer curve. 100 preserves the current behaviour.
    uint8_t PanRangeScalePercent;

    // Provisional portamento duration at PT=99 for a full configured interval.
    uint16_t PortamentoMaximumDurationMs;

    // Maximum interval used when scaling portamento duration. Larger intervals
    // are capped to this value; the pitch itself is still the requested interval.
    uint8_t PortamentoMaximumIntervalSemitones;

    TTX81ZTuningParameters()
    : PEGSemitonesPer50Levels(36), PEGFastestStageMs(50),
      PEGLowRateStageMs(3050), DelayTimerTickMs(10), PanRangeScalePercent(100),
      PortamentoMaximumDurationMs(30000),
      PortamentoMaximumIntervalSemitones(36)
    {
    }
};

#endif // _tx81z_tuning_h

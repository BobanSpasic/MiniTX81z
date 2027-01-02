//
// tx81zopzdriver.h
//
// TX81Z VMEM-to-YM2414 register programmer.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zopzdriver_h
#define _tx81zopzdriver_h

#include <stdint.h>
#include "tx81zregister.h"
#include "tx81zvoice.h"
#include "tx81zperformance.h"

class CTX81ZOPZDriver
{
public:
    explicit CTX81ZOPZDriver(CTX81ZRegisterSink *sink);
    bool ProgramGlobalLFO(const CTX81ZVoice &firstVoice,
                          const CTX81ZVoice *secondVoice = 0);
    bool GetLFOValue(uint8_t *value);
    bool ConsumeTimerInterrupts(uint32_t *count);
    // Apply the final F_9B02 per-slot values after ProgramGlobalLFO().
    // validMask bit 0 targets $18 (LFO1), bit 1 targets $16 (LFO2).
    bool ProgramFirmwareLFOOverrides(uint8_t validMask,
                                     uint8_t lfo1Register18,
                                     uint8_t lfo1LastSlot,
                                     uint8_t lfo2Register16,
                                     uint8_t lfo2LastSlot);
    bool ProgramVoice(unsigned channel, const CTX81ZVoice &voice,
                      const CTX81ZPerformance::TPart &part,
                      uint8_t note, uint8_t velocity, int16_t pitchBend = 0);
    bool SetLevel(unsigned channel, const CTX81ZVoice &voice,
                  const CTX81ZPerformance::TPart &part, uint8_t note, uint8_t velocity,
                  uint8_t breath = 0, uint8_t foot = 0, bool ramp = false,
                  const uint8_t *additionalOperatorAttenuation = 0);
    // Write four already-calculated 7-bit OPZ total-level targets directly.
    // Values are in logical voice-operator order; no velocity, EBS or part
    // volume calculation is applied. Used by firmware paths such as F_A155.
    bool SetOperatorLevelOverrides(unsigned channel, const uint8_t levels[4]);
    bool SetController(unsigned channel, const CTX81ZVoice &voice,
                       const CTX81ZPerformance::TPart &part,
                       uint8_t modWheel, uint8_t breath, uint8_t foot, uint8_t aftertouch);
    bool SetPitch(unsigned channel, const CTX81ZVoice &voice,
                  const CTX81ZPerformance::TPart &part,
                  uint8_t note, int16_t pitchBend = 0, int16_t pitchEGOffset = 0);
    bool KeyOn(unsigned channel);
    bool KeyOff(unsigned channel);
    bool SilenceChannel(unsigned channel);
private:
    bool Write(uint8_t address, uint8_t data);
    static uint8_t Scale(uint8_t value, uint8_t inMax, uint8_t outMax);
    static uint8_t NoteToKeyCode(unsigned note);
    static uint8_t OutputLevelToAttenuation(uint8_t outputLevel);
    static bool IsCarrier(uint8_t algorithm, unsigned operatorIndex);
    static uint8_t AlgorithmLevelOffset(uint8_t algorithm, unsigned operatorIndex);
    static uint8_t CalculateTotalLevel(const CTX81ZVoice::TOperator &op,
                                       uint8_t note, uint8_t velocity,
                                       uint8_t partVolume, uint8_t algorithm,
                                       unsigned operatorIndex);
    CTX81ZRegisterSink *m_pSink;
};

#endif // _tx81zopzdriver_h

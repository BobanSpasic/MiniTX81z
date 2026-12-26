//
// tx81zvoice.h
//
// Native TX81Z VMEM voice record accessors.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zvoice_h
#define _tx81zvoice_h

#include <stdint.h>

class CTX81ZVoice
{
public:
    static const unsigned DataSize = 128;
    static const unsigned VCEDSize = 93;
    static const unsigned ACEDSize = 23;
    static const unsigned OperatorCount = 4;
    static const unsigned OperatorDataSize = 10;
    static const unsigned NameLength = 10;

    struct TOperatorExtension
    {
        uint8_t EGShift;
        uint8_t FixedFrequency;
        uint8_t FixedFrequencyRange;
        uint8_t FixedFrequencyRangeMode; // ACED2 extension flag
        uint8_t Waveform;
        uint8_t FineFrequency;
    };

    struct TOperator
    {
        uint8_t AttackRate;
        uint8_t Decay1Rate;
        uint8_t Decay2Rate;
        uint8_t ReleaseRate;
        uint8_t Decay1Level;
        uint8_t LevelScaling;
        uint8_t LevelScalingNegative; // ACED2 sign flag
        uint8_t RateScaling;
        uint8_t EGBiasSensitivity;
        uint8_t AmplitudeModulationEnable;
        uint8_t KeyVelocitySensitivity; // Yamaha encoded value, 0..14
        int8_t KeyVelocitySensitivitySigned; // -7..+7 for synthesis
        uint8_t OutputLevel;
        uint8_t CoarseFrequency;
        uint8_t Multiple;
        uint8_t Detune2;
        uint8_t Detune;
        TOperatorExtension Extension;
    };

    struct TGlobal
    {
        uint8_t Sync, Feedback, Algorithm;
        uint8_t LFOSpeed, LFODelay, PitchModDepth, AmplitudeModDepth;
        uint8_t PitchModSensitivity, AmplitudeModSensitivity, LFOWaveform;
        uint8_t Transpose, PitchBendRange;
        uint8_t ChorusEnable, MonoMode, SustainEnable, PortamentoEnable, PortamentoMode;
        uint8_t PortamentoTime, FootControllerVolume;
        uint8_t ModWheelPitch, ModWheelAmplitude;
        uint8_t BreathControllerPitch, BreathControllerAmplitude;
        uint8_t BreathPitchBias, BreathEGBias;
        uint8_t PitchEnvelope[6];
        uint8_t ReverbRate, FootControllerPitch, FootControllerAmplitude;
    };

    CTX81ZVoice();
    explicit CTX81ZVoice(const uint8_t *data);
    bool Load(const uint8_t *data);
    bool LoadVCED(const uint8_t *data);
    bool ExportVCED(uint8_t *data) const;
    bool LoadACED(const uint8_t *data);
    bool ExportACED(uint8_t *data) const;
    bool LoadACED2(const uint8_t *data);
    bool ExportACED2(uint8_t *data) const;
    bool LoadACED3(const uint8_t *data);
    bool ExportACED3(uint8_t *data) const;
    bool LoadDelay(const uint8_t *data);
    bool ExportDelay(uint8_t *data) const;
    bool LoadEFEDS(const uint8_t *data);
    bool ExportEFEDS(uint8_t *data) const;
    void Clear();
    void GetName(char name[NameLength + 1]) const;
    void SetName(const char *name);
    bool GetOperatorParameter(unsigned operatorNumber,unsigned parameter,uint8_t *value) const;
    bool SetOperatorParameter(unsigned operatorNumber,unsigned parameter,uint8_t value);
    bool GetGlobalParameter(unsigned parameter,uint8_t *value) const;
    bool SetGlobalParameter(unsigned parameter,uint8_t value);
    bool GetOperatorData(unsigned operatorNumber, uint8_t data[OperatorDataSize]) const;
    bool GetOperatorExtension(unsigned operatorNumber, TOperatorExtension *extension) const;
    bool GetOperator(unsigned operatorNumber, TOperator *result) const;
    bool GetGlobalParameters(TGlobal *result) const;

    uint8_t GetAlgorithm() const { return m_Data[40] & 0x07; }
    uint8_t GetFeedback() const { return (m_Data[40] >> 3) & 0x07; }
    uint8_t GetSyncAndAlgorithmByte() const { return m_Data[40]; }
    uint8_t GetReverbRate() const { return m_Data[81] & 0x07; }
    uint8_t GetFootControllerPitch() const { return m_Data[82] & 0x7f; }
    uint8_t GetFootControllerAmplitude() const { return m_Data[83] & 0x7f; }
    const uint8_t *GetRawData() const { return m_Data; }

private:
    static int OperatorOffset(unsigned operatorNumber);
    static int ExtensionOffset(unsigned operatorNumber);
    uint8_t m_Data[DataSize];
};

#endif // _tx81zvoice_h

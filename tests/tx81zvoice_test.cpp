#include "../src/tx81zvoice.h"
#include "../src/tx81zvoiceext.h"
#include <assert.h>
#include <string.h>

int main()
{
    // The firmware labels live VCED byte 63 (VCED_PARAMS + 11) as
    // VCED_POLYMODE. The public VCED codec exposes this bit as MonoMode.
    uint8_t monoVCED[CTX81ZVoice::VCEDSize] = {};
    memset(monoVCED + 77, ' ', 10); // VCED voice name must be printable.
    monoVCED[63] = 1;
    CTX81ZVoice monoVoice;
    assert(monoVoice.LoadVCED(monoVCED));
    CTX81ZVoice::TGlobal monoGlobal;
    assert(monoVoice.GetGlobalParameters(&monoGlobal));
    assert(monoGlobal.MonoMode == 1);
    uint8_t monoRoundTrip[CTX81ZVoice::VCEDSize];
    assert(monoVoice.ExportVCED(monoRoundTrip));
    assert(monoRoundTrip[63] == 1);
    monoVCED[63] = 0;
    assert(monoVoice.LoadVCED(monoVCED));
    assert(monoVoice.GetGlobalParameters(&monoGlobal));
    assert(monoGlobal.MonoMode == 0);

    uint8_t data[CTX81ZVoice::DataSize] = {0};
    memcpy(data + 57, "TEST VOICE", 10);
    data[40] = 0x6d;
    data[41] = 44; data[42] = 55; data[43] = 66; data[44] = 77;
    data[45] = 0x35; data[46] = 24; data[47] = 2; data[48] = 0x1b;
    data[49] = 33; data[50] = 34; data[51] = 35; data[52] = 36;
    data[53] = 37; data[54] = 38; data[55] = 39; data[56] = 40;
    for (unsigned i = 0; i < 6; ++i) data[67 + i] = i + 1;
    data[81] = 7; data[82] = 88; data[83] = 44;
    data[30] = 11; data[10] = 22; data[20] = 33; data[0] = 44;
    data[35] = 99; data[36] = 0x6e; data[37] = 88; data[38] = 45; data[39] = 0x14;
    data[79] = 0x2b; data[80] = 0x73;
    CTX81ZVoice voice(data);
    char name[CTX81ZVoice::NameLength + 1]; voice.GetName(name);
    assert(strcmp(name, "TEST VOICE") == 0);
    assert(voice.GetAlgorithm() == 5 && voice.GetFeedback() == 5);
    CTX81ZVoice::TGlobal global;
    assert(voice.GetGlobalParameters(&global));
    assert(global.Sync == 1 && global.Feedback == 5 && global.Algorithm == 5);
    assert(global.LFOSpeed == 44 && global.LFODelay == 55);
    assert(global.PitchModDepth == 66 && global.AmplitudeModDepth == 77);
    assert(global.PitchModSensitivity == 3 && global.AmplitudeModSensitivity == 1);
    assert(global.LFOWaveform == 1 && global.Transpose == 24 && global.PitchBendRange == 2);
    assert(global.ChorusEnable == 1 && global.MonoMode == 1);
    assert(global.PortamentoEnable == 1 && global.PortamentoMode == 1);
    assert(global.PortamentoTime == 33 && global.FootControllerVolume == 34);
    assert(global.BreathControllerPitch == 37 && global.BreathControllerAmplitude == 38);
    assert(global.BreathPitchBias == 39 && global.BreathEGBias == 40);
    assert(global.PitchEnvelope[0] == 1 && global.PitchEnvelope[5] == 6);
    assert(global.ReverbRate == 7 && global.FootControllerPitch == 88);
    assert(voice.GetReverbRate() == 7 && voice.GetFootControllerPitch() == 88);
    assert(voice.GetFootControllerAmplitude() == 44);
    uint8_t op[CTX81ZVoice::OperatorDataSize];
    assert(voice.GetOperatorData(0, op) && op[0] == 11);
    assert(voice.GetOperatorData(1, op) && op[0] == 22);
    assert(voice.GetOperatorData(2, op) && op[0] == 33);
    assert(voice.GetOperatorData(3, op) && op[0] == 44);
    assert(!voice.GetOperatorData(4, op));
    CTX81ZVoice::TOperatorExtension ext;
    assert(voice.GetOperatorExtension(0, &ext));
    assert(ext.EGShift == 2 && ext.FixedFrequency == 1);
    assert(ext.FixedFrequencyRange == 3 && ext.FixedFrequencyRangeMode == 0);
    assert(ext.Waveform == 7 && ext.FineFrequency == 3);
    CTX81ZVoice::TOperator decoded;
    assert(voice.GetOperator(0, &decoded));
    assert(decoded.AttackRate == 11 && decoded.LevelScaling == 99);
    assert(decoded.AmplitudeModulationEnable == 1);
    assert(decoded.EGBiasSensitivity == 5 && decoded.KeyVelocitySensitivity == 6);
    assert(decoded.OutputLevel == 88 && decoded.CoarseFrequency == 45);
    assert(decoded.Multiple == 15 && decoded.Detune2 == 0); // F=45 is ratio 15.00.
    assert(decoded.RateScaling == 2 && decoded.Detune == 4);
    static const uint8_t expectedRatioMap[64] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
        0x08, 0x09, 0x0c, 0x0a, 0x0b, 0x10, 0x0d, 0x0e,
        0x14, 0x0f, 0x11, 0x18, 0x12, 0x13, 0x1c, 0x15,
        0x16, 0x20, 0x19, 0x17, 0x24, 0x1a, 0x1d, 0x28,
        0x1b, 0x1e, 0x2c, 0x21, 0x30, 0x1f, 0x22, 0x25,
        0x34, 0x23, 0x38, 0x26, 0x29, 0x3c, 0x2d, 0x27,
        0x2a, 0x31, 0x2e, 0x2b, 0x35, 0x32, 0x2f, 0x39,
        0x36, 0x33, 0x3d, 0x3a, 0x37, 0x3e, 0x3b, 0x3f
    };
    for (unsigned frequency = 0; frequency < 64; ++frequency)
    {
        uint8_t ratioData[CTX81ZVoice::DataSize] = {0};
        ratioData[38] = static_cast<uint8_t>(frequency); // OP1 CRS (RATIO)
        CTX81ZVoice ratioVoice(ratioData);
        CTX81ZVoice::TOperator ratioOp;
        assert(ratioVoice.GetOperator(0, &ratioOp));
        assert(ratioOp.Multiple == (expectedRatioMap[frequency] >> 2));
        assert(ratioOp.Detune2 == (expectedRatioMap[frequency] & 3));
    }

    data[0] = 0x80;
    assert(!voice.Load(data));
    voice.GetName(name);
    assert(strcmp(name, "TEST VOICE") == 0);

    uint8_t vced[CTX81ZVoice::VCEDSize] = {0};
    for (unsigned op = 0; op < 4; ++op)
    {
        uint8_t *p = vced + op * 13;
        p[0] = static_cast<uint8_t>(10 + op); p[1] = 11; p[2] = 12; p[3] = 13; p[4] = 14;
        p[5] = 50; p[6] = 2; p[7] = 3; p[8] = 1; p[9] = 4;
        p[10] = 88; p[11] = 45; p[12] = 4;
    }
    vced[52] = 5; vced[53] = 5; vced[54] = 44; vced[55] = 55;
    vced[56] = 66; vced[57] = 77; vced[58] = 1; vced[59] = 1;
    vced[60] = 3; vced[61] = 1; vced[62] = 24; vced[63] = 1;
    vced[64] = 2; vced[65] = 1; vced[66] = 33; vced[67] = 34;
    vced[68] = 1; vced[69] = 1; vced[70] = 1;
    vced[71] = 35; vced[72] = 36; vced[73] = 37; vced[74] = 38;
    vced[75] = 39; vced[76] = 40;
    memcpy(vced + 77, "TESTVOICE ", 10);
    vced[87] = 91; vced[88] = 82; vced[89] = 73;
    vced[90] = 61; vced[91] = 52; vced[92] = 43;
    CTX81ZVoice editVoice;
    assert(editVoice.LoadVCED(vced));
    CTX81ZVoice::TOperator editOp;
    // The edit-buffer block order is OP4, OP2, OP3, OP1; keep it aligned
    // with the VMEM record and the user-facing OP1..OP4 accessors.
    assert(editVoice.GetOperator(3, &editOp) && editOp.AttackRate == 10); // OP4
    assert(editVoice.GetOperator(1, &editOp) && editOp.AttackRate == 11); // OP2
    assert(editVoice.GetOperator(2, &editOp) && editOp.AttackRate == 12); // OP3
    assert(editVoice.GetOperator(0, &editOp) && editOp.AttackRate == 13); // OP1
    uint8_t exportedVced[CTX81ZVoice::VCEDSize];
    assert(editVoice.ExportVCED(exportedVced));
    assert(memcmp(vced, exportedVced, sizeof(vced)) == 0);
    assert(editVoice.GetOperator(0, &editOp));
    assert(editOp.AttackRate == 13 && editOp.RateScaling == 2);
    assert(editOp.EGBiasSensitivity == 3 && editOp.AmplitudeModulationEnable == 1);
    assert(editOp.KeyVelocitySensitivity == 4 && editOp.KeyVelocitySensitivitySigned == 4);
    assert(editOp.CoarseFrequency == 45);
    CTX81ZVoice::TGlobal editGlobal;
    assert(editVoice.GetGlobalParameters(&editGlobal));
    assert(editGlobal.Sync == 1 && editGlobal.PortamentoMode == 1);
    assert(editGlobal.BreathControllerPitch == 37 && editGlobal.BreathControllerAmplitude == 38);
    assert(editGlobal.BreathPitchBias == 39 && editGlobal.BreathEGBias == 40);
    assert(editGlobal.ChorusEnable == 1 && editGlobal.MonoMode == 1);
    assert(editGlobal.PitchEnvelope[0] == 91 && editGlobal.PitchEnvelope[5] == 43);
    // DX11/TX81Z KVS is 0..7. Values 8..14 are not valid VCED data.
    uint8_t negativeKvs[CTX81ZVoice::VCEDSize];
    memcpy(negativeKvs, vced, sizeof(vced));
    negativeKvs[9] = 10;
    assert(!editVoice.LoadVCED(negativeKvs));
    assert(editVoice.GetOperator(3, &editOp) && editOp.KeyVelocitySensitivity == 4);
    assert(editOp.KeyVelocitySensitivitySigned == 4);
    assert(editVoice.ExportVCED(exportedVced) && exportedVced[9] == 4);
    uint8_t invalidPeg[CTX81ZVoice::VCEDSize];
    memcpy(invalidPeg, vced, sizeof(vced)); invalidPeg[90] = 100;
    assert(!editVoice.LoadVCED(invalidPeg));

    uint8_t aced[CTX81ZVoice::ACEDSize];
    for (unsigned op = 0; op < 4; ++op)
    {
        aced[op * 5] = static_cast<uint8_t>(op & 1); aced[op * 5 + 1] = static_cast<uint8_t>(op);
        aced[op * 5 + 2] = static_cast<uint8_t>(4 + op); aced[op * 5 + 3] = static_cast<uint8_t>(5 + (op % 3)); aced[op * 5 + 4] = 2;
    }
    aced[20] = 7; aced[21] = 88; aced[22] = 44;
    assert(editVoice.LoadACED(aced));
    uint8_t exportedAced[CTX81ZVoice::ACEDSize];
    assert(editVoice.ExportACED(exportedAced));
    assert(memcmp(aced, exportedAced, sizeof(aced)) == 0);
    assert(editVoice.GetOperator(0, &editOp));
    assert(editOp.Extension.EGShift == 2 && editOp.Extension.FixedFrequency == 1);
    assert(editOp.Extension.FixedFrequencyRange == 3);
    assert(editOp.Extension.Waveform == 5 && editOp.Extension.FineFrequency == 7);
    assert(editVoice.GetOperator(1, &editOp)); // OP2 is the second VCED/ACED block.
    assert(editOp.Extension.FixedFrequency == 1 && editOp.Extension.FixedFrequencyRange == 1);
    assert(editOp.Extension.Waveform == 6 && editOp.Extension.FineFrequency == 5);
    assert(editVoice.GetGlobalParameters(&editGlobal));
    assert(editGlobal.ReverbRate == 7 && editGlobal.FootControllerPitch == 88);
    uint8_t aced2[CTX81ZVoiceExt::ACED2Size] = {45, 46, 50, 47, 1, 0, 1, 0, 0x0b, 0};
    assert(editVoice.LoadACED2(aced2));
    uint8_t exportedAced2[CTX81ZVoiceExt::ACED2Size];
    assert(editVoice.ExportACED2(exportedAced2));
    assert(memcmp(aced2, exportedAced2, 10) == 0);
    assert(editVoice.GetOperator(1, &editOp));
    assert(editOp.Extension.FixedFrequencyRangeMode == 0);
    assert(editOp.LevelScalingNegative == 0);
    uint8_t aced3[CTX81ZVoiceExt::ACED3Size] = {12, 50, 90, 1, 75, 88, 77};
    aced3[7] = 2;
    aced3[8] = 123;
    assert(editVoice.LoadACED3(aced3));
    uint8_t exportedAced3[CTX81ZVoiceExt::ACED3Size];
    assert(editVoice.ExportACED3(exportedAced3));
    assert(memcmp(aced3, exportedAced3, 7) == 0);
    for (unsigned i = 7; i < 20; ++i) assert(exportedAced3[i] == 0);
    // Loading a VCED core must preserve independently transferred DX11
    // extension groups rather than silently zeroing ACED/ACED2/ACED3 data.
    uint8_t retainedAced[CTX81ZVoice::ACEDSize], retainedAcedAfter[CTX81ZVoice::ACEDSize];
    uint8_t retainedAced2[CTX81ZVoiceExt::ACED2Size], retainedAced2After[CTX81ZVoiceExt::ACED2Size];
    uint8_t retainedAced3[CTX81ZVoiceExt::ACED3Size], retainedAced3After[CTX81ZVoiceExt::ACED3Size];
    assert(editVoice.ExportACED(retainedAced) && editVoice.ExportACED2(retainedAced2));
    assert(editVoice.ExportACED3(retainedAced3));
    assert(editVoice.LoadVCED(vced));
    assert(editVoice.ExportACED(retainedAcedAfter) && editVoice.ExportACED2(retainedAced2After));
    assert(editVoice.ExportACED3(retainedAced3After));
    assert(memcmp(retainedAced, retainedAcedAfter, sizeof(retainedAced)) == 0);
    assert(memcmp(retainedAced2, retainedAced2After, sizeof(retainedAced2)) == 0);
    assert(memcmp(retainedAced3, retainedAced3After, sizeof(retainedAced3)) == 0);

    uint8_t invalidAced[CTX81ZVoice::ACEDSize];
    memcpy(invalidAced, aced, sizeof(aced)); invalidAced[0] = 2;
    assert(!editVoice.LoadACED(invalidAced));
    return 0;
}

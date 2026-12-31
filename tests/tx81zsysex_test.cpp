#include "../src/tx81zsysex.h"
#include <assert.h>
#include <string.h>
#include <vector>

static std::vector<uint8_t> MakeMessage(uint8_t format, size_t dataSize, const char *magic = 0, uint8_t sizeHigh = 0xff, uint8_t sizeLow = 0xff)
{
    std::vector<uint8_t> message(8 + dataSize, 0);
    message[0] = 0xf0; message[1] = 0x43; message[2] = 0x00; message[3] = format;
    message[4] = sizeHigh == 0xff ? static_cast<uint8_t>((dataSize >> 7) & 0x7f) : sizeHigh;
    message[5] = sizeLow == 0xff ? static_cast<uint8_t>(dataSize & 0x7f) : sizeLow;
    if (magic != 0) memcpy(&message[6], magic, 10);
    for (size_t i = magic != 0 ? 10 : 0; i < dataSize; ++i)
        message[6 + i] = static_cast<uint8_t>(i & 0x7f);
    message[6 + dataSize] = CTX81ZSysEx::CalculateChecksum(&message[6], dataSize);
    message[7 + dataSize] = 0xf7;
    return message;
}

int main()
{
    CTX81ZSysEx::TVoiceBank voices;
    std::vector<uint8_t> vmem = MakeMessage(0x04, 4096, 0, 0x20, 0x00);
    assert(vmem[4] == 0x20 && vmem[5] == 0x00);
    assert(CTX81ZSysEx::ParseVoiceBank(vmem.data(), vmem.size(), &voices) == CTX81ZSysEx::ResultOK);
    std::vector<uint8_t> invalidPegBank = vmem;
    invalidPegBank[6 + 67] = 100;
    invalidPegBank[6 + 4096] = CTX81ZSysEx::CalculateChecksum(&invalidPegBank[6], 4096);
    assert(CTX81ZSysEx::ParseVoiceBank(invalidPegBank.data(), invalidPegBank.size(), &voices) == CTX81ZSysEx::ResultDataByte);
    std::vector<uint8_t> wrongVmemHeader = vmem;
    wrongVmemHeader[4] = 0x10;
    assert(CTX81ZSysEx::ParseVoiceBank(wrongVmemHeader.data(), wrongVmemHeader.size(), &voices) == CTX81ZSysEx::ResultHeader);

    CTX81ZSysEx::TPerformanceBank performances;
    std::vector<uint8_t> pmem = MakeMessage(0x7e, 2442, "LM  8976PM");
    assert(pmem[4] == 0x13 && pmem[5] == 0x0a);
    assert(CTX81ZSysEx::ParsePerformanceBank(pmem.data(), pmem.size(), &performances) == CTX81ZSysEx::ResultOK);

    uint8_t pced[CTX81ZSysEx::PerformanceEditSize];
    std::vector<uint8_t> performanceEdit = MakeMessage(0x7e, 120, "LM  8976PE");
    // Replace the helper's generic incrementing payload with valid PCED
    // parameter bytes; preserve byte 0 = 10 for the header-offset assertion.
    performanceEdit[16] = 10;
    for (unsigned part = 0; part < 8; ++part)
    {
        performanceEdit[16 + part * 12 + 1] = 0;
        performanceEdit[16 + part * 12 + 2] = 0;
    }
    performanceEdit[126] = CTX81ZSysEx::CalculateChecksum(&performanceEdit[6], 120);
    assert(CTX81ZSysEx::ParsePerformanceEdit(performanceEdit.data(), performanceEdit.size(), pced) == CTX81ZSysEx::ResultOK);
    assert(pced[0] == 10); // The 10-byte LM header is not part of the PCED parameter array.

    uint8_t vced[CTX81ZSysEx::VoiceEditSize];
    std::vector<uint8_t> voiceEdit = MakeMessage(0x03, 93);
    assert(CTX81ZSysEx::ParseVoiceEdit(voiceEdit.data(), voiceEdit.size(), vced) == CTX81ZSysEx::ResultOK);
    std::vector<uint8_t> invalidPegVced = voiceEdit;
    invalidPegVced[6 + 87] = 100;
    invalidPegVced[6 + 93] = CTX81ZSysEx::CalculateChecksum(&invalidPegVced[6], 93);
    assert(CTX81ZSysEx::ParseVoiceEdit(invalidPegVced.data(), invalidPegVced.size(), vced) == CTX81ZSysEx::ResultDataByte);

    uint8_t aced2[CTX81ZSysEx::AdditionalVoiceEdit2Size];
    std::vector<uint8_t> additionalEdit2 = MakeMessage(0x7e, 20, "LM  8023AE");
    const uint8_t aced2Fixture[10] = {20, 21, 50, 22, 1, 0, 1, 0, 9, 0};
    memcpy(&additionalEdit2[16], aced2Fixture, 10);
    additionalEdit2[26] = CTX81ZSysEx::CalculateChecksum(&additionalEdit2[6], 20);
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit2(additionalEdit2.data(), additionalEdit2.size(), aced2) == CTX81ZSysEx::ResultOK);
    uint8_t aced3[CTX81ZSysEx::AdditionalVoiceEdit3Size];
    std::vector<uint8_t> additionalEdit3 = MakeMessage(0x7e, 30, "LM  8073AE");
    const uint8_t aced3Fixture[20] = {10, 50, 90, 1, 75, 88, 77};
    memcpy(&additionalEdit3[16], aced3Fixture, 20);
    additionalEdit3[36] = CTX81ZSysEx::CalculateChecksum(&additionalEdit3[6], 30);
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit3(additionalEdit3.data(), additionalEdit3.size(), aced3) == CTX81ZSysEx::ResultOK);
    // The same layouts can be serialized again for round-trip transfer.
    uint8_t builtBank[4104]; size_t builtLength = 0;
    assert(CTX81ZSysEx::BuildVoiceBank(&voices, 3, builtBank, sizeof(builtBank), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtBank) && builtBank[2] == 3);
    CTX81ZSysEx::TVoiceBank rebuiltVoices;
    assert(CTX81ZSysEx::ParseVoiceBank(builtBank, builtLength, &rebuiltVoices) == CTX81ZSysEx::ResultOK);
    assert(memcmp(&voices, &rebuiltVoices, sizeof(voices)) == 0);
    uint8_t builtVced[101];
    assert(CTX81ZSysEx::BuildVoiceEdit(vced, 2, builtVced, sizeof(builtVced), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtVced));
    // TX81Z Transmit Channel is the channel nibble in outgoing voice SysEx,
    // independent of the MiniDexed input-channel map.
    for (uint8_t txChannel = 0; txChannel < 16; ++txChannel)
    {
        assert(CTX81ZSysEx::BuildVoiceEdit(vced, txChannel, builtVced,
            sizeof(builtVced), &builtLength) == CTX81ZSysEx::ResultOK);
        assert(builtVced[2] == txChannel);
    }
    uint8_t rebuiltVced[CTX81ZSysEx::VoiceEditSize];
    assert(CTX81ZSysEx::ParseVoiceEdit(builtVced, builtLength, rebuiltVced) == CTX81ZSysEx::ResultOK);
    assert(memcmp(vced, rebuiltVced, sizeof(vced)) == 0);
    uint8_t builtAced2[28];
    assert(CTX81ZSysEx::BuildUniversalEdit("LM  8023AE", aced2Fixture, sizeof(aced2Fixture), 0,
        builtAced2, sizeof(builtAced2), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtAced2));
    uint8_t rebuiltAced2[10];
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit2(builtAced2, builtLength, rebuiltAced2) == CTX81ZSysEx::ResultOK);
    assert(memcmp(aced2Fixture, rebuiltAced2, sizeof(aced2Fixture)) == 0);
    uint8_t builtPerformanceBank[2450];
    assert(CTX81ZSysEx::BuildPerformanceBank(&performances, 1, builtPerformanceBank,
        sizeof(builtPerformanceBank), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtPerformanceBank) && builtPerformanceBank[2] == 1);
    CTX81ZSysEx::TPerformanceBank rebuiltPerformances;
    assert(CTX81ZSysEx::ParsePerformanceBank(builtPerformanceBank, builtLength, &rebuiltPerformances) == CTX81ZSysEx::ResultOK);
    assert(memcmp(&performances, &rebuiltPerformances, sizeof(performances)) == 0);
    uint8_t builtPced[128], rebuiltPced[CTX81ZSysEx::PerformanceEditSize];
    assert(CTX81ZSysEx::BuildPerformanceEdit(pced, 4, builtPced, sizeof(builtPced), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtPced));
    assert(CTX81ZSysEx::ParsePerformanceEdit(builtPced, builtLength, rebuiltPced) == CTX81ZSysEx::ResultOK);
    assert(memcmp(pced, rebuiltPced, sizeof(pced)) == 0);

    // PCED packs the voice index's eighth bit into wire byte 1 bit 0.
    // Exercise both sides of the 127/128 boundary and the five-bank limit.
    uint8_t rawPced[CTX81ZSysEx::PerformanceEditSize] = {0};
    const uint8_t voiceTargets[4] = {0, 127, 128, 159};
    for (unsigned part = 0; part < 4; ++part)
    {
        rawPced[part * 12 + 1] = 0;
        rawPced[part * 12 + 2] = voiceTargets[part];
    }
    assert(CTX81ZSysEx::BuildPerformanceEdit(rawPced, 4, builtPced,
        sizeof(builtPced), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtPced[17] == 0 && builtPced[18] == 0);
    assert(builtPced[29] == 0 && builtPced[30] == 127);
    assert(builtPced[41] == 1 && builtPced[42] == 0);
    assert(builtPced[53] == 1 && builtPced[54] == 31);
    assert(CTX81ZSysEx::ParsePerformanceEdit(builtPced, builtLength,
        rebuiltPced) == CTX81ZSysEx::ResultOK);
    assert(memcmp(rawPced, rebuiltPced, sizeof(rawPced)) == 0);

    // The packed voice MSB is a single wire bit. Reject values above one
    // without committing a partial decode.
    builtPced[17] = 2;
    builtPced[126] = CTX81ZSysEx::CalculateChecksum(&builtPced[6], 120);
    assert(CTX81ZSysEx::ParsePerformanceEdit(builtPced, builtLength,
        rebuiltPced) == CTX81ZSysEx::ResultDataByte);
    assert(CTX81ZSysEx::BuildVoiceBank(&voices, 0, builtBank, 1, &builtLength) == CTX81ZSysEx::ResultCapacity);

    uint8_t aced[CTX81ZSysEx::AdditionalVoiceEditSize];
    std::vector<uint8_t> additionalEdit = MakeMessage(0x7e, 33, "LM  8976AE");
    const uint8_t acedFixture[23] = {1,3,4,5,2, 0,4,6,3,1, 1,2,7,4,3, 0,1,8,2,1, 7,88,44};
    memcpy(&additionalEdit[16], acedFixture, 23);
    additionalEdit[39] = CTX81ZSysEx::CalculateChecksum(&additionalEdit[6], 33);
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit(additionalEdit.data(), additionalEdit.size(), aced) == CTX81ZSysEx::ResultOK);

    std::vector<uint8_t> bad = vmem;
    bad[6 + 15] |= 0x80;
    assert(CTX81ZSysEx::ParseVoiceBank(bad.data(), bad.size(), &voices) == CTX81ZSysEx::ResultDataByte);
    bad = vmem; bad[6 + 4096] ^= 1;
    assert(CTX81ZSysEx::ParseVoiceBank(bad.data(), bad.size(), &voices) == CTX81ZSysEx::ResultChecksum);
    bad = vmem; bad.back() = 0;
    assert(CTX81ZSysEx::ParseVoiceBank(bad.data(), bad.size(), &voices) == CTX81ZSysEx::ResultEndOfExclusive);
    assert(CTX81ZSysEx::ParseVoiceBank(vmem.data(), vmem.size() - 1, &voices) == CTX81ZSysEx::ResultLength);

    // DX11 microtuning and effect setup dumps use the universal Yamaha
    // format, but are distinct from the TX81Z-family DELAY/EFEDS messages.
    uint8_t octave[CTX81ZSysEx::MicroTuningOctaveSize];
    uint8_t full[CTX81ZSysEx::MicroTuningFullSize];
    uint8_t effect[CTX81ZSysEx::EffectGroupSize];
    std::vector<uint8_t> octaveMessage = MakeMessage(0x7e, 34, "LM  MCRTE0");
    std::vector<uint8_t> fullMessage = MakeMessage(0x7e, 266, "LM  MCRTE1", 0x02, 0x0a);
    std::vector<uint8_t> effectMessage = MakeMessage(0x7e, 65, "LM  8976S4");
    assert(CTX81ZSysEx::ParseMicroTuningOctave(octaveMessage.data(), octaveMessage.size(), octave) == CTX81ZSysEx::ResultOK);
    assert(CTX81ZSysEx::ParseMicroTuningFull(fullMessage.data(), fullMessage.size(), full) == CTX81ZSysEx::ResultOK);

    // Per-TG user table storage is transactional and exposes the firmware's
    // two-byte entry representation without prematurely interpreting presets.
    CTX81ZSysEx::TUserMicroTuning userMicroTuning;
    CTX81ZSysEx::TUserMicroTuning::TEntry tuningEntry = {};
    assert(!userMicroTuning.IsOctaveLoaded() && !userMicroTuning.IsFullLoaded());
    assert(!userMicroTuning.GetOctaveEntry(0, &tuningEntry));
    assert(userMicroTuning.LoadOctave(octaveMessage.data(), octaveMessage.size()));
    assert(userMicroTuning.IsOctaveLoaded() && !userMicroTuning.IsFullLoaded());
    assert(userMicroTuning.GetOctaveEntry(0, &tuningEntry));
    assert(tuningEntry.EncodedSemitone == octave[0] && tuningEntry.Fraction == octave[1]);
    assert(userMicroTuning.GetOctaveEntry(11, &tuningEntry));
    assert(tuningEntry.EncodedSemitone == octave[22] && tuningEntry.Fraction == octave[23]);
    assert(!userMicroTuning.GetOctaveEntry(12, &tuningEntry));
    std::vector<uint8_t> badOctaveMessage = octaveMessage;
    badOctaveMessage[badOctaveMessage.size() - 2] ^= 1;
    assert(!userMicroTuning.LoadOctave(badOctaveMessage.data(), badOctaveMessage.size()));
    assert(userMicroTuning.GetOctaveEntry(0, &tuningEntry));
    assert(tuningEntry.EncodedSemitone == octave[0] && tuningEntry.Fraction == octave[1]);

    assert(userMicroTuning.LoadFull(fullMessage.data(), fullMessage.size()));
    assert(userMicroTuning.IsFullLoaded());
    assert(userMicroTuning.GetFullEntry(0, &tuningEntry));
    assert(tuningEntry.EncodedSemitone == full[0] && tuningEntry.Fraction == full[1]);
    assert(userMicroTuning.GetFullEntry(127, &tuningEntry));
    assert(tuningEntry.EncodedSemitone == full[254] && tuningEntry.Fraction == full[255]);
    assert(!userMicroTuning.GetFullEntry(128, &tuningEntry));
    std::vector<uint8_t> badFullMessage = fullMessage;
    badFullMessage[badFullMessage.size() - 2] ^= 1;
    assert(!userMicroTuning.LoadFull(badFullMessage.data(), badFullMessage.size()));
    assert(userMicroTuning.GetFullEntry(127, &tuningEntry));
    assert(tuningEntry.EncodedSemitone == full[254] && tuningEntry.Fraction == full[255]);
    userMicroTuning.Reset();
    assert(!userMicroTuning.IsOctaveLoaded() && !userMicroTuning.IsFullLoaded());
    assert(CTX81ZSysEx::ParseEffectGroup(2, effectMessage.data(), effectMessage.size(), effect) == CTX81ZSysEx::ResultOK);
    assert(CTX81ZSysEx::ParseEffectGroup(4, effectMessage.data(), effectMessage.size(), effect) == CTX81ZSysEx::ResultHeader);

    // DX11 effect-group payload semantics: four memories, each with Delay,
    // Pan, and twelve four-note chord maps. Loading is transactional.
    for (unsigned i = 0; i < CTX81ZSysEx::EffectGroupSize; ++i)
        effectMessage[16 + i] = 24;
    effectMessage[16] = 6;   // 0.06 s
    effectMessage[17] = 24;  // no pitch shift
    effectMessage[18] = 0;
    effectMessage[19] = 95;
    effectMessage[20] = 0;   // LFO pan
    effectMessage[21] = 0;   // I -> II
    effectMessage[22] = 25;
    effectMessage[23] = 14;  // first C3 chord note, encoded relative value
    effectMessage[24] = 19;
    effectMessage[25] = 24;
    effectMessage[26] = 37;
    effectMessage[70] = 49;  // explicit unused chord slot
    effectMessage[71] = CTX81ZSysEx::CalculateChecksum(&effectMessage[6], 65);
    assert(CTX81ZSysEx::ParseEffectGroup(2, effectMessage.data(), effectMessage.size(), effect) == CTX81ZSysEx::ResultOK);
    CTX81ZSysEx::TEffectMemoryBank effectBank;
    CTX81ZSysEx::TEffectMemoryBank::TMemory effectMemory = {};
    assert(!effectBank.IsLoaded(2));
    assert(!effectBank.Get(2, &effectMemory));
    assert(effectBank.LoadSysEx(2, effectMessage.data(), effectMessage.size()));
    assert(effectBank.IsLoaded(2) && !effectBank.IsLoaded(1));
    assert(effectBank.Get(2, &effectMemory));
    assert(effectMemory.DelayTime == 6 && effectMemory.DelayPitch == 24);
    assert(effectMemory.DelayFeedback == 0 && effectMemory.DelayLevel == 95);
    assert(effectMemory.PanSelect == 0 && effectMemory.PanDirection == 0);
    assert(effectMemory.PanRange == 25);
    assert(effectMemory.ChordNotes[0][0] == 14);
    assert(effectMemory.ChordNotes[0][1] == 19);
    assert(effectMemory.ChordNotes[0][2] == 24);
    assert(effectMemory.ChordNotes[0][3] == 37);
    assert(effectMemory.ChordNotes[11][3] == 49);

    // Each DX11 EFG bulk identifier (S2..S5) must load only its matching
    // zero-based host memory. Exercise all four identities, not only EFG3.
    CTX81ZSysEx::TEffectMemoryBank allEffectGroups;
    for (unsigned group = 0; group < 4; ++group)
    {
        char groupMagic[11] = "LM  8976S2";
        groupMagic[9] = static_cast<char>('2' + group);
        std::vector<uint8_t> groupMessage = MakeMessage(0x7e, 65, groupMagic);
        for (unsigned i = 0; i < CTX81ZSysEx::EffectGroupSize; ++i)
            groupMessage[16 + i] = 24;
        groupMessage[16] = static_cast<uint8_t>(10 + group); // Delay time
        groupMessage[17] = 24; // Delay pitch
        groupMessage[18] = 0;  // Delay feedback
        groupMessage[19] = 95; // Delay level
        groupMessage[20] = 0;  // Pan select
        groupMessage[21] = 0;  // Pan direction
        groupMessage[22] = 25; // Pan range
        groupMessage[71] = CTX81ZSysEx::CalculateChecksum(&groupMessage[6], 65);
        assert(allEffectGroups.LoadSysEx(group, groupMessage.data(), groupMessage.size()));
        assert(allEffectGroups.IsLoaded(group));
        assert(allEffectGroups.Get(group, &effectMemory));
        assert(effectMemory.DelayTime == 10 + group);
    }
    assert(!allEffectGroups.LoadSysEx(4, effectMessage.data(), effectMessage.size()));

    // Verify the corresponding outbound bulk builders preserve each EFG
    // identity and the complete 55-byte payload.
    {
        uint8_t effectData[CTX81ZSysEx::EffectGroupSize] = {};
        effectData[0] = 12; effectData[1] = 24; effectData[2] = 3;
        effectData[3] = 80; effectData[4] = 1; effectData[5] = 1;
        effectData[6] = 40;
        for (unsigned i = 7; i < CTX81ZSysEx::EffectGroupSize; ++i)
            effectData[i] = static_cast<uint8_t>(i % 50);
        for (unsigned group = 0; group < 4; ++group)
        {
            uint8_t outbound[73] = {};
            size_t written = 0;
            assert(CTX81ZSysEx::BuildEffectGroup(group, effectData, 5,
                outbound, sizeof(outbound), &written) == CTX81ZSysEx::ResultOK);
            assert(written == sizeof(outbound));
            uint8_t parsed[CTX81ZSysEx::EffectGroupSize] = {};
            assert(CTX81ZSysEx::ParseEffectGroup(group, outbound, written, parsed)
                == CTX81ZSysEx::ResultOK);
            assert(memcmp(parsed, effectData, sizeof(effectData)) == 0);
        }

        // Bulk builders must enforce the same semantic ranges as the receive
        // parser and the in-memory EFG bank.
        uint8_t invalidEffect[CTX81ZSysEx::EffectGroupSize];
        uint8_t invalidOutbound[73] = {};
        size_t invalidWritten = 0;
        memcpy(invalidEffect, effectData, sizeof(invalidEffect));
        invalidEffect[1] = 49; // Delay pitch maximum is 48.
        assert(CTX81ZSysEx::BuildEffectGroup(0, invalidEffect, 5,
            invalidOutbound, sizeof(invalidOutbound), &invalidWritten) == CTX81ZSysEx::ResultDataByte);
        memcpy(invalidEffect, effectData, sizeof(invalidEffect));
        invalidEffect[54] = 50; // Chord note encoding maximum is 49.
        assert(CTX81ZSysEx::BuildEffectGroup(0, invalidEffect, 5,
            invalidOutbound, sizeof(invalidOutbound), &invalidWritten) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectGroup(0, 0, 5,
            invalidOutbound, sizeof(invalidOutbound), &invalidWritten) == CTX81ZSysEx::ResultNull);
    }

    // Voice parameter 93 is a separate four-bit OP_ENABLE change.
    {
        const uint8_t operatorEnableMessage[7] = {
            0xF0, 0x43, 0x13, 0x12, 0x5D, 0x0B, 0xF7
        };
        CTX81ZSysEx::TOperatorEnableChange change = {};
        assert(CTX81ZSysEx::ParseOperatorEnableChange(
            operatorEnableMessage, sizeof(operatorEnableMessage), &change)
            == CTX81ZSysEx::ResultOK);
        assert(change.Channel == 3 && change.Data == 0x0B);
        uint8_t invalidData[7];
        memcpy(invalidData, operatorEnableMessage, sizeof(invalidData));
        invalidData[5] = 0x10;
        assert(CTX81ZSysEx::ParseOperatorEnableChange(
            invalidData, sizeof(invalidData), &change)
            == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::ParseOperatorEnableChange(
            operatorEnableMessage, sizeof(operatorEnableMessage) - 1, &change)
            == CTX81ZSysEx::ResultLength);
        uint8_t invalidHeader[7];
        memcpy(invalidHeader, operatorEnableMessage, sizeof(invalidHeader));
        invalidHeader[4] = 0x5C;
        assert(CTX81ZSysEx::ParseOperatorEnableChange(
            invalidHeader, sizeof(invalidHeader), &change)
            == CTX81ZSysEx::ResultHeader);
        memcpy(invalidHeader, operatorEnableMessage, sizeof(invalidHeader));
        invalidHeader[3] = 0x10; // SYS subgroup is not the VCED subgroup.
        assert(CTX81ZSysEx::ParseOperatorEnableChange(
            invalidHeader, sizeof(invalidHeader), &change)
            == CTX81ZSysEx::ResultHeader);
    }

    // DX11 single-parameter effect changes use k=124,120,121,122 for EFG1..4.
    const uint8_t effectGroupCodes[4] = {124, 120, 121, 122};
    for (unsigned group = 0; group < 4; ++group)
    {
        uint8_t changeMessage[8] = {
            0xf0, 0x43, static_cast<uint8_t>(0x13), 0x20,
            effectGroupCodes[group], 3, 77, 0xf7
        };
        CTX81ZSysEx::TEffectParameterChange change = {};
        assert(CTX81ZSysEx::ParseEffectParameterChange(
            changeMessage, sizeof(changeMessage), &change) == CTX81ZSysEx::ResultOK);
        assert(change.Channel == 3 && change.Group == group);
        assert(change.Parameter == 3 && change.Data == 77);
    }

    // Outbound single-parameter changes must use the matching Yamaha
    // parameter-number selector for each of the four independent EFG banks.
    for (unsigned group = 0; group < 4; ++group)
    {
        uint8_t outbound[8] = {};
        size_t outboundLength = 0;
        assert(CTX81ZSysEx::BuildEffectParameterChange(3, group, 54, 49,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultOK);
        assert(outboundLength == sizeof(outbound));
        assert(outbound[2] == 0x13 && outbound[3] == 0x20);
        assert(outbound[4] == effectGroupCodes[group]);
        assert(outbound[5] == 54 && outbound[6] == 49);
        CTX81ZSysEx::TEffectParameterChange decoded = {};
        assert(CTX81ZSysEx::ParseEffectParameterChange(
            outbound, outboundLength, &decoded) == CTX81ZSysEx::ResultOK);
        assert(decoded.Channel == 3 && decoded.Group == group);
        assert(decoded.Parameter == 54 && decoded.Data == 49);
    }
    {
        uint8_t outbound[8] = {};
        size_t outboundLength = 99;
        assert(CTX81ZSysEx::BuildEffectParameterChange(16, 0, 0, 0,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 4, 0, 0,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 55, 0,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 0, 128,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 1, 49,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 2, 8,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 3, 100,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 4, 3,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 5, 2,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 6, 100,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 7, 50,
            outbound, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultDataByte);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 0, 0,
            outbound, 7, &outboundLength) == CTX81ZSysEx::ResultCapacity);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 0, 0,
            0, sizeof(outbound), &outboundLength) == CTX81ZSysEx::ResultNull);
        assert(CTX81ZSysEx::BuildEffectParameterChange(0, 0, 0, 0,
            outbound, sizeof(outbound), 0) == CTX81ZSysEx::ResultNull);
    }

    uint8_t effectChange[8] = {0xf0, 0x43, 0x10, 0x20, 121, 3, 77, 0xf7};
    CTX81ZSysEx::TEffectParameterChange parsedEffectChange = {};

    // Receive-side validation enforces the same Yamaha parameter ranges.
    effectChange[5] = 1; effectChange[6] = 49;
    assert(CTX81ZSysEx::ParseEffectParameterChange(
        effectChange, sizeof(effectChange), &parsedEffectChange) == CTX81ZSysEx::ResultDataByte);
    effectChange[5] = 7; effectChange[6] = 50;
    assert(CTX81ZSysEx::ParseEffectParameterChange(
        effectChange, sizeof(effectChange), &parsedEffectChange) == CTX81ZSysEx::ResultDataByte);
    effectChange[5] = 3; effectChange[6] = 77;
    assert(CTX81ZSysEx::ParseEffectParameterChange(
        effectChange, sizeof(effectChange), &parsedEffectChange) == CTX81ZSysEx::ResultOK);
    assert(parsedEffectChange.Group == 2);
    assert(effectBank.SetParameter(2, parsedEffectChange.Parameter, parsedEffectChange.Data));
    assert(effectBank.Get(2, &effectMemory) && effectMemory.DelayLevel == 77);
    assert(!effectBank.SetParameter(2, 3, 100)); // Effect level max is 99.
    assert(effectBank.Get(2, &effectMemory) && effectMemory.DelayLevel == 77);
    effectChange[5] = 55;
    assert(CTX81ZSysEx::ParseEffectParameterChange(
        effectChange, sizeof(effectChange), &parsedEffectChange) == CTX81ZSysEx::ResultDataByte);
    effectChange[5] = 3; effectChange[6] = 0x80;
    assert(CTX81ZSysEx::ParseEffectParameterChange(
        effectChange, sizeof(effectChange), &parsedEffectChange) == CTX81ZSysEx::ResultDataByte);
    effectChange[6] = 77; effectChange[4] = 123;
    assert(CTX81ZSysEx::ParseEffectParameterChange(
        effectChange, sizeof(effectChange), &parsedEffectChange) == CTX81ZSysEx::ResultHeader);

    std::vector<uint8_t> invalidEffectMessage = effectMessage;
    invalidEffectMessage[70] = 50; // chord values are 0..49
    invalidEffectMessage[71] = CTX81ZSysEx::CalculateChecksum(&invalidEffectMessage[6], 65);
    assert(!effectBank.LoadSysEx(2, invalidEffectMessage.data(), invalidEffectMessage.size()));
    assert(effectBank.Get(2, &effectMemory));
    assert(effectMemory.ChordNotes[11][3] == 49); // rejected data did not replace live memory
    assert(!effectBank.LoadSysEx(4, effectMessage.data(), effectMessage.size()));
    effectBank.Reset();
    assert(!effectBank.IsLoaded(2) && !effectBank.Get(2, &effectMemory));

    // Yamaha DX11 bulk reception semantics: groups are retained only when
    // their required predecessors were received consecutively.
    CTX81ZSysEx::TVoiceEditSequence sequence;
    CTX81ZSysEx::TVoiceEditReset reset = sequence.ReceiveVCED();
    assert(reset.ClearACED && reset.ClearACED2); // VCED alone.
    sequence.ReceiveACED2();
    reset = sequence.ReceiveACED();
    assert(!reset.ClearACED && !reset.ClearACED2); // ACED2 -> ACED.
    reset = sequence.ReceiveVCED();
    assert(!reset.ClearACED && !reset.ClearACED2); // ACED2 -> ACED -> VCED.
    reset = sequence.ReceiveACED();
    assert(reset.ClearACED2); // ACED alone initializes ACED2.
    reset = sequence.ReceiveVCED();
    assert(!reset.ClearACED && reset.ClearACED2); // ACED -> VCED.
    sequence.ReceiveACED2();
    sequence.BreakSequence(); // An unrelated SysEx interrupts the sequence.
    reset = sequence.ReceiveVCED();
    assert(reset.ClearACED && reset.ClearACED2);
    uint8_t builtOctave[42], builtFull[274], builtEffect[73], rebuiltOctave[24], rebuiltFull[256], rebuiltEffect[55];
    assert(CTX81ZSysEx::BuildMicroTuningOctave(octave, 0, builtOctave, sizeof(builtOctave), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtOctave));
    assert(CTX81ZSysEx::ParseMicroTuningOctave(builtOctave, builtLength, rebuiltOctave) == CTX81ZSysEx::ResultOK);
    assert(memcmp(octave, rebuiltOctave, sizeof(octave)) == 0);
    assert(CTX81ZSysEx::BuildMicroTuningFull(full, 0, builtFull, sizeof(builtFull), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtFull));
    assert(CTX81ZSysEx::ParseMicroTuningFull(builtFull, builtLength, rebuiltFull) == CTX81ZSysEx::ResultOK);
    assert(memcmp(full, rebuiltFull, sizeof(full)) == 0);
    assert(CTX81ZSysEx::BuildEffectGroup(2, effect, 0, builtEffect, sizeof(builtEffect), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtEffect));
    assert(CTX81ZSysEx::ParseEffectGroup(2, builtEffect, builtLength, rebuiltEffect) == CTX81ZSysEx::ResultOK);
    assert(memcmp(effect, rebuiltEffect, sizeof(effect)) == 0);

    // TX81Z System Setup (SYS) uses the LM..8976S0 identifier and 27
    // parameter bytes. Controller routing and aftertouch are system settings,
    // not hardware INI settings.
    CTX81ZSysEx::TSystemSetup system = {};
    system.MasterTune = 64;
    system.BasicReceiveChannel = 16; // Omni.
    system.TransmitChannel = 0;
    system.ProgramChangeSwitch = 2;
    system.ControllerChangeSwitch = 17; // G16.
    system.PitchBendSwitch = 1; // Normal.
    system.NoteSwitch = 2; // Even notes only.
    system.SysExEnable = 1;
    system.MemoryProtect = 0;
    system.Combine = 1;
    system.AftertouchEnable = 1; // A.Touch->BC.
    memset(system.DeviceID, 'A', sizeof(system.DeviceID));
    uint8_t builtSystem[45];
    assert(CTX81ZSysEx::BuildSystemSetup(&system, 3, builtSystem,
        sizeof(builtSystem), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtSystem));
    assert(builtSystem[2] == 3 && builtSystem[3] == 0x7e);
    assert(builtSystem[4] == 0 && builtSystem[5] == 0x25);
    assert(memcmp(&builtSystem[6], "LM..8976S0", 10) == 0);
    CTX81ZSysEx::TSystemSetup parsedSystem = {};
    assert(CTX81ZSysEx::ParseSystemSetup(builtSystem, builtLength,
        &parsedSystem) == CTX81ZSysEx::ResultOK);
    assert(memcmp(&system, &parsedSystem, sizeof(system)) == 0);

    CTX81ZSysEx::TSystemSetup invalidSystem = system;
    invalidSystem.ControllerChangeSwitch = 18;
    assert(CTX81ZSysEx::BuildSystemSetup(&invalidSystem, 0, builtSystem,
        sizeof(builtSystem), &builtLength) == CTX81ZSysEx::ResultDataByte);
    invalidSystem = system;
    invalidSystem.NoteSwitch = 3;
    assert(CTX81ZSysEx::BuildSystemSetup(&invalidSystem, 0, builtSystem,
        sizeof(builtSystem), &builtLength) == CTX81ZSysEx::ResultDataByte);
    std::vector<uint8_t> invalidSystemMessage(builtSystem, builtSystem + sizeof(builtSystem));
    invalidSystemMessage[20] = 18; // SYS data byte 4: Cont. Change switch.
    invalidSystemMessage[43] = CTX81ZSysEx::CalculateChecksum(&invalidSystemMessage[6], 37);
    assert(CTX81ZSysEx::ParseSystemSetup(invalidSystemMessage.data(),
        invalidSystemMessage.size(), &parsedSystem) == CTX81ZSysEx::ResultDataByte);
    assert(CTX81ZSysEx::ParseSystemSetup(builtSystem, sizeof(builtSystem) - 1,
        &parsedSystem) == CTX81ZSysEx::ResultLength);

    // TX81Z S1 Program Change Table stores 128 8-bit targets in pairs:
    // one high-bit flag followed by the low seven bits.
    uint8_t programTable[CTX81ZSysEx::ProgramChangeTableSize];
    for (unsigned i = 0; i < CTX81ZSysEx::ProgramChangeTableSize; ++i)
        programTable[i] = static_cast<uint8_t>((i * 37u + 129u) & 0xff);
    programTable[0] = 0;
    programTable[1] = 127;
    programTable[2] = 128;
    programTable[3] = 159;
    programTable[4] = 160;
    programTable[5] = 183;
    uint8_t builtProgramTable[274];
    assert(CTX81ZSysEx::BuildProgramChangeTable(programTable, 5,
        builtProgramTable, sizeof(builtProgramTable), &builtLength) == CTX81ZSysEx::ResultOK);
    assert(builtLength == sizeof(builtProgramTable));
    assert(builtProgramTable[2] == 5 && builtProgramTable[3] == 0x7e);
    assert(builtProgramTable[4] == 0x02 && builtProgramTable[5] == 0x0a);
    assert(memcmp(&builtProgramTable[6], "LM  8976S1", 10) == 0);
    uint8_t parsedProgramTable[CTX81ZSysEx::ProgramChangeTableSize] = {};
    assert(CTX81ZSysEx::ParseProgramChangeTable(builtProgramTable,
        builtLength, parsedProgramTable) == CTX81ZSysEx::ResultOK);
    assert(memcmp(programTable, parsedProgramTable, sizeof(programTable)) == 0);
    std::vector<uint8_t> invalidProgramTable(builtProgramTable,
        builtProgramTable + sizeof(builtProgramTable));
    invalidProgramTable[16] = 2; // High-bit marker must be exactly 0 or 1.
    invalidProgramTable[272] = CTX81ZSysEx::CalculateChecksum(
        &invalidProgramTable[6], 266);
    assert(CTX81ZSysEx::ParseProgramChangeTable(invalidProgramTable.data(),
        invalidProgramTable.size(), parsedProgramTable) == CTX81ZSysEx::ResultDataByte);
    invalidProgramTable.assign(builtProgramTable,
        builtProgramTable + sizeof(builtProgramTable));
    invalidProgramTable[272] ^= 1;
    assert(CTX81ZSysEx::ParseProgramChangeTable(invalidProgramTable.data(),
        invalidProgramTable.size(), parsedProgramTable) == CTX81ZSysEx::ResultChecksum);
    assert(CTX81ZSysEx::ParseProgramChangeTable(builtProgramTable,
        sizeof(builtProgramTable) - 1, parsedProgramTable) == CTX81ZSysEx::ResultLength);

    // Runtime copies start as identity maps and commit valid S1 dumps atomically.
    CTX81ZSysEx::TProgramChangeTable runtimeTable;
    uint8_t runtimeTarget = 0xff;
    for (unsigned i = 0; i < CTX81ZSysEx::ProgramChangeTableSize; ++i)
    {
        assert(runtimeTable.Get(i, &runtimeTarget));
        assert(runtimeTarget == i);
    }
    assert(!runtimeTable.Get(128, &runtimeTarget));
    assert(!runtimeTable.Get(0, 0));
    assert(runtimeTable.Load(builtProgramTable, builtLength));
    for (unsigned i = 0; i < CTX81ZSysEx::ProgramChangeTableSize; ++i)
    {
        assert(runtimeTable.Get(i, &runtimeTarget));
        assert(runtimeTarget == programTable[i]);
    }
    assert(!runtimeTable.Load(invalidProgramTable.data(), invalidProgramTable.size()));
    for (unsigned i = 0; i < CTX81ZSysEx::ProgramChangeTableSize; ++i)
    {
        assert(runtimeTable.Get(i, &runtimeTarget));
        assert(runtimeTarget == programTable[i]); // Invalid load left prior table intact.
    }
    runtimeTable.Reset();
    assert(runtimeTable.Get(127, &runtimeTarget) && runtimeTarget == 127);

    // Basic Receive Channel accepts only its selected channel, or all channels in Omni.
    for (unsigned basic = 0; basic <= 16; ++basic)
    {
        for (unsigned channel = 0; channel < 16; ++channel)
        {
            assert(CTX81ZSysEx::MatchesBasicReceiveChannel(
                static_cast<uint8_t>(basic), static_cast<uint8_t>(channel))
                == (basic == 16 || basic == channel));
        }
    }
    assert(!CTX81ZSysEx::MatchesBasicReceiveChannel(17, 0));
    assert(!CTX81ZSysEx::MatchesBasicReceiveChannel(0, 16));

    // TX81Z System Parameter Change is a short, checksum-free message:
    // F0 43 1n 20 7B k d F7. Parameter 123 selects SYS and k is SYS byte 0..26.
    uint8_t parameterChangeMessage[8];
    size_t parameterChangeLength = 0;
    for (unsigned channel = 0; channel < 16; ++channel)
    {
        for (unsigned parameter = 0; parameter < CTX81ZSysEx::SystemSetupSize; ++parameter)
        {
            const uint8_t value = static_cast<uint8_t>((parameter * 3u) & 0x7f);
            assert(CTX81ZSysEx::BuildSystemParameterChange(
                static_cast<uint8_t>(channel), static_cast<uint8_t>(parameter), value,
                parameterChangeMessage, sizeof(parameterChangeMessage),
                &parameterChangeLength) == CTX81ZSysEx::ResultOK);
            assert(parameterChangeLength == sizeof(parameterChangeMessage));
            assert(parameterChangeMessage[0] == 0xf0 && parameterChangeMessage[1] == 0x43);
            assert(parameterChangeMessage[2] == static_cast<uint8_t>(0x10 | channel));
            assert(parameterChangeMessage[3] == 0x20 && parameterChangeMessage[4] == 0x7b);
            assert(parameterChangeMessage[5] == parameter && parameterChangeMessage[6] == value);
            assert(parameterChangeMessage[7] == 0xf7);
            CTX81ZSysEx::TSystemParameterChange parsedChange = {};
            assert(CTX81ZSysEx::ParseSystemParameterChange(
                parameterChangeMessage, parameterChangeLength, &parsedChange)
                == CTX81ZSysEx::ResultOK);
            assert(parsedChange.Channel == channel);
            assert(parsedChange.Parameter == parameter);
            assert(parsedChange.Data == value);
        }
    }
    assert(CTX81ZSysEx::BuildSystemParameterChange(0, 0, 0,
        parameterChangeMessage, sizeof(parameterChangeMessage) - 1,
        &parameterChangeLength) == CTX81ZSysEx::ResultCapacity);
    assert(CTX81ZSysEx::BuildSystemParameterChange(0, 27, 0,
        parameterChangeMessage, sizeof(parameterChangeMessage),
        &parameterChangeLength) == CTX81ZSysEx::ResultDataByte);
    assert(CTX81ZSysEx::BuildSystemParameterChange(0, 0, 0x80,
        parameterChangeMessage, sizeof(parameterChangeMessage),
        &parameterChangeLength) == CTX81ZSysEx::ResultDataByte);
    CTX81ZSysEx::TSystemParameterChange parsedChange = {};
    assert(CTX81ZSysEx::ParseSystemParameterChange(
        parameterChangeMessage, 7, &parsedChange) == CTX81ZSysEx::ResultLength);
    uint8_t malformedParameterChange[8] = {0xf0, 0x43, 0x10, 0x21, 0x7b, 0, 0, 0xf7};
    assert(CTX81ZSysEx::ParseSystemParameterChange(
        malformedParameterChange, sizeof(malformedParameterChange), &parsedChange)
        == CTX81ZSysEx::ResultHeader);
    malformedParameterChange[3] = 0x20;
    malformedParameterChange[5] = 27;
    assert(CTX81ZSysEx::ParseSystemParameterChange(
        malformedParameterChange, sizeof(malformedParameterChange), &parsedChange)
        == CTX81ZSysEx::ResultDataByte);
    malformedParameterChange[5] = 0;
    malformedParameterChange[6] = 0x80;
    assert(CTX81ZSysEx::ParseSystemParameterChange(
        malformedParameterChange, sizeof(malformedParameterChange), &parsedChange)
        == CTX81ZSysEx::ResultDataByte);

    return 0;
}

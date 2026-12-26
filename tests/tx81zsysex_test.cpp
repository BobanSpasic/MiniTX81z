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
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit2(additionalEdit2.data(), additionalEdit2.size(), aced2) == CTX81ZSysEx::ResultOK);
    uint8_t aced3[CTX81ZSysEx::AdditionalVoiceEdit3Size];
    std::vector<uint8_t> additionalEdit3 = MakeMessage(0x7e, 30, "LM  8073AE");
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit3(additionalEdit3.data(), additionalEdit3.size(), aced3) == CTX81ZSysEx::ResultOK);

    uint8_t aced[CTX81ZSysEx::AdditionalVoiceEditSize];
    std::vector<uint8_t> additionalEdit = MakeMessage(0x7e, 33, "LM  8976AE");
    assert(CTX81ZSysEx::ParseAdditionalVoiceEdit(additionalEdit.data(), additionalEdit.size(), aced) == CTX81ZSysEx::ResultOK);

    std::vector<uint8_t> bad = vmem;
    bad[6 + 15] |= 0x80;
    assert(CTX81ZSysEx::ParseVoiceBank(bad.data(), bad.size(), &voices) == CTX81ZSysEx::ResultDataByte);
    bad = vmem; bad[6 + 4096] ^= 1;
    assert(CTX81ZSysEx::ParseVoiceBank(bad.data(), bad.size(), &voices) == CTX81ZSysEx::ResultChecksum);
    bad = vmem; bad.back() = 0;
    assert(CTX81ZSysEx::ParseVoiceBank(bad.data(), bad.size(), &voices) == CTX81ZSysEx::ResultEndOfExclusive);
    assert(CTX81ZSysEx::ParseVoiceBank(vmem.data(), vmem.size() - 1, &voices) == CTX81ZSysEx::ResultLength);
    return 0;
}

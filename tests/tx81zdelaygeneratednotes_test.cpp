#include <assert.h>
#include "tx81zdelaygeneratednotes.h"

static CTX81ZDelayGeneratedNotes::TIdentity Make(
    uint8_t record, uint32_t recordGeneration, uint8_t instrument,
    uint8_t selector, uint8_t note, uint32_t voiceGeneration)
{
    CTX81ZDelayGeneratedNotes::TIdentity id = {};
    id.RecordIndex = record;
    id.RecordGeneration = recordGeneration;
    id.PerformanceInstrument = instrument;
    id.M0058Selector = selector;
    id.EchoIndex = selector == 0x0Cu ? 1u
        : selector == 0x14u ? 2u
        : selector == 0x24u ? 3u : 4u;
    id.Note = note;
    id.VoiceGeneration = voiceGeneration;
    return id;
}

static void TestThreeIndependentIdentities()
{
    CTX81ZDelayGeneratedNotes notes;
    const auto a = Make(0, 1, 2, 0x0C, 60, 100);
    const auto b = Make(0, 1, 3, 0x0C, 60, 101);
    const auto c = Make(0, 1, 2, 0x14, 60, 102);
    assert(notes.Start(a));
    assert(notes.Start(b));
    assert(notes.Start(c));
    assert(notes.ActiveCount() == 3);
    assert(notes.Stop(b));
    assert(notes.IsActive(a) && notes.IsActive(c));
    assert(!notes.IsActive(b));
}

static void TestRecordReuseAndStaleStop()
{
    CTX81ZDelayGeneratedNotes notes;
    const auto oldVoice = Make(1, 7, 4, 0x24, 64, 200);
    const auto newVoice = Make(1, 8, 4, 0x24, 64, 201);
    assert(notes.Start(oldVoice));
    assert(notes.StopRecord(1, 7) == 1);
    assert(!notes.IsActive(oldVoice));
    assert(notes.Start(newVoice));
    assert(!notes.Stop(oldVoice)); // stale stop cannot touch new incarnation
    assert(notes.IsActive(newVoice));
    assert(notes.StopRecord(1, 7) == 0);
    assert(notes.IsActive(newVoice));
    assert(notes.StopRecord(1, 8) == 1);
    assert(notes.ActiveCount() == 0);
}

static void TestExactVoiceGenerationAndSelectors()
{
    CTX81ZDelayGeneratedNotes notes;
    const auto first = Make(2, 3, 0, 0x44, 67, 300);
    auto second = first;
    second.VoiceGeneration = 301;
    assert(notes.Start(first));
    assert(notes.Start(second));
    assert(!notes.Stop(Make(2, 3, 0, 0x44, 67, 302)));
    assert(notes.Stop(first));
    assert(notes.IsActive(second));

    const uint8_t valid[] = {0x0C, 0x14, 0x24, 0x44};
    for (unsigned i = 0; i < sizeof(valid); ++i)
        assert(CTX81ZDelayGeneratedNotes::IsValidSelector(valid[i]));
    assert(!CTX81ZDelayGeneratedNotes::IsValidSelector(0x04));
    assert(!CTX81ZDelayGeneratedNotes::IsValidSelector(0x34));
    assert(CTX81ZDelayGeneratedNotes::SelectorForEchoIndex(1) == 0x0C);
    assert(CTX81ZDelayGeneratedNotes::SelectorForEchoIndex(2) == 0x14);
    assert(CTX81ZDelayGeneratedNotes::SelectorForEchoIndex(3) == 0x24);
    assert(CTX81ZDelayGeneratedNotes::SelectorForEchoIndex(4) == 0x44);
    assert(CTX81ZDelayGeneratedNotes::SelectorForEchoIndex(127) == 0x44);
}


static void TestEchoStopUsesRecordSelectorAndOccurrence()
{
    CTX81ZDelayGeneratedNotes notes;
    const auto first = Make(0, 44, 2, 0x0C, 60, 400);
    const auto second = Make(0, 44, 2, 0x0C, 60, 401);
    auto secondEcho = second;
    secondEcho.EchoIndex = static_cast<uint8_t>(first.EchoIndex + 1u);
    secondEcho.M0058Selector = 0x14;
    assert(notes.Start(first));
    assert(notes.Start(secondEcho));
    CTX81ZDelayGeneratedNotes::TIdentity stopped = {};
    assert(!notes.FindEchoToStop(0, 44, 2, 0x0C, first.EchoIndex, 61, &stopped));
    assert(notes.FindEchoToStop(0, 44, 2, 0x0C, first.EchoIndex, 60, &stopped));
    assert(stopped.VoiceGeneration == first.VoiceGeneration);
    assert(notes.IsActive(first)); // lookup does not release the voice
    assert(notes.CompleteStop(stopped));
    assert(!notes.IsActive(first));
    assert(notes.IsActive(secondEcho));
    assert(!notes.FindEchoToStop(0, 43, 2, 0x14, secondEcho.EchoIndex, 60, &stopped));
    assert(!notes.FindEchoToStop(0, 44, 2, 0x0C, secondEcho.EchoIndex, 60, &stopped));
    assert(notes.FindEchoToStop(0, 44, 2, 0x14, secondEcho.EchoIndex, 60, &stopped));
    assert(stopped.VoiceGeneration == secondEcho.VoiceGeneration);
    assert(notes.IsActive(secondEcho));
    assert(notes.CompleteStop(stopped));
    assert(notes.ActiveCount() == 0);
}


static void TestRecordEvictionReturnsExactVoicesAtomically()
{
    CTX81ZDelayGeneratedNotes notes;
    const auto a = Make(3, 50, 1, 0x0C, 60, 500);
    const auto b = Make(3, 50, 1, 0x14, 62, 501);
    const auto other = Make(3, 51, 1, 0x0C, 60, 502);
    assert(notes.Start(a));
    assert(notes.Start(b));
    assert(notes.Start(other));
    CTX81ZDelayGeneratedNotes::TIdentity output[2] = {};
    assert(notes.StopRecordOwned(3, 50, output, 1) == 0);
    assert(notes.IsActive(a) && notes.IsActive(b));
    assert(notes.StopRecordOwned(3, 50, output, 2) == 2);
    assert(output[0].VoiceGeneration == a.VoiceGeneration);
    assert(output[1].VoiceGeneration == b.VoiceGeneration);
    assert(!notes.IsActive(a) && !notes.IsActive(b));
    assert(notes.IsActive(other));
}


static void TestRecordEvictionPrepareCommitLifecycle()
{
    CTX81ZDelayGeneratedNotes notes;
    const auto a = Make(2, 77, 1, 0x0C, 60, 700);
    const auto b = Make(2, 77, 1, 0x14, 62, 701);
    const auto unrelated = Make(2, 78, 1, 0x0C, 60, 702);
    assert(notes.Start(a));
    assert(notes.Start(b));
    assert(notes.Start(unrelated));

    CTX81ZDelayGeneratedNotes::TIdentity tokens[2] = {};
    assert(notes.FindRecordVoices(2, 77, tokens, 1) == 0);
    assert(notes.IsActive(a) && notes.IsActive(b));
    assert(notes.FindRecordVoices(2, 77, tokens, 2) == 2);
    assert(notes.IsActive(a) && notes.IsActive(b));

    // A stale/partial token list cannot partially commit an eviction.
    auto stale = tokens[1];
    ++stale.VoiceGeneration;
    CTX81ZDelayGeneratedNotes::TIdentity bad[2] = {tokens[0], stale};
    assert(!notes.CompleteRecordStop(bad, 2));
    assert(notes.IsActive(a) && notes.IsActive(b));

    assert(notes.CompleteRecordStop(tokens, 2));
    assert(!notes.IsActive(a) && !notes.IsActive(b));
    assert(notes.IsActive(unrelated));
    assert(!notes.CompleteRecordStop(tokens, 2));
}

static void TestValidationCapacityAndReset()
{
    CTX81ZDelayGeneratedNotes notes;
    auto invalid = Make(0, 1, 8, 0x0C, 60, 1);
    assert(!notes.Start(invalid));
    invalid = Make(0, 0, 0, 0x0C, 60, 1);
    assert(!notes.Start(invalid));
    invalid = Make(0, 1, 0, 0x08, 60, 1);
    assert(!notes.Start(invalid));

    for (unsigned i = 0; i < CTX81ZDelayGeneratedNotes::VoiceCapacity; ++i)
    {
        const auto id = Make(static_cast<uint8_t>(i % 4),
            static_cast<uint32_t>(1 + i / 4), 0, 0x0C,
            static_cast<uint8_t>(i), static_cast<uint32_t>(1 + i));
        assert(notes.Start(id));
    }
    assert(notes.ActiveCount() == CTX81ZDelayGeneratedNotes::VoiceCapacity);
    const auto extra = Make(0, 99, 0, 0x0C, 90, 999);
    assert(!notes.Start(extra));
    notes.Reset();
    assert(notes.ActiveCount() == 0);
}

int main()
{
    TestThreeIndependentIdentities();
    TestRecordReuseAndStaleStop();
    TestExactVoiceGenerationAndSelectors();
    TestEchoStopUsesRecordSelectorAndOccurrence();
    TestRecordEvictionReturnsExactVoicesAtomically();
    TestRecordEvictionPrepareCommitLifecycle();
    TestValidationCapacityAndReset();
    return 0;
}

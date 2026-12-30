#include "../src/tx81zperformanceeffects.h"
#include <assert.h>

// Literal control-flow model of the HI-bank F_EB28 8-bit note arithmetic.
// Kept in the test only as an independent reference for the production helper.
static uint8_t FirmwareDelayPitchReference(uint8_t note, unsigned pitch,
                                           unsigned echoCount)
{
    for (unsigned echo = 0; echo < echoCount; ++echo)
    {
        uint8_t value = static_cast<uint8_t>(
            static_cast<int>(pitch) + note - 0x18);
        if ((value & 0x80u) != 0)
        {
            if (value < 0xC0u)
            {
                do { value = static_cast<uint8_t>(value - 0x0Cu); }
                while ((value & 0x80u) != 0);
            }
            else
            {
                do { value = static_cast<uint8_t>(value + 0x0Cu); }
                while ((value & 0x80u) != 0);
            }
        }
        note = value;
    }
    return note;
}

int main()
{
    // DX11 F_EB28 applies the pitch interval once per echo and folds
    // values crossing either MIDI boundary by octaves.
    uint8_t foldedNote = 0;
    assert(CTX81ZDelayPitch::Calculate(60, 0, 1, &foldedNote) && foldedNote == 36);
    assert(CTX81ZDelayPitch::Calculate(60, 0, 2, &foldedNote) && foldedNote == 12);
    assert(CTX81ZDelayPitch::Calculate(60, 0, 3, &foldedNote) && foldedNote == 0);
    assert(CTX81ZDelayPitch::Calculate(0, 0, 1, &foldedNote) && foldedNote == 0);
    assert(CTX81ZDelayPitch::Calculate(10, 0, 1, &foldedNote) && foldedNote == 10);
    assert(CTX81ZDelayPitch::Calculate(120, 48, 1, &foldedNote) && foldedNote == 120);
    assert(CTX81ZDelayPitch::Calculate(127, 48, 1, &foldedNote) && foldedNote == 127);
    assert(CTX81ZDelayPitch::Calculate(60, 48, 2, &foldedNote) && foldedNote == 108);
    assert(!CTX81ZDelayPitch::Calculate(60, 49, 1, &foldedNote));
    assert(!CTX81ZDelayPitch::Calculate(60, 24, 0, &foldedNote));
    assert(!CTX81ZDelayPitch::Calculate(60, 24, 1, 0));

    // Exhaustively compare the production helper with the firmware branch
    // sequence for every MIDI note, pitch setting and first eight echoes.
    for (unsigned source = 0; source < 128; ++source)
        for (unsigned pitch = 0; pitch <= 48; ++pitch)
            for (unsigned count = 1; count <= 8; ++count)
            {
                assert(CTX81ZDelayPitch::Calculate(
                    static_cast<uint8_t>(source), pitch, count, &foldedNote));
                assert(foldedNote == FirmwareDelayPitchReference(
                    static_cast<uint8_t>(source), pitch, count));
            }

    // Firmware D_VELOCITY_MAP is indexed directly by source MIDI note.
    uint8_t keyMapValue = 0;
    assert(CTX81ZDelayFeedback::GetKeyMapValue(0, &keyMapValue) && keyMapValue == 0xFE);
    assert(CTX81ZDelayFeedback::GetKeyMapValue(127, &keyMapValue) && keyMapValue == 0x00);
    assert(!CTX81ZDelayFeedback::GetKeyMapValue(128, &keyMapValue));
    assert(!CTX81ZDelayFeedback::GetKeyMapValue(60, 0));
    uint8_t noteInitialLevel = 0;
    assert(CTX81ZDelayFeedback::InitializeForNote(99, 127, &noteInitialLevel)
        && noteInitialLevel == 1);
    assert(!CTX81ZDelayFeedback::InitializeForNote(99, 0, &noteInitialLevel));
    uint8_t pan = 0;
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceVelocity, 0,
        99, 0, 0, 64, &pan) && pan == 0);
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceVelocity, 0,
        99, 0, 127, 64, &pan) && pan == 127);
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceNote, 1,
        99, 0, 100, 64, &pan) && pan == 127);
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceLFO, 0,
        0, 60, 100, 0, &pan) && pan == 64);
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceLFO, 0,
        99, 60, 100, 64, &pan) && pan == 64);
    assert(!CTX81ZPanEffect::Calculate(3, 0, 99, 60, 100, 64, &pan));
    assert(!CTX81ZPanEffect::Calculate(0, 2, 99, 60, 100, 64, &pan));
    assert(!CTX81ZPanEffect::Calculate(0, 0, 100, 60, 100, 64, &pan));
    assert(!CTX81ZPanEffect::Calculate(0, 0, 99, 60, 100, 64, 0));

    // The provisional tuning scale can reduce Pan travel without changing
    // the Yamaha Pan Range parameter or the centre position.
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceVelocity, 0,
        99, 60, 0, 64, &pan, 50) && pan == 33);
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceVelocity, 0,
        99, 60, 127, 64, &pan, 50) && pan == 95);
    assert(CTX81ZPanEffect::Calculate(CTX81ZPanEffect::SourceVelocity, 0,
        99, 60, 0, 64, &pan, 200) && pan == 0);
    assert(!CTX81ZPanEffect::Calculate(0, 0, 99, 60, 100, 64, &pan, 201));

    uint8_t gain = 0;
    assert(CTX81ZPanEffect::GetPartGain(1, 0, &gain) && gain == 127);
    assert(CTX81ZPanEffect::GetPartGain(1, 64, &gain) && gain == 127);
    assert(CTX81ZPanEffect::GetPartGain(1, 127, &gain) && gain == 0);
    assert(CTX81ZPanEffect::GetPartGain(2, 0, &gain) && gain == 0);
    assert(CTX81ZPanEffect::GetPartGain(2, 64, &gain) && gain == 127);
    assert(CTX81ZPanEffect::GetPartGain(2, 127, &gain) && gain == 127);
    assert(CTX81ZPanEffect::GetPartGain(3, 0, &gain) && gain == 127);
    assert(CTX81ZPanEffect::GetPartGain(0, 127, &gain) && gain == 127);
    assert(!CTX81ZPanEffect::GetPartGain(4, 64, &gain));
    assert(!CTX81ZPanEffect::GetPartGain(1, 64, 0));

    // Event sequence age comparison must remain valid when its uint32_t
    // counter wraps, including adjacent values on either side of zero.
    assert(CTX81ZDelayScheduler::IsOlderAge(0xFFFFFFFFu, 0u));
    assert(!CTX81ZDelayScheduler::IsOlderAge(0u, 0xFFFFFFFFu));
    assert(CTX81ZDelayScheduler::IsOlderAge(0xFFFFFFF0u, 0x00000005u));
    assert(!CTX81ZDelayScheduler::IsOlderAge(0x00000005u, 0xFFFFFFF0u));

    // F_EA0E computes the initial accumulator from EF1L and the
    // source-note D_VELOCITY_MAP entry, rejecting values >= 0x78.
    uint8_t initialDelayLevel = 0;
    assert(CTX81ZDelayFeedback::InitializeLevel(50, 0, &initialDelayLevel)
        && initialDelayLevel == 63);
    assert(CTX81ZDelayFeedback::InitializeLevel(75, 64, &initialDelayLevel)
        && initialDelayLevel == 95);
    assert(CTX81ZDelayFeedback::InitializeLevel(99, 0, &initialDelayLevel)
        && initialDelayLevel == 1);
    assert(!CTX81ZDelayFeedback::InitializeLevel(0, 0, &initialDelayLevel));
    assert(!CTX81ZDelayFeedback::InitializeLevel(50, 64, &initialDelayLevel));
    assert(!CTX81ZDelayFeedback::InitializeLevel(50, 255, &initialDelayLevel));
    assert(!CTX81ZDelayFeedback::InitializeLevel(100, 0, &initialDelayLevel));
    assert(!CTX81ZDelayFeedback::InitializeLevel(50, 0, 0));

    // Firmware F_EB28 adds a feedback-dependent level step after each echo.
    // The next echo is allowed only when the 8-bit addition does not carry
    // and remains below the firmware's 0x78 terminal level.
    uint8_t feedbackLevel = 0;
    assert(CTX81ZDelayFeedback::Advance(0, 1, &feedbackLevel)
        && feedbackLevel == 0x76);
    assert(!CTX81ZDelayFeedback::Advance(feedbackLevel, 1, &feedbackLevel));
    assert(CTX81ZDelayFeedback::Advance(0, 7, &feedbackLevel)
        && feedbackLevel == 0x0E);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x1C);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x2A);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x38);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x46);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x54);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x62);
    assert(CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel)
        && feedbackLevel == 0x70);
    assert(!CTX81ZDelayFeedback::Advance(feedbackLevel, 7, &feedbackLevel));
    assert(!CTX81ZDelayFeedback::Advance(1, 0, &feedbackLevel));
    assert(!CTX81ZDelayFeedback::Advance(0, 8, &feedbackLevel));
    assert(!CTX81ZDelayFeedback::Advance(0, 7, 0));

    // F_A155 operator-level arithmetic: multiply-high, saturating adds,
    // the M78A3 sentinel rule, then the firmware's final divide-by-two.
    for (unsigned accumulator = 0; accumulator < 256; ++accumulator)
        for (unsigned coefficient = 0; coefficient < 256; ++coefficient)
            for (unsigned baseIndex = 0; baseIndex < 5; ++baseIndex)
                for (unsigned noteIndex = 0; noteIndex < 5; ++noteIndex)
                    for (unsigned dynamicIndex = 0; dynamicIndex < 5; ++dynamicIndex)
                    {
                        static const uint8_t values[5] = { 0, 1, 127, 254, 255 };
                        const unsigned base = values[baseIndex];
                        const unsigned note = values[noteIndex];
                        const unsigned dynamic = values[dynamicIndex];
                        unsigned expected =
                            (accumulator * coefficient) >> 8;
                        expected += base;
                        if (expected > 255) expected = 255;
                        expected += note;
                        if (expected > 255) expected = 255;
                        const unsigned stored = expected;
                        if (stored != 255)
                        {
                            expected += dynamic;
                            if (expected > 255) expected = 255;
                        }
                        expected >>= 1;
                        assert(CTX81ZDelayOperatorLevel::Calculate(
                            static_cast<uint8_t>(accumulator),
                            static_cast<uint8_t>(coefficient),
                            static_cast<uint8_t>(base),
                            static_cast<uint8_t>(note),
                            static_cast<uint8_t>(dynamic))
                            == expected);
                    }

    // Four native firmware records advance independent echo and stop
    // countdowns. The internal accumulator is not treated as MIDI velocity.
    CTX81ZDelayRecordBank records;
    CTX81ZDelayRecordBank::TEvent recordEvents[
        CTX81ZDelayRecordBank::MaxEventsPerTick];
    assert(records.GetActiveCount() == 0);
    assert(!records.Allocate(128, 99, 0, 24, 7));
    assert(!records.Allocate(127, 99, 0, 24, 8));
    assert(records.Allocate(127, 99, 0, 24, 7));
    assert(records.GetActiveCount() == 1);
    assert(records.Tick(recordEvents, 1) == 0); // undersized buffer is inert
    assert(records.Tick(recordEvents,
        CTX81ZDelayRecordBank::MaxEventsPerTick) == 1);
    assert(recordEvents[0].Type == CTX81ZDelayRecordBank::EchoStart);
    assert(recordEvents[0].SourceNote == 127 && recordEvents[0].Note == 127);
    assert(recordEvents[0].Level == 1 && recordEvents[0].EchoIndex == 1);
    assert(recordEvents[0].InstrumentCode == 0x0C);

    // Feedback 7 produces the firmware's additive recurrence and terminates
    // at the >= 0x78 threshold after nine generated notes for this test level.
    unsigned generatedEchoes = 1;
    while (records.Tick(recordEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick) != 0)
    {
        assert(recordEvents[0].Type == CTX81ZDelayRecordBank::EchoStart);
        ++generatedEchoes;
    }
    assert(generatedEchoes == 9);
    assert(records.GetActiveCount() == 1); // waits for delayed NOTE_STOPs
    assert(records.NoteOff(127));
    assert(!records.NoteOff(127));
    unsigned stoppedEchoes = 0;
    while (records.GetActiveCount() != 0)
    {
        const unsigned emitted = records.Tick(recordEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick);
        assert(emitted == 1);
        assert(recordEvents[0].Type == CTX81ZDelayRecordBank::EchoStop);
        assert(recordEvents[0].EchoIndex == stoppedEchoes + 1);
        ++stoppedEchoes;
    }
    assert(stoppedEchoes == generatedEchoes);

    // The firmware has four records, not an unbounded or 32-entry record bank.
    records.Reset();
    for (unsigned i = 0; i < CTX81ZDelayRecordBank::Capacity; ++i)
        assert(records.Allocate(static_cast<uint8_t>(120 + i), 99, 1, 24, 0));
    assert(records.GetActiveCount() == 4);
    bool stopInstrumentVoices = false;
    assert(records.Allocate(100, 99, 1, 24, 0, &stopInstrumentVoices));
    assert(stopInstrumentVoices); // F_EA0E clears M7751 and calls F_E821
    assert(records.GetActiveCount() == 4);
    assert(!records.NoteOff(120)); // record zero was replaced
    assert(records.NoteOff(100));
    assert(records.NoteOff(121));
    assert(records.NoteOff(122));
    assert(records.NoteOff(123));
    records.Reset();
    assert(records.GetActiveCount() == 0);

    CTX81ZDelayScheduler delay;
    assert(delay.GetPendingCount() == 0);
    assert(delay.Schedule(60, 100, 0, 24, 1000, 1));
    assert(delay.Schedule(61, 90, 127, 48, 1000, 2));
    assert(delay.GetPendingCount() == 2);
    CTX81ZDelayScheduler::TEvent event;
    assert(!delay.PopDue(1009, &event));
    assert(delay.PopDue(1010, &event));
    assert(event.Note == 60 && event.PitchSemitones == 0 && event.Group == 1);
    assert(!delay.PopDue(1010, &event));
    assert(delay.PopDue(2280, &event));
    assert(event.Note == 61 && event.PitchSemitones == 24 && event.Group == 2);

    // A 33rd queued delayed note replaces the oldest in the 32-event queue.
    delay.Reset();
    for (unsigned i = 0; i <= CTX81ZDelayScheduler::Capacity; ++i)
        assert(delay.Schedule(static_cast<uint8_t>(60 + i), 100, 10, 24, 0, i));
    assert(delay.GetPendingCount() == CTX81ZDelayScheduler::Capacity);
    assert(delay.PopDue(110, &event));
    assert(event.Note == 61);
    assert(!delay.Schedule(128, 100, 10, 24, 0, 0));
    assert(!delay.Schedule(60, 100, 128, 24, 0, 0));
    assert(!delay.Schedule(60, 100, 10, 49, 0, 0));
    assert(!delay.PopDue(0, 0));
    // The monotonic millisecond clock wraps at uint32_t. Deadlines remain
    // ordered correctly across the wrap because comparisons use signed
    // modular differences (the maximum delay is only 1.28 seconds).
    delay.Reset();
    assert(delay.Schedule(67, 80, 0, 24, 0xFFFFFFFAu, 99));
    assert(!delay.PopDue(0xFFFFFFFFu, &event));
    assert(!delay.PopDue(3u, &event));
    assert(delay.PopDue(4u, &event));
    assert(event.Note == 67 && event.Group == 99);
    // Tuning can change the firmware countdown tick for measured timing.
    delay.Reset();
    assert(delay.Schedule(60, 90, 2, 24, 1000, 100, 7));
    assert(!delay.PopDue(1020, &event));
    assert(delay.PopDue(1021, &event));
    assert(!delay.Schedule(60, 90, 2, 24, 1000, 100, 0));
    assert(!delay.Schedule(60, 90, 2, 24, 1000, 100, 101));
    assert(delay.Schedule(60, 90, 2, 48, 1000, 101, 10, 3));
    assert(delay.PopDue(1030, &event));
    assert(event.EchoCount == 3 && event.PitchSemitones == 24);
    assert(!delay.Schedule(60, 90, 2, 24, 1000, 100, 10, 0));
    assert(!delay.Schedule(60, 90, 2, 24, 1000, 100, 10, 256));

    delay.Reset();
    assert(delay.Schedule(64, 90, 10, 24, 0, 100));
    assert(delay.Schedule(65, 90, 10, 24, 0, 101));
    assert(delay.CancelGroup(100) == 1);
    assert(delay.GetPendingCount() == 1);
    assert(delay.PopDue(110, &event) && event.Note == 65 && event.Group == 101);
    assert(delay.CancelGroup(101) == 0);
    // If the original source voice was stolen, Note Off can still identify
    // and cancel its oldest queued event by source key.
    assert(delay.Schedule(66, 80, 10, 24, 0, 102));
    assert(delay.Schedule(66, 70, 10, 24, 0, 103));
    assert(delay.CancelOldestGroupForNote(66) == 1);
    assert(delay.GetPendingCount() == 1);
    assert(delay.PopDue(110, &event) && event.Group == 103);
    assert(delay.CancelOldestGroupForNote(66) == 0);

    return 0;
}

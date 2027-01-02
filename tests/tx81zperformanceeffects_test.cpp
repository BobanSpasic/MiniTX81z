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
    // RX_CC_BREATH and RX_AFTERTOUCH use ASLA, not a 0..255
    // linear rescale. Exhaust the complete MIDI input domain.
    for (unsigned midi = 0; midi <= 127; ++midi)
    {
        uint8_t scaled = 0xA5;
        assert(CTX81ZDelayControllerRefresh::ScaleMidiBreathValue(
            static_cast<uint8_t>(midi), &scaled));
        assert(scaled == static_cast<uint8_t>(midi * 2u));
    }
    uint8_t untouchedBreath = 0x5A;
    assert(!CTX81ZDelayControllerRefresh::ScaleMidiBreathValue(
        128, &untouchedBreath));
    assert(untouchedBreath == 0x5A);
    assert(!CTX81ZDelayControllerRefresh::ScaleMidiBreathValue(64, 0));


    // Exercise the effective INST_VOLUME last-writer lifecycle. F_C7FF
    // establishes either a zero baseline or a PCED-derived baseline; later
    // PCED setup/edit and CC7 events overwrite individual entries.
    {
        CTX81ZInstrumentVolumeState state;
        uint8_t performance[8] = {0, 1, 25, 50, 75, 99, 40, 60};
        uint8_t image[8] = {};
        assert(state.CopyTo(image, 8));
        for (unsigned i = 0; i < 8; ++i) assert(image[i] == 0);

        assert(state.ApplyF_C7FF(false, 0));
        assert(state.CopyTo(image, 8));
        for (unsigned i = 0; i < 8; ++i) assert(image[i] == 0);

        assert(state.ApplyF_C7FF(true, performance));
        for (unsigned i = 0; i < 8; ++i)
        {
            uint8_t expected = 0;
            assert(CTX81ZDelayControllerRefresh::ScalePerformanceVolume(
                performance[i], &expected));
            assert(image[i] == 0); // image is refreshed below after CopyTo
        }
        assert(state.CopyTo(image, 8));
        for (unsigned i = 0; i < 8; ++i)
        {
            uint8_t expected = 0;
            assert(CTX81ZDelayControllerRefresh::ScalePerformanceVolume(
                performance[i], &expected));
            assert(image[i] == expected);
        }

        uint8_t midiOverride = 0;
        assert(CTX81ZDelayControllerRefresh::ScaleMidiVolumeValue(64, &midiOverride));
        assert(state.ApplyMidiCC7(3, 64));
        assert(state.Get(3, &image[0]) && image[0] == midiOverride);
        assert(state.Get(2, &image[0]));
        uint8_t partTwoValue = 0;
        assert(CTX81ZDelayControllerRefresh::ScalePerformanceVolume(25, &partTwoValue));
        assert(image[0] == partTwoValue);
        uint8_t pcedValue = 0;
        assert(CTX81ZDelayControllerRefresh::ScalePerformanceVolume(20, &pcedValue));

        // A later PCED edit/setup recalculates only that entry, replacing a
        // prior CC7 override, exactly as CALC_INST_VOLUME does.
        assert(state.ApplyPerformanceVolume(3, 20));
        assert(state.Get(3, &image[0]) && image[0] == pcedValue);

        // A subsequent CC7 event wins again for its part; other entries stay.
        assert(state.ApplyMidiCC7(3, 100));
        assert(state.Get(3, &image[0]));
        assert(CTX81ZDelayControllerRefresh::ScaleMidiVolumeValue(100, &midiOverride));
        assert(image[0] == midiOverride);
        assert(state.Get(2, &image[0]) && image[0] == partTwoValue);

        // F_C7FF is a whole-array reset/recalculation, not a per-part flag.
        assert(state.ApplyF_C7FF(false, 0));
        assert(state.CopyTo(image, 8));
        for (unsigned i = 0; i < 8; ++i) assert(image[i] == 0);
        assert(!state.ApplyF_C7FF(true, 0));
        assert(!state.ApplyPerformanceVolume(8, 10));
        assert(!state.ApplyPerformanceVolume(0, 100));
        assert(!state.ApplyMidiCC7(8, 64));
        assert(!state.ApplyMidiCC7(0, 128));
        assert(!state.Get(0, 0));
        assert(!state.CopyTo(0, 8));
        assert(!state.CopyTo(image, 7));
    }

    // INST_BREATH, INST_FOOT and INST_VOLUME are contiguous eight-byte
    // arrays at 0x7D5B, 0x7D63 and 0x7D6B respectively.
    for (unsigned midi = 0; midi <= 127; ++midi)
    {
        uint8_t scaled = 0xA5;
        assert(CTX81ZDelayControllerRefresh::ScaleMidiFootValue(
            static_cast<uint8_t>(midi), &scaled));
        assert(scaled == static_cast<uint8_t>(midi * 2u));
        assert(CTX81ZDelayControllerRefresh::ScaleMidiVolumeValue(
            static_cast<uint8_t>(midi), &scaled));
        assert(scaled == static_cast<uint8_t>(254u - midi * 2u));
    }
    for (unsigned volume = 0; volume <= 99; ++volume)
    {
        uint8_t scaled = 0xA5;
        assert(CTX81ZDelayControllerRefresh::ScalePerformanceVolume(
            static_cast<uint8_t>(volume), &scaled));
        const uint8_t productHigh = static_cast<uint8_t>(
            (volume * 660u) >> 8);
        assert(scaled == static_cast<uint8_t>(~productHigh));
    }
    uint8_t untouchedVolume = 0x5A;
    assert(!CTX81ZDelayControllerRefresh::ScaleMidiVolumeValue(
        128, &untouchedVolume));
    assert(untouchedVolume == 0x5A);
    assert(!CTX81ZDelayControllerRefresh::ScalePerformanceVolume(
        100, &untouchedVolume));
    assert(untouchedVolume == 0x5A);
    assert(!CTX81ZDelayControllerRefresh::ScaleMidiFootValue(64, 0));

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
                        uint8_t actualBase = 0;
                        assert(CTX81ZDelayOperatorLevel::CalculateBase(
                            static_cast<uint8_t>(accumulator),
                            static_cast<uint8_t>(coefficient),
                            static_cast<uint8_t>(base),
                            static_cast<uint8_t>(note), &actualBase));
                        assert(actualBase == stored);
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
                        assert(!CTX81ZDelayOperatorLevel::CalculateBase(
                            0, 0, 0, 0, 0));
                    }

    // F_A68F phase 2: compare the 16-entry half update against a
    // separate literal assembly-branch model over every byte multiply pair,
    // all eight M7913 branches, all four groups and both selected halves.
    static const uint8_t a82bReference[256] = {
        0xFF,0xFF,0xE0,0xCD,0xC0,0xB5,0xAD,0xA6,0xA0,0x9A,0x95,0x91,0x8D,0x89,0x86,0x82,
        0x80,0x7D,0x7A,0x78,0x75,0x73,0x71,0x6F,0x6D,0x6B,0x69,0x67,0x66,0x64,0x62,0x61,
        0x60,0x5E,0x5D,0x5B,0x5A,0x59,0x58,0x56,0x55,0x54,0x53,0x52,0x51,0x50,0x4F,0x4E,
        0x4D,0x4C,0x4B,0x4A,0x49,0x48,0x47,0x46,0x46,0x45,0x44,0x43,0x42,0x42,0x41,0x40,
        0x40,0x3F,0x3E,0x3D,0x3D,0x3C,0x3B,0x3B,0x3A,0x39,0x39,0x38,0x38,0x37,0x36,0x36,
        0x35,0x35,0x34,0x33,0x33,0x32,0x32,0x31,0x31,0x30,0x30,0x2F,0x2F,0x2E,0x2E,0x2D,
        0x2D,0x2C,0x2C,0x2B,0x2B,0x2A,0x2A,0x2A,0x29,0x29,0x28,0x28,0x27,0x27,0x26,0x26,
        0x26,0x25,0x25,0x24,0x24,0x24,0x23,0x23,0x22,0x22,0x22,0x21,0x21,0x21,0x20,0x20,
        0x20,0x1F,0x1F,0x1E,0x1E,0x1E,0x1D,0x1D,0x1D,0x1C,0x1C,0x1C,0x1B,0x1B,0x1B,0x1A,
        0x1A,0x1A,0x19,0x19,0x19,0x18,0x18,0x18,0x18,0x17,0x17,0x17,0x16,0x16,0x16,0x15,
        0x15,0x15,0x15,0x14,0x14,0x14,0x13,0x13,0x13,0x13,0x12,0x12,0x12,0x12,0x11,0x11,
        0x11,0x11,0x10,0x10,0x10,0x10,0x0F,0x0F,0x0F,0x0F,0x0E,0x0E,0x0E,0x0E,0x0D,0x0D,
        0x0D,0x0D,0x0C,0x0C,0x0C,0x0C,0x0B,0x0B,0x0B,0x0B,0x0A,0x0A,0x0A,0x0A,0x09,0x09,
        0x09,0x09,0x08,0x08,0x08,0x08,0x08,0x07,0x07,0x07,0x07,0x06,0x06,0x06,0x06,0x06,
        0x05,0x05,0x05,0x05,0x05,0x04,0x04,0x04,0x04,0x04,0x03,0x03,0x03,0x03,0x03,0x02,
        0x02,0x02,0x02,0x02,0x02,0x01,0x01,0x01,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x00
    };

    // F_A68F phase 1: independent byte/word reference for the exact
    // M7D23, M7D2B and M7893 update sequence.
    static const uint8_t a92bReference[32] = {
        0x30,0x30,0x30,0x20,0x1C,0x1B,0x1A,0x19,
        0x18,0x17,0x16,0x15,0x14,0x13,0x12,0x11,
        0x10,0x0F,0x0E,0x0D,0x0C,0x09,0x09,0x09,
        0x09,0x08,0x08,0x08,0x08,0x06,0x04,0x02
    };
    for (unsigned depth = 0; depth < 256; ++depth)
        for (unsigned breath = 0; breath < 256; ++breath)
        {
            CTX81ZDelayControllerRefresh::EntryInput in = {};
            in.operatorDepth = static_cast<uint8_t>(depth);
            in.partBreath0 = static_cast<uint8_t>(breath);
            in.operatorValue = static_cast<uint8_t>(depth * 37u + breath);
            in.partFoot = static_cast<uint8_t>(breath * 13u + depth);
            in.partVolume = static_cast<uint8_t>(depth * 7u + breath * 3u);
            in.partSelector = static_cast<uint8_t>((depth + breath) & 0x7Fu);
            if (((depth ^ breath) & 0x10u) != 0) in.partSelector |= 0x80u;
            in.partEffect = static_cast<uint8_t>(depth * 11u + breath);
            in.feedback = static_cast<uint8_t>(depth * 5u + breath * 9u);
            in.effectFlags = static_cast<uint8_t>((depth ^ breath) & 2u);
            in.previousController = static_cast<uint16_t>(
                ((depth * 257u + breath * 19u) ^ 0xA55Au) & 0xFFFFu);
            in.previousOperatorBreath = static_cast<uint8_t>(depth ^ 0x5Au);
            in.previousOperatorLevel = static_cast<uint8_t>(breath ^ 0xA5u);
            in.outputIndex = static_cast<uint8_t>((depth + breath) & 7u);

            CTX81ZDelayControllerRefresh::EntryResult actual = {};
            assert(CTX81ZDelayControllerRefresh::CalculateEntry(in, &actual));
            assert(actual.outputIndex == in.outputIndex);
            if ((in.partSelector & 0x80u) != 0)
            {
                assert(actual.skipped && !actual.outputChanged);
                assert(actual.controller == in.previousController);
                assert(actual.operatorBreath == in.previousOperatorBreath);
                assert(actual.operatorLevel == in.previousOperatorLevel);
                continue;
            }

            const uint8_t breathProduct = static_cast<uint8_t>(
                (static_cast<unsigned>(in.operatorDepth) * in.partBreath0) >> 8);
            const uint8_t expectedM7D23 = static_cast<uint8_t>(
                in.operatorDepth - breathProduct);
            const uint8_t levelProduct = static_cast<uint8_t>(
                (static_cast<unsigned>(in.operatorValue) * in.partFoot) >> 8);
            const uint8_t subtracted = static_cast<uint8_t>(
                in.operatorValue - levelProduct);
            const unsigned breathSum = static_cast<unsigned>(subtracted)
                + in.partVolume;
            const uint8_t saturatedBeforeComplement = breathSum > 255u
                ? 255u : static_cast<uint8_t>(breathSum);
            unsigned expectedM7D2B = a82bReference[
                static_cast<uint8_t>(~saturatedBeforeComplement)];
            expectedM7D2B += a82bReference[static_cast<uint8_t>(~in.feedback)];
            if (expectedM7D2B > 255u) expectedM7D2B = 255u;
            else if ((in.effectFlags & 2u) != 0)
            {
                expectedM7D2B += a82bReference[static_cast<uint8_t>(~in.partEffect)];
                if (expectedM7D2B > 255u) expectedM7D2B = 255u;
            }
            const uint16_t expectedController = static_cast<uint16_t>(
                expectedM7D2B + a82bReference[static_cast<uint8_t>(~expectedM7D23)]);
            uint16_t delta = static_cast<uint16_t>(
                in.previousController - expectedController);
            if (in.previousController < expectedController)
                delta = static_cast<uint16_t>(~delta + 1u);
            const bool changed = delta != 0;
            const uint8_t expectedOutput = !changed ? 0
                : (delta < 32u ? a92bReference[delta] : 0);

            assert(!actual.skipped);
            assert(actual.operatorBreath == expectedM7D23);
            assert(actual.operatorLevel == expectedM7D2B);
            assert(actual.controller == expectedController);
            assert(actual.outputChanged == changed);
            if (changed) assert(actual.output == expectedOutput);
        }

    CTX81ZDelayControllerRefresh::EntryInput halfInputs[8] = {};
    CTX81ZDelayControllerRefresh::EntryResult halfResults[8] = {};
    for (unsigned i = 0; i < 8; ++i)
    {
        halfInputs[i].operatorDepth = static_cast<uint8_t>(i * 29u);
        halfInputs[i].operatorValue = static_cast<uint8_t>(i * 37u);
        halfInputs[i].partBreath0 = static_cast<uint8_t>(i * 13u);
        halfInputs[i].partFoot = static_cast<uint8_t>(i * 17u);
        halfInputs[i].partVolume = static_cast<uint8_t>(i * 19u);
        halfInputs[i].partSelector = static_cast<uint8_t>(i);
        halfInputs[i].previousController = static_cast<uint16_t>(i * 51u);
        halfInputs[i].outputIndex = static_cast<uint8_t>(i);
    }
    assert(CTX81ZDelayControllerRefresh::UpdateHalf(halfInputs, 1, halfResults));
    for (unsigned i = 4; i < 8; ++i)
    {
        CTX81ZDelayControllerRefresh::EntryResult expected = {};
        assert(CTX81ZDelayControllerRefresh::CalculateEntry(halfInputs[i], &expected));
        assert(halfResults[i].controller == expected.controller);
        assert(halfResults[i].operatorBreath == expected.operatorBreath);
        assert(halfResults[i].operatorLevel == expected.operatorLevel);
    }
    assert(!CTX81ZDelayControllerRefresh::UpdateHalf(halfInputs, 2, halfResults));
    assert(!CTX81ZDelayControllerRefresh::UpdateHalf(0, 0, halfResults));
    assert(!CTX81ZDelayControllerRefresh::CalculateEntry(halfInputs[0], 0));

    // F_A68F output-side calculation: saturating M7873+M78A3,
    // then RORA with CLC/SEC selected by M776B and M7767.
    for (unsigned dynamic = 0; dynamic < 256; ++dynamic)
        for (unsigned base = 0; base < 256; ++base)
            for (unsigned enabled = 0; enabled < 2; ++enabled)
                for (unsigned state = 0; state < 2; ++state)
                {
                    const unsigned outputIndex = (dynamic + base) & 31u;
                    uint8_t address = 0;
                    uint8_t output = 0;
                    assert(CTX81ZDelayDynamicOperatorTable::CalculateOutput(
                        outputIndex, static_cast<uint8_t>(dynamic),
                        static_cast<uint8_t>(base),
                        static_cast<uint8_t>(enabled ? 2 : 0),
                        static_cast<uint8_t>(state ? 1 : 0),
                        &address, &output));
                    unsigned sum = dynamic + base;
                    if (sum > 255u) sum = 255u;
                    const uint8_t expected = static_cast<uint8_t>(
                        (sum >> 1) | ((enabled && state) ? 0u : 0x80u));
                    assert(address == 0x60u + outputIndex);
                    assert(output == expected);
                }
    uint8_t outputAddress = 0;
    uint8_t outputValue = 0;
    assert(!CTX81ZDelayDynamicOperatorTable::CalculateOutput(
        32, 0, 0, 0, 0, &outputAddress, &outputValue));
    assert(!CTX81ZDelayDynamicOperatorTable::CalculateOutput(
        0, 0, 0, 0, 0, 0, &outputValue));
    assert(!CTX81ZDelayDynamicOperatorTable::CalculateOutput(
        0, 0, 0, 0, 0, &outputAddress, 0));

    // F_A100/F_A110 export source VCED values per performance part;
    // F_9AD2 expands them into physical slots through M793B.
    uint8_t sourceVced[8][93] = {};
    const uint8_t *sourceVcedPointers[8] = {};
    int8_t sourceSlotParts[8] = {0, 0, 1, 1, 2, 2, 3, 3};
    uint8_t sourceValues[8] = {};
    uint8_t sourceDepths[8] = {};
    for (unsigned i = 0; i < 8; ++i)
        sourceVcedPointers[i] = sourceVced[i];
    for (unsigned value = 0; value <= 99; ++value)
        for (unsigned depth = 0; depth <= 99; ++depth)
        {
            sourceVced[0][0x43] = static_cast<uint8_t>(value);
            sourceVced[0][0x4C] = static_cast<uint8_t>(depth);
            assert(CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArrays(
                sourceVcedPointers, sourceSlotParts, sourceValues, sourceDepths));
            const uint16_t valueProduct = static_cast<uint16_t>(value * 0xA5u);
            const uint16_t depthProduct = static_cast<uint16_t>(depth * 0xA5u);
            const uint8_t expectedValue =
                static_cast<uint8_t>((valueProduct << 2) >> 8);
            const uint8_t expectedDepth =
                static_cast<uint8_t>((depthProduct << 2) >> 8);
            assert(sourceValues[0] == expectedValue && sourceValues[1] == expectedValue);
            assert(sourceDepths[0] == expectedDepth && sourceDepths[1] == expectedDepth);
        }
    for (unsigned i = 0; i < 8; ++i)
    {
        sourceVced[i][0x43] = static_cast<uint8_t>(i * 13u);
        sourceVced[i][0x4C] = static_cast<uint8_t>(i * 11u);
        sourceSlotParts[i] = static_cast<int8_t>(i);
    }
    sourceSlotParts[7] = -1; // unused physical slot
    assert(CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArrays(
        sourceVcedPointers, sourceSlotParts, sourceValues, sourceDepths));
    for (unsigned i = 0; i < 7; ++i)
    {
        assert(sourceValues[i] == static_cast<uint8_t>(
            (static_cast<uint16_t>(i * 13u * 0xA5u) << 2) >> 8));
        assert(sourceDepths[i] == static_cast<uint8_t>(
            (static_cast<uint16_t>(i * 11u * 0xA5u) << 2) >> 8));
    }
    assert(sourceValues[7] == 0 && sourceDepths[7] == 0);
    uint8_t savedSourceValues[8], savedSourceDepths[8];
    memcpy(savedSourceValues, sourceValues, sizeof(sourceValues));
    memcpy(savedSourceDepths, sourceDepths, sizeof(sourceDepths));
    sourceSlotParts[3] = 8;
    assert(!CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArrays(
        sourceVcedPointers, sourceSlotParts, sourceValues, sourceDepths));
    assert(memcmp(savedSourceValues, sourceValues, sizeof(sourceValues)) == 0);
    assert(memcmp(savedSourceDepths, sourceDepths, sizeof(sourceDepths)) == 0);
    sourceSlotParts[3] = 3;
    sourceVcedPointers[3] = 0;
    assert(!CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArrays(
        sourceVcedPointers, sourceSlotParts, sourceValues, sourceDepths));
    assert(memcmp(savedSourceValues, sourceValues, sizeof(sourceValues)) == 0);
    assert(memcmp(savedSourceDepths, sourceDepths, sizeof(sourceDepths)) == 0);
    sourceVcedPointers[3] = sourceVced[3];

    // The live 32-channel allocator can assign different voice targets
    // to slots owned by the same performance part. F_A100/F_A110 must use
    // each slot's captured voice image, not one part-level voice pointer.
    {
        uint8_t slotVced[8][93] = {};
        const uint8_t *slotVcedPointers[8] = {};
        int8_t owners[8] = {0, 0, 1, -1, 2, 2, 3, -1};
        uint8_t values[8] = {};
        uint8_t depths[8] = {};
        for (unsigned slot = 0; slot < 8; ++slot)
        {
            if (owners[slot] >= 0)
            {
                slotVced[slot][0x43] = static_cast<uint8_t>(10u + slot * 7u);
                slotVced[slot][0x4C] = static_cast<uint8_t>(5u + slot * 9u);
                slotVcedPointers[slot] = slotVced[slot];
            }
        }
        assert(CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArraysFromSlots(
            slotVcedPointers, owners, values, depths));
        for (unsigned slot = 0; slot < 8; ++slot)
        {
            if (owners[slot] < 0)
            {
                assert(values[slot] == 0 && depths[slot] == 0);
                continue;
            }
            const unsigned rawValue = 10u + slot * 7u;
            const unsigned rawDepth = 5u + slot * 9u;
            assert(values[slot] == static_cast<uint8_t>(
                (static_cast<uint16_t>(rawValue * 0xA5u) << 2) >> 8));
            assert(depths[slot] == static_cast<uint8_t>(
                (static_cast<uint16_t>(rawDepth * 0xA5u) << 2) >> 8));
        }
        // A slot with no owner must not carry a stale voice pointer.
        uint8_t savedValues[8], savedDepths[8];
        memcpy(savedValues, values, sizeof(values));
        memcpy(savedDepths, depths, sizeof(depths));
        slotVcedPointers[3] = slotVced[3];
        assert(!CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArraysFromSlots(
            slotVcedPointers, owners, values, depths));
        assert(memcmp(savedValues, values, sizeof(values)) == 0);
        assert(memcmp(savedDepths, depths, sizeof(depths)) == 0);
        slotVcedPointers[3] = 0;
        owners[7] = 8;
        assert(!CTX81ZDelayFirmwareRefresh::BuildInstrumentParameterArraysFromSlots(
            slotVcedPointers, owners, values, depths));
        assert(memcmp(savedValues, values, sizeof(values)) == 0);
        assert(memcmp(savedDepths, depths, sizeof(depths)) == 0);
    }

    // Complete ordered half-cycle: phase-one controller writes precede
    // the sixteen phase-two OPZ writes, and phase two consumes updated bytes.
    CTX81ZDelayControllerRefresh::EntryInput cycleInputs[8] = {};
    uint8_t cycleVoiceScale[32] = {};
    uint8_t cycleBranchFlags[8] = {};
    uint8_t cycleOutputBase[32] = {};
    uint8_t cyclePreviousDynamic[32] = {};
    for (unsigned i = 0; i < 8; ++i)
    {
        cycleInputs[i].operatorValue = static_cast<uint8_t>(i * 23u + 7u);
        cycleInputs[i].operatorDepth = static_cast<uint8_t>(i * 31u + 3u);
        cycleInputs[i].partSelector = static_cast<uint8_t>(i);
        cycleInputs[i].partBreath0 = static_cast<uint8_t>(i * 17u + 1u);
        cycleInputs[i].partFoot = static_cast<uint8_t>(i * 19u + 2u);
        cycleInputs[i].partVolume = static_cast<uint8_t>(i * 13u + 4u);
        cycleInputs[i].partEffect = static_cast<uint8_t>(i * 29u + 5u);
        cycleInputs[i].feedback = static_cast<uint8_t>(i * 11u + 6u);
        cycleInputs[i].effectFlags = 2;
        cycleInputs[i].previousController = static_cast<uint16_t>(0x120u + i * 9u);
        cycleInputs[i].previousOperatorBreath = static_cast<uint8_t>(i * 7u);
        cycleInputs[i].previousOperatorLevel = static_cast<uint8_t>(i * 5u);
        cycleInputs[i].outputIndex = 0xFF; // UpdateHalf derives M0097.
    }
    for (unsigned i = 0; i < 32; ++i)
    {
        cycleVoiceScale[i] = static_cast<uint8_t>(i * 9u + 1u);
        cycleOutputBase[i] = static_cast<uint8_t>(i * 15u + 2u);
        cyclePreviousDynamic[i] = 0x5A;
    }
    for (unsigned i = 0; i < 8; ++i)
        cycleBranchFlags[i] = static_cast<uint8_t>(i);
    CTX81ZDelayFirmwareRefresh::TResult cycleResult = {};
    assert(CTX81ZDelayFirmwareRefresh::UpdateHalf(
        cycleInputs, cycleVoiceScale, cycleBranchFlags, cycleOutputBase,
        cyclePreviousDynamic, 1, 2, 1, &cycleResult));
    assert(cycleResult.OperatorWriteCount == 16);
    assert(cycleResult.WriteCount
        == cycleResult.ControllerWriteCount + 16u);
    assert(cycleResult.WriteCount <= 20u);
    for (unsigned i = 0; i < 8; ++i)
    {
        if (i >= 4)
        {
            assert(cycleResult.OperatorBreath[i]
                == cycleResult.ControllerEntries[i].operatorBreath);
            assert(cycleResult.OperatorLevel[i]
                == cycleResult.ControllerEntries[i].operatorLevel);
        }
        else
        {
            assert(cycleResult.OperatorBreath[i]
                == cycleInputs[i].previousOperatorBreath);
            assert(cycleResult.OperatorLevel[i]
                == cycleInputs[i].previousOperatorLevel);
        }
    }
    unsigned writeIndex = cycleResult.ControllerWriteCount;
    for (int group = 3; group >= 0; --group)
        for (int op = 3; op >= 0; --op)
        {
            const unsigned destination = static_cast<unsigned>(group) * 8u
                + static_cast<unsigned>(op) + 4u;
            uint8_t expectedAddress = 0;
            uint8_t expectedValue = 0;
            assert(CTX81ZDelayDynamicOperatorTable::CalculateOutput(
                destination, cycleResult.DynamicTable[destination],
                cycleOutputBase[destination], 2, 1,
                &expectedAddress, &expectedValue));
            assert(cycleResult.Writes[writeIndex].Register == expectedAddress);
            assert(cycleResult.Writes[writeIndex].Value == expectedValue);
            ++writeIndex;
        }
    assert(writeIndex == cycleResult.WriteCount);
    CTX81ZDelayFirmwareRefresh::TResult invalidCycle;
    memset(&invalidCycle, 0xA5, sizeof(invalidCycle));
    CTX81ZDelayFirmwareRefresh::TResult invalidCycleBefore = invalidCycle;
    assert(!CTX81ZDelayFirmwareRefresh::UpdateHalf(
        cycleInputs, cycleVoiceScale, cycleBranchFlags, cycleOutputBase,
        cyclePreviousDynamic, 2, 0, 0, &invalidCycle));
    assert(memcmp(&invalidCycle, &invalidCycleBefore,
                  sizeof(invalidCycle)) == 0);
    assert(!CTX81ZDelayFirmwareRefresh::UpdateHalf(
        0, cycleVoiceScale, cycleBranchFlags, cycleOutputBase,
        cyclePreviousDynamic, 0, 0, 0, &invalidCycle));
    assert(memcmp(&invalidCycle, &invalidCycleBefore,
                  sizeof(invalidCycle)) == 0);

    // Four native firmware records advance independent echo and stop
    // countdowns. The internal accumulator is not treated as MIDI velocity.
    CTX81ZDelayRecordBank records;
    CTX81ZDelayRecordBank::TEvent recordEvents[
        CTX81ZDelayRecordBank::MaxEventsPerTick];
    assert(records.GetActiveCount() == 0);
    assert(!records.Allocate(128, 99, 0, 24, 7));
    assert(!records.Allocate(127, 99, 0, 24, 8));
    // A record must carry either the explicit all-absent legacy identity or
    // a complete allocator generation. Partial identities are ambiguous and
    // must be rejected before consuming one of the four firmware records.
    CTX81ZDelayRecordBank::TSourceIdentity invalidIdentity =
        { 0xFF, 0xFF, 0xFF, 1 };
    assert(!records.AllocateOwned(60, 99, 0, 24, 7, invalidIdentity));
    invalidIdentity.Part = 8;
    invalidIdentity.Instrument = 0;
    invalidIdentity.VoiceNumber = 1;
    assert(!records.AllocateOwned(60, 99, 0, 24, 7, invalidIdentity));
    invalidIdentity.Part = 0;
    invalidIdentity.Instrument = 0;
    invalidIdentity.VoiceNumber = 160;
    assert(!records.AllocateOwned(60, 99, 0, 24, 7, invalidIdentity));
    invalidIdentity.Part = 0;
    invalidIdentity.Instrument = 0;
    invalidIdentity.VoiceNumber = 1;
    invalidIdentity.AllocatorToken = 0;
    assert(!records.AllocateOwned(60, 99, 0, 24, 7, invalidIdentity));
    assert(records.GetActiveCount() == 0);

    CTX81ZDelayRecordBank::TSourceIdentity sourceIdentity =
        { 2, 1, 37, 0x12345678u };
    assert(records.AllocateOwned(127, 99, 0, 24, 7, sourceIdentity));
    assert(records.GetActiveCount() == 1);
    assert(records.Tick(recordEvents, 1) == 0); // undersized buffer is inert
    assert(records.Tick(recordEvents,
        CTX81ZDelayRecordBank::MaxEventsPerTick) == 1);
    assert(recordEvents[0].Type == CTX81ZDelayRecordBank::EchoStart);
    assert(recordEvents[0].SourceNote == 127 && recordEvents[0].Note == 127);
    assert(recordEvents[0].Level == 1 && recordEvents[0].EchoIndex == 1);
    assert(recordEvents[0].InstrumentCode == 0x0C);
    assert(recordEvents[0].RecordIndex == 0);
    assert(recordEvents[0].RecordId != 0);
    assert(recordEvents[0].Source.Part == 2
        && recordEvents[0].Source.Instrument == 1
        && recordEvents[0].Source.VoiceNumber == 37
        && recordEvents[0].Source.AllocatorToken == 0x12345678u);
    const uint32_t sourceRecordId = recordEvents[0].RecordId;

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
        assert(recordEvents[0].RecordIndex == 0
            && recordEvents[0].RecordId == sourceRecordId);
        assert(recordEvents[0].Source.Part == 2
            && recordEvents[0].Source.Instrument == 1
            && recordEvents[0].Source.VoiceNumber == 37
            && recordEvents[0].Source.AllocatorToken == 0x12345678u);
        ++stoppedEchoes;
    }
    assert(stoppedEchoes == generatedEchoes);

    // Delay timer advancement is previewable and commits only after the
    // caller has successfully applied every generated OPZ event.
    {
        CTX81ZDelayRecordBank transactionalTickBank;
        CTX81ZDelayRecordBank::TSourceIdentity tickOwner =
            { 0, 0, 37, 0x71A1u };
        CTX81ZDelayRecordBank::TTickPlan firstPlan = {};
        CTX81ZDelayRecordBank::TTickPlan repeatedPlan = {};
        assert(transactionalTickBank.AllocateOwned(
            127, 99, 0, 24, 7, tickOwner));
        assert(transactionalTickBank.PrepareTick(&firstPlan));
        assert(firstPlan.EventCount == 1);
        assert(firstPlan.Events[0].Type == CTX81ZDelayRecordBank::EchoStart);
        assert(firstPlan.Events[0].Source.AllocatorToken == tickOwner.AllocatorToken);
        assert(transactionalTickBank.GetActiveCount() == 1);
        assert(transactionalTickBank.PrepareTick(&repeatedPlan));
        assert(repeatedPlan.EventCount == firstPlan.EventCount);
        assert(repeatedPlan.Events[0].RecordId == firstPlan.Events[0].RecordId);

        CTX81ZDelayRecordBank::TTickPlan forgedPlan = firstPlan;
        forgedPlan.Events[0].Note = static_cast<uint8_t>(
            forgedPlan.Events[0].Note == 127 ? 126 : forgedPlan.Events[0].Note + 1u);
        assert(!transactionalTickBank.CommitTick(forgedPlan));
        assert(transactionalTickBank.GetActiveCount() == 1);
        assert(transactionalTickBank.CommitTick(firstPlan));
        // The same preview cannot advance the firmware record twice.
        assert(!transactionalTickBank.CommitTick(repeatedPlan));
        assert(transactionalTickBank.GetActiveCount() == 1);

        CTX81ZDelayRecordBank::TTickPlan nextPlan = {};
        assert(transactionalTickBank.PrepareTick(&nextPlan));
        assert(nextPlan.EventCount == 1);
        assert(nextPlan.Events[0].EchoIndex == 2);
        assert(transactionalTickBank.CommitTick(nextPlan));
        CTX81ZDelayRecordBank::TTickPlan invalidatedByReset = {};
        assert(transactionalTickBank.PrepareTick(&invalidatedByReset));
        transactionalTickBank.Reset();
        assert(!transactionalTickBank.CommitTick(invalidatedByReset));
        assert(transactionalTickBank.GetActiveCount() == 0);

        CTX81ZDelayRecordBank mutationBank;
        CTX81ZDelayRecordBank::TSourceIdentity mutationOwner =
            { 1, 1, 21, 0x71A2u };
        CTX81ZDelayRecordBank::TTickPlan invalidatedByNoteOff = {};
        assert(mutationBank.AllocateOwned(127, 99, 0, 24, 7, mutationOwner));
        assert(mutationBank.PrepareTick(&invalidatedByNoteOff));
        assert(mutationBank.NoteOffOwned(127, mutationOwner));
        assert(!mutationBank.CommitTick(invalidatedByNoteOff));
    }

    // Same-pitch notes with identical part/instrument/voice but different
    // allocator generations must receive independent delayed Note Off countdowns.
    records.Reset();
    CTX81ZDelayRecordBank::TSourceIdentity ownerA = { 0, 0, 12, 0xA001u };
    // Same part, instrument, voice and pitch; only the allocator generation
    // differs. This isolates the token comparison from all other owner fields.
    CTX81ZDelayRecordBank::TSourceIdentity ownerB = { 0, 0, 12, 0xB002u };
    CTX81ZDelayRecordBank::TSourceIdentity staleGeneration = ownerA;
    staleGeneration.AllocatorToken = 0xBAD0u;
    assert(records.AllocateOwned(60, 99, 1, 0, 0, ownerA));
    assert(records.AllocateOwned(60, 99, 1, 0, 0, ownerB));
    assert(!records.NoteOffOwned(60, staleGeneration));
    assert(records.NoteOffOwned(60, ownerB));
    assert(!records.NoteOffOwned(60, ownerB));
    assert(records.Tick(recordEvents,
        CTX81ZDelayRecordBank::MaxEventsPerTick) == 0);
    const unsigned ownedEvents = records.Tick(recordEvents,
        CTX81ZDelayRecordBank::MaxEventsPerTick);
    assert(ownedEvents == 3);
    uint32_t ownerBRecordId = 0;
    uint32_t ownerARecordId = 0;
    bool ownerBStopped = false;
    for (unsigned i = 0; i < ownedEvents; ++i)
    {
        if (recordEvents[i].Type == CTX81ZDelayRecordBank::EchoStart)
        {
            if (recordEvents[i].Source.AllocatorToken == ownerA.AllocatorToken)
                ownerARecordId = recordEvents[i].RecordId;
            if (recordEvents[i].Source.AllocatorToken == ownerB.AllocatorToken)
                ownerBRecordId = recordEvents[i].RecordId;
        }
        else
        {
            assert(recordEvents[i].Source.AllocatorToken == ownerB.AllocatorToken);
            ownerBStopped = true;
            assert(recordEvents[i].RecordId == ownerBRecordId);
        }
    }
    assert(ownerARecordId != 0 && ownerBRecordId != 0 && ownerBStopped);
    assert(records.NoteOffOwned(60, ownerA));
    assert(!records.NoteOffOwned(60, ownerB));

    // Repeated source keys from the same allocator generation can own
    // multiple firmware records. Each Note Off selects the oldest record
    // that has not already entered its stop sequence.
    {
        CTX81ZDelayRecordBank repeatedOwnerBank;
        CTX81ZDelayRecordBank::TEvent repeatedEvents[
            CTX81ZDelayRecordBank::MaxEventsPerTick];
        CTX81ZDelayRecordBank::TSourceIdentity repeatedOwner =
            { 0, 0, 12, 0xCAFEu };
        assert(repeatedOwnerBank.AllocateOwned(
            64, 99, 1, 0, 0, repeatedOwner));
        assert(repeatedOwnerBank.AllocateOwned(
            64, 99, 1, 0, 0, repeatedOwner));
        assert(repeatedOwnerBank.NoteOffOwned(64, repeatedOwner));
        assert(repeatedOwnerBank.NoteOffOwned(64, repeatedOwner));
        assert(!repeatedOwnerBank.NoteOffOwned(64, repeatedOwner));
        assert(repeatedOwnerBank.Tick(repeatedEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 0);
        assert(repeatedOwnerBank.Tick(repeatedEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 4);
        assert(repeatedEvents[0].Type == CTX81ZDelayRecordBank::EchoStart);
        assert(repeatedEvents[1].Type == CTX81ZDelayRecordBank::EchoStop);
        assert(repeatedEvents[2].Type == CTX81ZDelayRecordBank::EchoStart);
        assert(repeatedEvents[3].Type == CTX81ZDelayRecordBank::EchoStop);
        assert(repeatedEvents[0].RecordIndex == repeatedEvents[1].RecordIndex);
        assert(repeatedEvents[2].RecordIndex == repeatedEvents[3].RecordIndex);
        assert(repeatedEvents[0].RecordIndex != repeatedEvents[2].RecordIndex);
        assert(repeatedEvents[0].RecordId == repeatedEvents[1].RecordId);
        assert(repeatedEvents[2].RecordId == repeatedEvents[3].RecordId);
        assert(repeatedEvents[0].RecordId != repeatedEvents[2].RecordId);
    }

    // The firmware has four records, not an unbounded or 32-entry record bank.
    records.Reset();
    for (unsigned i = 0; i < CTX81ZDelayRecordBank::Capacity; ++i)
        assert(records.Allocate(static_cast<uint8_t>(120 + i), 99, 1, 24, 0));
    assert(records.GetActiveCount() == 4);
    bool stopInstrumentVoices = false;
    assert(!records.Allocate(100, 100, 1, 24, 0, &stopInstrumentVoices));
    assert(!stopInstrumentVoices && records.GetActiveCount() == 4);
    assert(records.NoteOff(120)); // invalid allocation did not evict record zero
    assert(!records.NoteOff(120));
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

    // Replacing full-bank record zero invalidates its pending lifecycle
    // identity. The next timer service must publish only the new owner.
    {
        CTX81ZDelayRecordBank replacementBank;
        CTX81ZDelayRecordBank::TEvent replacementEvents[
            CTX81ZDelayRecordBank::MaxEventsPerTick];
        uint32_t oldRecordZeroId = 0;
        for (unsigned i = 0; i < CTX81ZDelayRecordBank::Capacity; ++i)
            assert(replacementBank.Allocate(
                static_cast<uint8_t>(50 + i), 99, 0, 24, 0));
        assert(replacementBank.Tick(replacementEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 4);
        for (unsigned i = 0; i < 4; ++i)
            if (replacementEvents[i].SourceNote == 50)
            {
                assert(replacementEvents[i].Type
                    == CTX81ZDelayRecordBank::EchoStart);
                oldRecordZeroId = replacementEvents[i].RecordId;
            }
        assert(oldRecordZeroId != 0);

        bool replacedInstrumentVoices = false;
        assert(replacementBank.Allocate(90, 99, 0, 24, 0, &replacedInstrumentVoices));
        assert(replacedInstrumentVoices);
        assert(replacementBank.Tick(replacementEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 1);
        assert(replacementEvents[0].Type == CTX81ZDelayRecordBank::EchoStart);
        assert(replacementEvents[0].SourceNote == 90);
        assert(replacementEvents[0].RecordIndex == 0);
        assert(replacementEvents[0].RecordId != oldRecordZeroId);
    }

    // Live-engine allocation must be transactional: preparation exposes
    // the exact record incarnation to silence, but leaves its countdown and
    // ownership intact until the caller acknowledges all generated-note stops.
    {
        CTX81ZDelayRecordBank transactionalBank;
        CTX81ZDelayRecordBank::TEvent events[
            CTX81ZDelayRecordBank::MaxEventsPerTick];
        for (unsigned i = 0; i < CTX81ZDelayRecordBank::Capacity; ++i)
            assert(transactionalBank.Allocate(
                static_cast<uint8_t>(70 + i), 99, 0, 24, 0));
        assert(transactionalBank.Tick(events,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 4);
        uint32_t originalRecordZeroId = 0;
        for (unsigned i = 0; i < 4; ++i)
            if (events[i].SourceNote == 70)
                originalRecordZeroId = events[i].RecordId;
        assert(originalRecordZeroId != 0);

        CTX81ZDelayRecordBank::TSourceIdentity newSource =
            { 0, 0, 40, 0xC001u };
        CTX81ZDelayRecordBank::TAllocation prepared;
        CTX81ZDelayRecordBank::TAllocation stalePrepared;
        assert(transactionalBank.PrepareAllocation(
            90, 99, 0, 24, 0, newSource, &prepared));
        assert(transactionalBank.PrepareAllocation(
            91, 99, 0, 24, 0, newSource, &stalePrepared));
        assert(prepared.ReplacesActiveRecord);
        assert(prepared.RecordIndex == 0);
        assert(prepared.EvictedRecordId == originalRecordZeroId);
        assert(transactionalBank.GetActiveCount() == 4);

        // Allocation plans are caller-visible values. Mutating their slot,
        // eviction flag, or generation must not redirect a record replacement.
        CTX81ZDelayRecordBank::TAllocation forged = prepared;
        forged.RecordIndex = 1;
        assert(!transactionalBank.CommitAllocation(forged));
        forged = prepared;
        forged.ReplacesActiveRecord = false;
        assert(!transactionalBank.CommitAllocation(forged));
        forged = prepared;
        ++forged.NewRecordId;
        assert(!transactionalBank.CommitAllocation(forged));
        // In-range changes to recurrence parameters and ownership must also
        // invalidate the prepared value; range checks alone are insufficient.
        forged = prepared;
        forged.DelayTime = 1;
        assert(!transactionalBank.CommitAllocation(forged));
        forged = prepared;
        forged.Pitch = 25;
        assert(!transactionalBank.CommitAllocation(forged));
        forged = prepared;
        forged.Feedback = 1;
        assert(!transactionalBank.CommitAllocation(forged));
        forged = prepared;
        forged.Source.AllocatorToken ^= 1u;
        assert(!transactionalBank.CommitAllocation(forged));
        assert(transactionalBank.GetActiveCount() == 4);

        // The old record remains addressable while OPZ key-off
        // acknowledgements are pending; preparation itself must not erase it.
        assert(transactionalBank.NoteOff(70));

        CTX81ZDelayRecordBank::TRecordIdentity created;
        assert(transactionalBank.CommitAllocation(prepared, &created));
        assert(created.RecordIndex == 0);
        assert(created.RecordId != originalRecordZeroId);
        assert(transactionalBank.GetActiveCount() == 4);
        assert(!transactionalBank.CommitAllocation(stalePrepared));
        assert(!transactionalBank.NoteOff(70));
        assert(transactionalBank.NoteOff(90));

        // The replacement's first echo and stop now share a timer tick;
        // neither event may carry the evicted record's generation.
        assert(transactionalBank.Tick(events,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 2);
        assert(events[0].Type == CTX81ZDelayRecordBank::EchoStart);
        assert(events[1].Type == CTX81ZDelayRecordBank::EchoStop);
        assert(events[0].SourceNote == 90
            && events[1].SourceNote == 90);
        assert(events[0].RecordId == created.RecordId
            && events[1].RecordId == created.RecordId);
    }

    // A prepared allocation must not become valid again after Reset()
    // repopulates the bank to the same age and record-zero identity (ABA).
    {
        CTX81ZDelayRecordBank resetPlanBank;
        CTX81ZDelayRecordBank::TSourceIdentity originalOwner =
            { 0, 0, 10, 0xA101u };
        CTX81ZDelayRecordBank::TSourceIdentity pendingOwner =
            { 0, 0, 11, 0xA102u };
        assert(resetPlanBank.AllocateOwned(60, 99, 1, 24, 0, originalOwner));
        CTX81ZDelayRecordBank::TAllocation preparedBeforeReset;
        assert(resetPlanBank.PrepareAllocation(
            90, 99, 1, 24, 0, pendingOwner, &preparedBeforeReset));
        assert(preparedBeforeReset.ExpectedBankAge == 1);
        assert(preparedBeforeReset.RecordIndex == 1);
        resetPlanBank.Reset();
        assert(resetPlanBank.AllocateOwned(60, 99, 1, 24, 0, originalOwner));
        // The visible age and target free slot are deliberately identical to
        // the pre-reset state; only the allocation epoch distinguishes them.
        assert(!resetPlanBank.CommitAllocation(preparedBeforeReset));
        assert(resetPlanBank.GetActiveCount() == 1);
        assert(resetPlanBank.NoteOffOwned(60, originalOwner));
        assert(!resetPlanBank.NoteOffOwned(90, pendingOwner));
    }

    // A single firmware timer pass can emit both START and STOP for
    // all four records. The transactional preview must retain the complete
    // eight-event batch and commit the record bank as one state transition.
    {
        CTX81ZDelayRecordBank fullBatchBank;
        CTX81ZDelayRecordBank::TTickPlan fullBatch = {};
        CTX81ZDelayRecordBank::TSourceIdentity owners[4] = {
            { 0, 0, 10, 0x8101u }, { 1, 1, 11, 0x8102u },
            { 2, 2, 12, 0x8103u }, { 3, 3, 13, 0x8104u }
        };
        for (unsigned i = 0; i < 4; ++i)
        {
            assert(fullBatchBank.AllocateOwned(
                static_cast<uint8_t>(60 + i), 99, 0, 24, 0, owners[i]));
            assert(fullBatchBank.NoteOffOwned(
                static_cast<uint8_t>(60 + i), owners[i]));
        }
        assert(fullBatchBank.GetActiveCount() == 4);
        assert(fullBatchBank.PrepareTick(&fullBatch));
        assert(fullBatch.EventCount == CTX81ZDelayRecordBank::MaxEventsPerTick);
        for (unsigned i = 0; i < fullBatch.EventCount; i += 2)
        {
            assert(fullBatch.Events[i].Type == CTX81ZDelayRecordBank::EchoStart);
            assert(fullBatch.Events[i + 1].Type == CTX81ZDelayRecordBank::EchoStop);
            assert(fullBatch.Events[i].RecordId == fullBatch.Events[i + 1].RecordId);
            assert(fullBatch.Events[i].Source.AllocatorToken
                == fullBatch.Events[i + 1].Source.AllocatorToken);
        }
        CTX81ZDelayRecordBank::TTickPlan forgedBatch = fullBatch;
        forgedBatch.Events[7].Source.AllocatorToken ^= 1u;
        assert(!fullBatchBank.CommitTick(forgedBatch));
        assert(fullBatchBank.GetActiveCount() == 4);
        assert(fullBatchBank.CommitTick(fullBatch));
        assert(fullBatchBank.GetActiveCount() == 0);
        assert(!fullBatchBank.CommitTick(fullBatch));
    }

    // When the source key is released before the first timer service,
    // echo and stop countdowns expire together. Firmware processes echo first,
    // then stop, for each record in that timer pass.
    {
        CTX81ZDelayRecordBank simultaneousBank;
        CTX81ZDelayRecordBank::TEvent simultaneousEvents[
            CTX81ZDelayRecordBank::MaxEventsPerTick];
        assert(simultaneousBank.Allocate(60, 99, 0, 24, 0));
        assert(simultaneousBank.NoteOff(60));
        assert(simultaneousBank.Tick(simultaneousEvents,
            CTX81ZDelayRecordBank::MaxEventsPerTick) == 2);
        assert(simultaneousEvents[0].Type == CTX81ZDelayRecordBank::EchoStart);
        assert(simultaneousEvents[0].EchoIndex == 1);
        assert(simultaneousEvents[1].Type == CTX81ZDelayRecordBank::EchoStop);
        assert(simultaneousEvents[1].EchoIndex == 1);
        assert(simultaneousEvents[0].RecordIndex == simultaneousEvents[1].RecordIndex);
        assert(simultaneousEvents[0].RecordId == simultaneousEvents[1].RecordId);
    }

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

    // A live voice start must be able to prepare a due event, perform its
    // OPZ operation, and only then commit queue removal. Failed/stale commits
    // must leave the pending event available for retry.
    delay.Reset();
    assert(delay.Schedule(72, 88, 0, 30, 500, 0xA5u));
    CTX81ZDelayScheduler::TEvent preparedEvent;
    assert(!delay.PeekDue(509, &preparedEvent));
    assert(delay.PeekDue(510, &preparedEvent));
    assert(preparedEvent.Note == 72 && delay.GetPendingCount() == 1);
    CTX81ZDelayScheduler::TEvent forgedEvent = preparedEvent;
    ++forgedEvent.Age;
    assert(!delay.CommitDue(510, forgedEvent));
    assert(delay.GetPendingCount() == 1);
    assert(!delay.CommitDue(509, preparedEvent));
    assert(delay.GetPendingCount() == 1);
    assert(delay.PeekDue(510, &event));
    assert(event.Age == preparedEvent.Age);
    assert(delay.CommitDue(510, preparedEvent));
    assert(delay.GetPendingCount() == 0);
    assert(!delay.CommitDue(510, preparedEvent));

    // A full queue rejects a new delayed note without silently evicting
    // an already accepted event or changing its due-time ordering.
    delay.Reset();
    for (unsigned i = 0; i < CTX81ZDelayScheduler::Capacity; ++i)
        assert(delay.Schedule(static_cast<uint8_t>(60 + i), 100, 10, 24, 0, i));
    assert(delay.GetPendingCount() == CTX81ZDelayScheduler::Capacity);
    assert(!delay.Schedule(100, 100, 10, 24, 0, 100));
    assert(delay.GetPendingCount() == CTX81ZDelayScheduler::Capacity);
    assert(delay.PopDue(110, &event));
    assert(event.Note == 60 && event.Group == 0);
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


    uint8_t assignmentBytes[8] = { 0x02,0x04,0x00,0x06,0x03,0x08,0x0A,0x0C };
    uint8_t selectorBytes[8] = { 0x00,0x00,0x00,0x80,0x00,0x00,0x00,0x00 };
    uint8_t builtPartFlags[8] = {};
    assert(CTX81ZDelayEffectState::BuildPartFlags(
        assignmentBytes, selectorBytes, builtPartFlags));
    assert(builtPartFlags[0] == 0x03);
    assert(builtPartFlags[1] == 0x05);
    assert(builtPartFlags[2] == 0x00);
    assert(builtPartFlags[3] == 0x00);
    assert(builtPartFlags[4] == 0x00); // odd assignment is skipped
    assert(builtPartFlags[5] == 0x09);
    assert(builtPartFlags[6] == 0x0B);
    assert(builtPartFlags[7] == 0x0D);
    uint8_t inactiveAssignment[8] = {};
    assert(!CTX81ZDelayEffectState::BuildPartFlags(
        inactiveAssignment, selectorBytes, builtPartFlags));

    // F_C7C2: initialization caps the retained Master Volume byte at B1.
    for (unsigned value = 0; value < 256; ++value)
        assert(CTX81ZDelayEffectState::ClampM776DForInitialization(
            static_cast<uint8_t>(value))
            == (value > 0xB1 ? 0xB1 : value));

    // F_AB9E: exhaustive byte/event-index coverage of M776D editing.
    for (unsigned current = 0; current < 256; ++current)
        for (unsigned eventIndex = 0; eventIndex < 256; ++eventIndex)
        {
            uint8_t next = 0;
            bool updateFlag = false;
            assert(CTX81ZDelayEffectState::UpdateM776D(
                static_cast<uint8_t>(current),
                static_cast<uint8_t>(eventIndex), &next, &updateFlag));
            if (eventIndex == 0x0D || eventIndex == 0x0E)
            {
                assert(next == current && !updateFlag);
            }
            else
            {
                unsigned expected = current >> 1;
                if (eventIndex == 0x0B)
                {
                    if (expected != 0) --expected;
                }
                else if (expected != 0x7F)
                    ++expected;
                assert(next == (expected << 1));
                assert(updateFlag);
            }
        }
    uint8_t ignoredM776D = 0;
    bool ignoredFlag = false;
    assert(!CTX81ZDelayEffectState::UpdateM776D(0, 0, 0, &ignoredFlag));
    assert(!CTX81ZDelayEffectState::UpdateM776D(0, 0, &ignoredM776D, 0));

    // F_EC17/F_EC77/F_ECFE/F_ED1E: periodic shared state and per-part
    // modulation are tested independently of live CMI scheduling.
    CTX81ZDelayEffectState::TState effectState;
    CTX81ZDelayEffectState::Reset(&effectState);
    CTX81ZDelayEffectState::TInputs effectInputs = {};
    effectInputs.EffectFlags = 2;
    effectInputs.EffectDepth = 1;
    effectInputs.EffectRate = 0x20;
    effectInputs.PartFlags[0] = 0x01;
    effectInputs.PartFlags[1] = 0x03;
    effectInputs.InstrumentVolume[0] = 80;
    effectInputs.InstrumentVolume[1] = 100;
    for (unsigned tick = 0; tick < 59; ++tick)
        assert(!CTX81ZDelayEffectState::Refresh(&effectState, effectInputs));
    assert(effectState.RefreshCounter == 59);
    assert(CTX81ZDelayEffectState::Refresh(&effectState, effectInputs));
    assert(effectState.RefreshCounter == 0);
    assert(effectState.M775B != 0);
    assert(effectState.M775C == static_cast<uint8_t>(
        (static_cast<unsigned>(effectState.M775B) * 0x80u) >> 8));
    effectInputs.NoteNumber = 60;
    effectInputs.NoteVelocity = 100;
    assert(CTX81ZDelayEffectState::ApplyNoteEvent(
        &effectState, effectInputs, 0));
    assert(effectState.M7753[0] != effectState.M7753[1]
        || effectInputs.EffectSwap == 0);
    assert(!CTX81ZDelayEffectState::ApplyNoteEvent(
        &effectState, effectInputs, 1));
    CTX81ZDelayEffectState::EndNoteEvent(&effectState, effectInputs, 0);
    assert(effectState.ModulationCounter == 1);
    CTX81ZDelayEffectState::EndNoteEvent(&effectState, effectInputs, 1);
    assert(effectState.ModulationCounter == 0);
    effectInputs.EffectSwap = 1;
    assert(CTX81ZDelayEffectState::ApplyNoteEvent(
        &effectState, effectInputs, 1));
    CTX81ZDelayEffectState::EndNoteEvent(&effectState, effectInputs, 1);
    effectInputs.EffectDepth = 0;
    effectInputs.EffectFlags = 0;
    effectInputs.AlternateValue = 0x3F;
    assert(!CTX81ZDelayEffectState::ApplyAlternateEvent(
        &effectState, effectInputs)); // disabled by M776B bit 1
    effectInputs.EffectFlags = 2;
    effectInputs.EffectDepth = 1; // alternate path is disabled while EF2D is nonzero
    assert(!CTX81ZDelayEffectState::ApplyAlternateEvent(
        &effectState, effectInputs));
    effectInputs.EffectDepth = 0;
    assert(CTX81ZDelayEffectState::ApplyAlternateEvent(
        &effectState, effectInputs));
    assert(!CTX81ZDelayEffectState::Refresh(&effectState, effectInputs));

    // Firmware F_9FD9/F_9F00 preparation of the 29-entry M7943
    // note-adjustment curve. Keep the reference branch model independent.
    {
        // F_9D68: every legal D_9D89 selector is expanded to four
        // operator-major copies across the eight firmware slots.
        {
            static const uint8_t scaleMap[8] =
                { 0x00,0x25,0x49,0x6E,0x92,0xB7,0xDB,0xFF };
            uint8_t indices[32], table[32] = {};
            for (unsigned op = 0; op < 4; ++op)
                for (unsigned slot = 0; slot < 8; ++slot)
                    indices[op * 8 + slot] =
                        static_cast<uint8_t>((op * 3u + slot) & 7u);
            assert(CTX81ZDelayOperatorLevel::BuildVoiceScaleTable(
                indices, table, sizeof(table)));
            for (unsigned i = 0; i < 32; ++i)
                assert(table[i] == scaleMap[indices[i]]);
            uint8_t invalidIndices[32];
            memcpy(invalidIndices, indices, sizeof(indices));
            invalidIndices[29] = 8;
            memset(table, 0xA5, sizeof(table));
            assert(!CTX81ZDelayOperatorLevel::BuildVoiceScaleTable(
                invalidIndices, table, sizeof(table)));
            for (unsigned i = 0; i < sizeof(table); ++i)
                assert(table[i] == 0xA5);
            assert(!CTX81ZDelayOperatorLevel::BuildVoiceScaleTable(
                indices, table, 31));
            assert(!CTX81ZDelayOperatorLevel::BuildVoiceScaleTable(
                0, table, sizeof(table)));
        }

        // Complete M7943 table assembly: source arrays are operator-major,
        // destination curves are grouped by firmware slot.
        {
            uint8_t levelScaling[32], outputLevel[32];
            uint8_t branchFlags[8], assignments[8], selectors[8];
            for (unsigned slot = 0; slot < 8; ++slot)
            {
                branchFlags[slot] = static_cast<uint8_t>((slot * 3u) & 7u);
                assignments[slot] = static_cast<uint8_t>(slot == 0 ? 0 : slot * 2u);
                selectors[slot] = static_cast<uint8_t>(
                    slot == 7 ? 0x80u : slot);
            }
            for (unsigned op = 0; op < 4; ++op)
                for (unsigned slot = 0; slot < 8; ++slot)
                {
                    const unsigned i = op * 8 + slot;
                    levelScaling[i] = static_cast<uint8_t>((i * 7u) % 100u);
                    outputLevel[i] = static_cast<uint8_t>((i * 11u) % 100u);
                }
            uint8_t image[CTX81ZDelayOperatorLevel::M7943TableSize];
            memset(image, 0xA5, sizeof(image));
            assert(CTX81ZDelayOperatorLevel::BuildM7943Table(
                levelScaling, outputLevel, branchFlags, assignments, selectors,
                true, image, sizeof(image)));
            for (unsigned slot = 0; slot < 8; ++slot)
                for (unsigned op = 0; op < 4; ++op)
                {
                    const unsigned source = op * 8 + slot;
                    uint8_t coefficient = 0, mapped = 0, base = 0;
                    assert(CTX81ZDelayOperatorLevel::ScaleVcedParameter(
                        levelScaling[source], &coefficient));
                    assert(CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(
                        outputLevel[source], &mapped));
                    assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
                        op, branchFlags[slot] & 7u, mapped, true,
                        assignments[slot] != 0,
                        (selectors[slot] & 0x80u) != 0, &base));
                    uint8_t expected[29];
                    assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
                        coefficient, base, expected, sizeof(expected)));
                    const unsigned destination = slot * 0x74u + op * 0x1Du;
                    for (unsigned i = 0; i < 29; ++i)
                        assert(image[destination + i] == expected[i]);
                }
            uint8_t invalidLevels[32];
            memcpy(invalidLevels, levelScaling, sizeof(invalidLevels));
            invalidLevels[17] = 100;
            memset(image, 0x5A, sizeof(image));
            assert(!CTX81ZDelayOperatorLevel::BuildM7943Table(
                invalidLevels, outputLevel, branchFlags, assignments, selectors,
                true, image, sizeof(image)));
            for (unsigned i = 0; i < sizeof(image); ++i)
                assert(image[i] == 0x5A);
            assert(!CTX81ZDelayOperatorLevel::BuildM7943Table(
                levelScaling, outputLevel, branchFlags, assignments, selectors,
                false, image, sizeof(image) - 1));
        }

        // F_9FEC: exhaust every possible voice byte-$09 value and ensure
        // the special zero case and both 32-byte M78D3 halves match assembly.
        {
            uint8_t values[32] = {};
            uint8_t terms[64] = {};
            for (unsigned raw = 0; raw < 256; ++raw)
            {
                for (unsigned i = 0; i < 32; ++i)
                    values[i] = static_cast<uint8_t>(raw);
                assert(CTX81ZDelayOperatorLevel::BuildM78D3Terms(
                    values, terms, sizeof(terms)));
                for (unsigned i = 0; i < 32; ++i)
                {
                    const unsigned value = raw;
                    const uint8_t expectedBase = value == 0 ? 0
                        : static_cast<uint8_t>(
                            ~((static_cast<uint8_t>(value << 1)) | 0xF0u));
                    const uint8_t expectedCoefficient = value == 0 ? 0
                        : static_cast<uint8_t>(value * 0x20u);
                    assert(terms[i] == expectedBase);
                    assert(terms[i + 32] == expectedCoefficient);
                }
            }
            assert(!CTX81ZDelayOperatorLevel::BuildM78D3Terms(
                values, terms, 63));
            assert(!CTX81ZDelayOperatorLevel::BuildM78D3Terms(
                0, terms, sizeof(terms)));
        }

        static const uint8_t lowCurve[20] = {
            0x7F,0x7A,0x76,0x72,0x6E,0x6B,0x68,0x66,0x64,0x62,
            0x60,0x5E,0x5C,0x5A,0x58,0x56,0x55,0x54,0x52,0x51
        };
        static const uint8_t noteMapReference[96] = {
            0x00,0x01,0x02,0x04,0x05,0x06,0x08,0x09,
            0x0A,0x0C,0x0D,0x0E,0x10,0x11,0x12,0x14,
            0x15,0x16,0x18,0x19,0x1A,0x1C,0x1D,0x1E,
            0x20,0x21,0x22,0x24,0x25,0x26,0x28,0x29,
            0x2A,0x2C,0x2D,0x2E,0x30,0x31,0x32,0x34,
            0x35,0x36,0x38,0x39,0x3A,0x3C,0x3D,0x3E,
            0x40,0x41,0x42,0x44,0x45,0x46,0x48,0x49,
            0x4A,0x4C,0x4D,0x4E,0x50,0x51,0x52,0x54,
            0x55,0x56,0x58,0x59,0x5A,0x5C,0x5D,0x5E,
            0x60,0x61,0x62,0x64,0x65,0x66,0x68,0x69,
            0x6A,0x6C,0x6D,0x6E,0x70,0x71,0x72,0x74,
            0x75,0x76,0x78,0x79,0x7A,0x7C,0x7D,0x7E
        };
        for (unsigned note = 0; note < 96; ++note)
        {
            unsigned mapped = noteMapReference[note];
            mapped = mapped < 0x0E ? 0 : mapped - 0x0E;
            if (mapped > 0x70) mapped = 0x70;
            uint8_t index = 0xFF;
            assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndex(
                note, &index));
            assert(index == (mapped >> 2));
            assert(index <= 28);
        }
        // F_A01B's voice/performance note-shift arithmetic wraps at 8 bits.
        for (unsigned voice = 0; voice < 256; ++voice)
            for (unsigned performance = 0; performance < 256; ++performance)
                for (unsigned flags = 0; flags < 4; ++flags)
                {
                    const bool edit = (flags & 1u) != 0;
                    const bool negative = (flags & 2u) != 0;
                    uint8_t expected = static_cast<uint8_t>(voice - 0x18u);
                    if (edit && !negative)
                        expected = static_cast<uint8_t>(expected
                            + static_cast<uint8_t>(performance - 0x18u));
                    assert(CTX81ZDelayOperatorLevel::CalculateNoteShift(
                        static_cast<uint8_t>(voice),
                        static_cast<uint8_t>(performance), edit, negative)
                        == expected);
                }

        // Exhaust all 65,536 byte pairs for F_A155's ADDB/BLT
        // octave-folding before the D_A2F0 curve lookup.
        for (unsigned shift = 0; shift < 256; ++shift)
            for (unsigned argument = 0; argument < 256; ++argument)
            {
                const int signedInitial =
                    (shift < 0x80 ? static_cast<int>(shift)
                                  : static_cast<int>(shift) - 0x100)
                    + (argument < 0x80 ? static_cast<int>(argument)
                                       : static_cast<int>(argument) - 0x100);
                uint8_t expectedNote = static_cast<uint8_t>(shift + argument);
                if (signedInitial < 0)
                {
                    for (;;)
                    {
                        const int signedStep = (expectedNote < 0x80
                            ? static_cast<int>(expectedNote)
                            : static_cast<int>(expectedNote) - 0x100) + 12;
                        expectedNote = static_cast<uint8_t>(expectedNote + 12u);
                        if (signedStep >= 0) break;
                    }
                }
                while (expectedNote >= 0x60)
                    expectedNote = static_cast<uint8_t>(expectedNote - 0x0C);
                uint8_t actualNote = 0xFF;
                assert(CTX81ZDelayOperatorLevel::NormalizeNoteForAdjustment(
                    static_cast<uint8_t>(shift), static_cast<uint8_t>(argument),
                    &actualNote));
                assert(actualNote == expectedNote);
                uint8_t actualIndex = 0xFF;
                assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndexFromBytes(
                    static_cast<uint8_t>(shift), static_cast<uint8_t>(argument),
                    &actualIndex));
                unsigned mapped = noteMapReference[expectedNote];
                mapped = mapped < 0x0E ? 0 : mapped - 0x0E;
                if (mapped > 0x70) mapped = 0x70;
                assert(actualIndex == (mapped >> 2));
            }

        uint8_t invalidCurveIndex = 0;
        assert(!CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndex(
            96, &invalidCurveIndex));
        assert(!CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentIndex(0, 0));

        for (unsigned slot = 0; slot < 8; ++slot)
            for (unsigned op = 0; op < 4; ++op)
            {
                unsigned offset = 0;
                assert(CTX81ZDelayOperatorLevel::GetNoteAdjustmentTableOffset(
                    slot, op, &offset));
                assert(offset == slot * 0x74u + op * 0x1Du);
                assert(offset + 28u < 8u * 0x74u);
            }
        unsigned invalidOffset = 0;
        assert(!CTX81ZDelayOperatorLevel::GetNoteAdjustmentTableOffset(
            8, 0, &invalidOffset));
        assert(!CTX81ZDelayOperatorLevel::GetNoteAdjustmentTableOffset(
            0, 4, &invalidOffset));
        assert(!CTX81ZDelayOperatorLevel::GetNoteAdjustmentTableOffset(
            0, 0, 0));

        for (unsigned raw = 0; raw <= 99; ++raw)
        {
            uint8_t mapped = 0;
            assert(CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(raw, &mapped));
            assert(mapped == (raw < 20 ? lowCurve[raw] : 99u - raw));
        }
        uint8_t ignored = 0;
        assert(!CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(100, &ignored));
        assert(!CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(0, 0));

        for (unsigned selector = 0; selector < 8; ++selector)
            for (unsigned op = 0; op < 4; ++op)
                for (unsigned mapped = 0; mapped < 128; ++mapped)
                    for (unsigned flags = 0; flags < 8; ++flags)
                    {
                        const bool editMode = (flags & 1u) != 0;
                        const bool assigned = (flags & 2u) != 0;
                        const bool negative = (flags & 4u) != 0;
                        unsigned expected = mapped;
                        bool special = false;
                        bool signedCheck = false;
                        if (selector < 4)
                            special = op == 3;
                        else if (selector == 4)
                        {
                            if ((op & 2u) != 0)
                            {
                                expected += 8;
                                special = true;
                                signedCheck = true;
                            }
                        }
                        else if (selector == 5 || selector == 6)
                        {
                            if (op != 0)
                            {
                                expected += 13;
                                special = true;
                                signedCheck = true;
                            }
                        }
                        else
                        {
                            expected += 16;
                            special = true;
                            signedCheck = true;
                        }
                        if (special)
                        {
                            if (signedCheck && (expected & 0x80u) != 0)
                                expected = 0x7F;
                            expected = (expected << 1) & 0xFFu;
                            if (editMode && assigned && negative) expected = 0xFF;
                        }
                        else
                            expected = (expected << 1) & 0xFFu;

                        uint8_t actual = 0;
                        assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
                            op, selector, static_cast<uint8_t>(mapped),
                            editMode, assigned, negative, &actual));
                        assert(actual == expected);
                    }
        assert(!CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
            4, 0, 0, false, false, false, &ignored));
        assert(!CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
            0, 8, 0, false, false, false, &ignored));

        uint8_t scaled = 0, mappedLevel = 0, noteTable[29] = {};
        assert(CTX81ZDelayOperatorLevel::ScaleVcedParameter(75, &scaled));
        assert(CTX81ZDelayOperatorLevel::MapVoiceOutputLevel(12, &mappedLevel));
        uint8_t noteBase = 0;
        assert(CTX81ZDelayOperatorLevel::CalculateNoteAdjustmentBase(
            2, 5, mappedLevel, false, false, false, &noteBase));
        assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
            scaled, noteBase, noteTable, sizeof(noteTable)));
        static const uint8_t curve[29] = {
            0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,
            0x0B,0x0E,0x10,0x13,0x17,0x1C,0x21,0x27,0x2F,0x39,
            0x43,0x50,0x5F,0x71,0x86,0xA0,0xBE,0xE0,0xFF
        };
        for (unsigned i = 0; i < 29; ++i)
        {
            unsigned expected = (static_cast<unsigned>(curve[i]) * scaled) >> 8;
            expected += noteBase;
            if (expected > 255) expected = 255;
            assert(noteTable[i] == expected);
        }
        assert(!CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
            scaled, noteBase, noteTable, 28));

        // Exhaust every coefficient/base byte pair against the firmware
        // multiply-high, add and carry-saturation sequence.
        for (unsigned coefficient = 0; coefficient < 256; ++coefficient)
            for (unsigned base = 0; base < 256; ++base)
            {
                assert(CTX81ZDelayOperatorLevel::BuildNoteAdjustmentTable(
                    static_cast<uint8_t>(coefficient),
                    static_cast<uint8_t>(base), noteTable, 29));
                for (unsigned i = 0; i < 29; ++i)
                {
                    unsigned expected =
                        (static_cast<unsigned>(curve[i]) * coefficient) >> 8;
                    expected += base;
                    if (expected > 255) expected = 255;
                    assert(noteTable[i] == expected);
                }
            }
    }

    // A stolen allocator slot must not erase the logical source-key
    // ownership needed to match a later Note Off. Same-pitch overlaps are
    // resolved oldest-first within the MIDI part.
    {
        CTX81ZDelaySourceTracker tracker;
        CTX81ZDelaySourceTracker::TSource first = {};
        CTX81ZDelaySourceTracker::TSource second = {};
        assert(tracker.Register(60, 0, 0, 12, 0x1001u));
        assert(tracker.Register(60, 0, 0, 12, 0x1002u));
        assert(tracker.Register(60, 1, 1, 44, 0x2001u));
        assert(tracker.GetCount() == 3);
        assert(!tracker.Register(60, 0, 0, 12, 0x1002u));
        assert(!tracker.Register(128, 0, 0, 12, 0x3001u));
        assert(!tracker.Register(61, 8, 0, 12, 0x3001u));

        assert(tracker.TakeOldest(0, 60, &first));
        assert(first.AllocatorToken == 0x1001u);
        assert(first.Part == 0 && first.Instrument == 0
            && first.VoiceNumber == 12);
        // The second source is still retrievable after the first was consumed;
        // its physical slot may have been stolen without affecting this ledger.
        assert(tracker.TakeOldest(0, 60, &second));
        assert(second.AllocatorToken == 0x1002u);
        assert(tracker.TakeOldest(1, 60, &second));
        assert(second.AllocatorToken == 0x2001u);
        assert(!tracker.TakeOldest(0, 60, &second));
        assert(tracker.GetCount() == 0);

        for (unsigned i = 0; i < CTX81ZDelaySourceTracker::Capacity; ++i)
            assert(tracker.Register(static_cast<uint8_t>(i), 0, 0, 0,
                                    0x4000u + i));
        assert(tracker.GetCount() == CTX81ZDelaySourceTracker::Capacity);
        assert(!tracker.Register(70, 0, 0, 0, 0x5000u));
        assert(tracker.RemoveToken(0x4007u));
        assert(tracker.Register(70, 0, 0, 0, 0x5000u));
        tracker.Reset();
        assert(tracker.GetCount() == 0);
    }

    // Sustained keys remain owned for pedal release but are excluded
    // from subsequent physical Note Off matching of the same pitch.
    {
        CTX81ZDelaySourceTracker tracker;
        CTX81ZDelaySourceTracker::TSource source = {};
        assert(tracker.Register(64, 0, 0, 7, 0x6101u));
        assert(tracker.Register(64, 0, 0, 7, 0x6102u));
        assert(tracker.FindOldest(0, 64, &source));
        assert(source.AllocatorToken == 0x6101u && source.KeyDown);
        assert(tracker.MarkSustained(0x6101u));
        assert(tracker.FindOldest(0, 64, &source));
        assert(source.AllocatorToken == 0x6102u && source.KeyDown);
        assert(tracker.TakeOldest(0, 64, &source));
        assert(source.AllocatorToken == 0x6102u);
        assert(!tracker.FindOldest(0, 64, &source));
        assert(tracker.GetCount() == 1);
        assert(tracker.RemoveToken(0x6101u));
        assert(tracker.GetCount() == 0);
        assert(tracker.Register(65, 0, 0, 7, 0x6103u));
        assert(tracker.Register(65, 1, 1, 8, 0x6104u));
        assert(tracker.MarkSustained(0x6103u));
        assert(tracker.MarkSustained(0x6104u));
        assert(tracker.GetAt(0, &source) && source.AllocatorToken == 0x6103u
            && !source.KeyDown);
        assert(tracker.GetAt(1, &source) && source.AllocatorToken == 0x6104u
            && !source.KeyDown);
        assert(!tracker.GetAt(2, &source));
        assert(tracker.RemoveSustained(0) == 1);
        assert(tracker.GetCount() == 1);
        // Sustained entries are intentionally invisible to key-down lookup,
        // but remain available for part-scoped pedal-up cleanup.
        assert(!tracker.FindOldest(1, 65, &source));
        assert(tracker.RemoveSustained(1) == 1);
        assert(tracker.GetCount() == 0);
    }

    return 0;
}

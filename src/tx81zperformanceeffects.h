//
// tx81zperformanceeffects.h
//
// Native DX11 performance-effect runtime primitives.
// This module deliberately models voice events and part routing; it is not
// an audio-buffer delay or a host DSP effect.
//
// Copyright (C) 2026 MiniDexed TX81Z emulation contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zperformanceeffects_h
#define _tx81zperformanceeffects_h

#include <stdint.h>
#include <string.h>

// The manuals document the Pan source and range but not its exact numeric
// transfer curve. This implementation uses a linear, centred approximation.
class CTX81ZPanEffect
{
public:
    enum ESource { SourceLFO = 0, SourceVelocity = 1, SourceNote = 2 };

    static bool Calculate(unsigned source, unsigned direction, unsigned range,
                          uint8_t note, uint8_t velocity, uint8_t lfoValue,
                          uint8_t *position, unsigned rangeScalePercent = 100)
    {
        if (position == 0 || source > SourceNote || direction > 1 || range > 99
            || rangeScalePercent > 200 || note > 127 || velocity > 127)
            return false;

        unsigned value = source == SourceLFO ? lfoValue
            : source == SourceVelocity ? velocity : note;
        if (direction != 0) value = 127u - value;

        // Range 0 is fixed centre; 99 spans the full 0..127 control range.
        const int centred = static_cast<int>(value) - 64;
        unsigned effectiveRange = (range * rangeScalePercent) / 100u;
        if (effectiveRange > 99u) effectiveRange = 99u;
        int result = 64 + (centred * static_cast<int>(effectiveRange)) / 99;
        if (result < 0) result = 0;
        if (result > 127) result = 127;
        *position = static_cast<uint8_t>(result);
        return true;
    }

    // Convert the shared Pan position into the gain of one performance part.
    // Output assignment: 1=I, 2=II; 0=off and 3=I+II are not controlled by Pan.
    // This is a balance law: the centre keeps both sides at unity.
    static bool GetPartGain(unsigned outputAssign, uint8_t position,
                            uint8_t *gain)
    {
        if (gain == 0 || outputAssign > 3 || position > 127) return false;
        if (outputAssign == 1)
            *gain = static_cast<uint8_t>(position <= 64 ? 127
                : (127u * (127u - position) + 31u) / 63u);
        else if (outputAssign == 2)
            *gain = static_cast<uint8_t>(position >= 64 ? 127
                : (127u * position + 32u) / 64u);
        else
            *gain = 127;
        return true;
    }
};

// Yamaha firmware feedback-level recurrence for native Delay (F_EB28).
// Values are additive attenuation/velocity-map steps, not MIDI velocities.
// The firmware stops when the 8-bit addition carries or reaches 0x78.
class CTX81ZDelayFeedback
{
public:
    static const unsigned FeedbackLevels = 8;
    static const uint8_t StopThreshold = 0x78;

    // Reproduce F_EA0E's initial level calculation. keyMapValue is the
    // source-note entry from D_VELOCITY_MAP, already loaded into M00F1.
    // False means firmware rejects creation of the first echo.
    static bool InitializeLevel(unsigned effectLevel, uint8_t keyMapValue,
                                uint8_t *initialLevel)
    {
        if (initialLevel == 0 || effectLevel > 99) return false;
        const uint16_t product = static_cast<uint16_t>(effectLevel * 0xA5u);
        const uint16_t shifted = static_cast<uint16_t>(product << 2);
        uint8_t level = static_cast<uint8_t>(~static_cast<uint8_t>(shifted >> 8));
        level = static_cast<uint8_t>(level >> 1);
        const unsigned sum = static_cast<unsigned>(level) + keyMapValue;
        if (sum > 0xFFu || sum >= StopThreshold) return false;
        *initialLevel = static_cast<uint8_t>(sum == 0 ? 1 : sum);
        return true;
    }

    static bool Advance(uint8_t currentLevel, unsigned feedback,
                        uint8_t *nextLevel)
    {
        static const uint8_t Step[FeedbackLevels] =
            { 0xFF, 0x76, 0x3B, 0x27, 0x1D, 0x17, 0x13, 0x0E };
        if (nextLevel == 0 || feedback >= FeedbackLevels) return false;
        const unsigned sum = static_cast<unsigned>(currentLevel) + Step[feedback];
        if (sum > 0xFFu || sum >= StopThreshold) return false;
        *nextLevel = static_cast<uint8_t>(sum);
        return true;
    }
};

// Fixed-capacity pending-event scheduler for DX11's retriggered-note Delay.
// The engine separately enforces four simultaneously sounding delayed voices
// and keys off the oldest one when a fifth echo is triggered. Yamaha does not
// specify the exact feedback velocity recurrence; callers supply velocity.
// Yamaha DX11 Delay pitch progression. F_EB28 adds EF1P-24 for each
// echo and folds out-of-range results by octaves into the MIDI note range.
class CTX81ZDelayPitch
{
public:
    static bool Calculate(uint8_t sourceNote, unsigned pitch,
                          unsigned echoCount, uint8_t *result)
    {
        if (result == 0 || sourceNote > 127 || pitch > 48
            || echoCount == 0 || echoCount > 255)
            return false;

        int note = sourceNote;
        const int interval = static_cast<int>(pitch) - 24;
        for (unsigned i = 0; i < echoCount; ++i)
        {
            note += interval;
            // Firmware uses the signed result of its 8-bit subtraction.
            // Negative notes are raised by octaves; values above 127 are
            // lowered by octaves until the signed range is valid.
            while (note < 0) note += 12;
            while (note > 127) note -= 12;
        }
        *result = static_cast<uint8_t>(note);
        return true;
    }
};

class CTX81ZDelayScheduler
{
public:
    static const unsigned Capacity = 32;

    // Sequence numbers are compared modulo 2^32. With at most 32 live
    // events, their age distance is always far below the signed half-range.
    static bool IsOlderAge(uint32_t candidate, uint32_t reference)
    { return static_cast<int32_t>(candidate - reference) < 0; }

    struct TEvent
    {
        uint8_t Note;
        uint8_t Velocity;
        int8_t PitchSemitones;
        uint32_t DueMilliseconds;
        uint32_t Age;
        uint32_t Group;
    };

    CTX81ZDelayScheduler() : m_Age(0), m_Count(0)
    { memset(m_Events, 0, sizeof(m_Events)); }

    void Reset()
    { m_Age = 0; m_Count = 0; memset(m_Events, 0, sizeof(m_Events)); }

    // delayTime is the DX11 parameter 0..127 (10 ms..1280 ms).
    // pitch is the DX11 parameter 0..48 (24 semitones below..above).
    bool Schedule(uint8_t note, uint8_t velocity, unsigned delayTime,
                  unsigned pitch, uint32_t nowMilliseconds, uint32_t group,
                  unsigned tickMilliseconds = 10)
    {
        if (note > 127 || velocity > 127 || delayTime > 127 || pitch > 48
            || tickMilliseconds == 0 || tickMilliseconds > 100)
            return false;

        unsigned slot = m_Count;
        if (m_Count == Capacity)
        {
            slot = 0;
            for (unsigned i = 1; i < Capacity; ++i)
                if (IsOlderAge(m_Events[i].Age, m_Events[slot].Age)) slot = i;
        }
        else ++m_Count;

        TEvent event;
        event.Note = note;
        event.Velocity = velocity;
        event.PitchSemitones = static_cast<int8_t>(static_cast<int>(pitch) - 24);
        event.DueMilliseconds = nowMilliseconds + (delayTime + 1u) * tickMilliseconds;
        event.Age = ++m_Age;
        event.Group = group;
        m_Events[slot] = event;
        return true;
    }

    // Remove and return the oldest event whose deadline has arrived.
    bool PopDue(uint32_t nowMilliseconds, TEvent *event)
    {
        if (event == 0) return false;
        int selected = -1;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if (static_cast<int32_t>(nowMilliseconds - m_Events[i].DueMilliseconds) < 0)
                continue;
            if (selected < 0 || IsOlderAge(m_Events[i].Age, m_Events[selected].Age))
                selected = static_cast<int>(i);
        }
        if (selected < 0) return false;
        *event = m_Events[selected];
        for (unsigned i = static_cast<unsigned>(selected) + 1; i < m_Count; ++i)
            m_Events[i - 1] = m_Events[i];
        --m_Count;
        return true;
    }

    unsigned CancelGroup(uint32_t group)
    {
        unsigned removed = 0;
        for (unsigned i = 0; i < m_Count; )
        {
            if (m_Events[i].Group != group) { ++i; continue; }
            for (unsigned j = i + 1; j < m_Count; ++j)
                m_Events[j - 1] = m_Events[j];
            --m_Count;
            ++removed;
        }
        return removed;
    }

    // A source voice may have been stolen by the allocator before MIDI
    // Note Off arrives. In that case the pending native Delay event still
    // needs to be cancelled by matching the oldest queued event for the key.
    unsigned CancelOldestGroupForNote(uint8_t note)
    {
        int selected = -1;
        for (unsigned i = 0; i < m_Count; ++i)
        {
            if (m_Events[i].Note != note) continue;
            if (selected < 0 || IsOlderAge(m_Events[i].Age, m_Events[selected].Age))
                selected = static_cast<int>(i);
        }
        if (selected < 0) return 0;
        return CancelGroup(m_Events[selected].Group);
    }

    unsigned GetPendingCount() const { return m_Count; }

private:
    TEvent m_Events[Capacity];
    uint32_t m_Age;
    unsigned m_Count;
};

#endif // _tx81zperformanceeffects_h

//
// tx81zdelayrecordbank.h
//
// Four-record native DX11 Delay lifecycle model, translated from HI-bank
// F_EA0E/F_EA9B/F_EAE6/F_EB28/F_EBB1. This is a pure state machine: callers
// consume its events and perform allocator/OPZ operations separately.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelayrecordbank_h
#define _tx81zdelayrecordbank_h

#include <stdint.h>
#include <string.h>
#include "tx81zperformanceeffects.h"

class CTX81ZDelayRecordBank
{
public:
    enum { RecordCount = 4, MaxEventsPerTick = 8 };

    struct TSourceIdentity
    {
        uint8_t Part;
        uint8_t Instrument;
        uint8_t VoiceNumber;
        uint32_t AllocatorToken;
    };

    enum EEventType
    {
        EventEchoStart = 1,
        EventEchoStop,
        EventRecordZeroReplaced
    };

    struct TEvent
    {
        EEventType Type;
        uint8_t RecordIndex;
        uint8_t Note;
        uint8_t Level;
        uint8_t EchoIndex;
        uint32_t RecordId;
        TSourceIdentity Source;
    };

    struct TRecord
    {
        bool Active;
        uint8_t SourceNote;
        uint8_t Level;
        uint8_t EchoCount;
        uint8_t StopCount;
        uint8_t EchoCountdown;
        uint8_t StopCountdown;
        uint8_t DelayTicks;
        uint8_t Pitch;
        uint8_t Feedback;
        uint32_t RecordId;
        TSourceIdentity Source;
    };

    CTX81ZDelayRecordBank() : m_NextRecordId(0)
    { memset(m_Records, 0, sizeof(m_Records)); }

    void Reset()
    {
        memset(m_Records, 0, sizeof(m_Records));
        m_NextRecordId = 0;
    }

    // One record represents one source note. EchoCount starts at one because
    // the original note is already sounding; the first delayed retrigger is
    // generated when EchoCountdown expires.
    //
    // A full bank follows firmware F_EA0E: record zero is cleared/replaced,
    // rather than evicting the oldest record. The replacement event lets the
    // engine stop the corresponding selected-instrument voice before reuse.
    bool AllocateOwned(uint8_t sourceNote, uint8_t initialLevel,
                       unsigned delayTicks, unsigned pitch,
                       unsigned feedback, const TSourceIdentity &source,
                       TEvent *replacementEvent = 0)
    {
        if (sourceNote > 127 || initialLevel == 0
            || initialLevel >= CTX81ZDelayFeedback::StopThreshold
            || delayTicks == 0 || delayTicks > 255 || pitch > 48
            || feedback >= CTX81ZDelayFeedback::FeedbackLevels)
            return false;

        unsigned index = RecordCount;
        for (unsigned i = 0; i < RecordCount; ++i)
            if (!m_Records[i].Active) { index = i; break; }

        TEvent stagedEvent;
        const bool replacing = index == RecordCount;
        if (replacing)
        {
            index = 0;
            if (replacementEvent != 0)
            {
                stagedEvent.Type = EventRecordZeroReplaced;
                stagedEvent.RecordIndex = 0;
                stagedEvent.Note = m_Records[0].SourceNote;
                stagedEvent.Level = m_Records[0].Level;
                stagedEvent.EchoIndex = m_Records[0].StopCount;
                stagedEvent.RecordId = m_Records[0].RecordId;
                stagedEvent.Source = m_Records[0].Source;
            }
        }

        TRecord record;
        memset(&record, 0, sizeof(record));
        record.Active = true;
        record.SourceNote = sourceNote;
        record.Level = initialLevel;
        record.EchoCount = 1;
        record.EchoCountdown = static_cast<uint8_t>(delayTicks);
        record.DelayTicks = static_cast<uint8_t>(delayTicks);
        record.Pitch = static_cast<uint8_t>(pitch);
        record.Feedback = static_cast<uint8_t>(feedback);
        record.RecordId = ++m_NextRecordId;
        record.Source = source;
        m_Records[index] = record;
        if (replacing && replacementEvent != 0)
            *replacementEvent = stagedEvent;
        return true;
    }

    // Match the logical source, not a physical allocator slot. The token is
    // a generation supplied by the engine and must change whenever that
    // allocator slot is assigned to a different source note.
    bool NoteOffOwned(uint8_t sourceNote, const TSourceIdentity &source)
    {
        if (sourceNote > 127) return false;
        for (unsigned i = 0; i < RecordCount; ++i)
        {
            TRecord &record = m_Records[i];
            if (!record.Active || record.SourceNote != sourceNote
                || record.StopCount != 0 || !SameSource(record.Source, source))
                continue;
            record.StopCount = 1;
            record.StopCountdown = record.DelayTicks;
            return true;
        }
        return false;
    }

    // Advance one firmware EF1T tick. F_EAE6 processes the echo counter
    // before the stop counter for each record, so simultaneous deadlines
    // start the next echo before stopping its matching delayed note.
    unsigned Tick(TEvent *events, unsigned capacity)
    {
        if (events == 0 || capacity < MaxEventsPerTick) return 0;
        unsigned count = 0;
        for (unsigned i = 0; i < RecordCount; ++i)
        {
            TRecord &record = m_Records[i];
            if (!record.Active) continue;

            if (record.Level != 0)
            {
                if (record.EchoCountdown != 0) --record.EchoCountdown;
                if (record.EchoCountdown == 0)
                {
                    uint8_t note = 0;
                    if (CTX81ZDelayPitch::Calculate(record.SourceNote,
                            record.Pitch, record.EchoCount, &note))
                        AppendEvent(events, count, EventEchoStart, i, note,
                                    record.Level, record.EchoCount, record);
                    ++record.EchoCount;
                    uint8_t nextLevel = 0;
                    if (CTX81ZDelayFeedback::Advance(record.Level,
                            record.Feedback, &nextLevel))
                    {
                        record.Level = nextLevel;
                        record.EchoCountdown = record.DelayTicks;
                    }
                    else record.Level = 0;
                }
            }

            if (record.Active && record.StopCount != 0)
            {
                if (record.StopCountdown != 0) --record.StopCountdown;
                if (record.StopCountdown == 0)
                {
                    uint8_t note = 0;
                    if (CTX81ZDelayPitch::Calculate(record.SourceNote,
                            record.Pitch, record.StopCount, &note))
                        AppendEvent(events, count, EventEchoStop, i, note,
                                    record.Level, record.StopCount, record);
                    ++record.StopCount;
                    if (record.StopCount == record.EchoCount
                        && record.Level == 0)
                    {
                        memset(&record, 0, sizeof(record));
                        continue;
                    }
                    record.StopCountdown = record.DelayTicks;
                }
            }
        }
        return count;
    }

    bool GetRecord(unsigned index, TRecord *record) const
    {
        if (index >= RecordCount || record == 0) return false;
        *record = m_Records[index];
        return true;
    }

    unsigned GetActiveCount() const
    {
        unsigned count = 0;
        for (unsigned i = 0; i < RecordCount; ++i)
            if (m_Records[i].Active) ++count;
        return count;
    }

private:
    static bool SameSource(const TSourceIdentity &a,
                           const TSourceIdentity &b)
    {
        return a.Part == b.Part && a.Instrument == b.Instrument
            && a.VoiceNumber == b.VoiceNumber
            && a.AllocatorToken == b.AllocatorToken;
    }

    static void AppendEvent(TEvent *events, unsigned &count,
                            EEventType type, unsigned index, uint8_t note,
                            uint8_t level, uint8_t echoIndex,
                            const TRecord &record)
    {
        if (count >= MaxEventsPerTick) return;
        TEvent &event = events[count++];
        event.Type = type;
        event.RecordIndex = static_cast<uint8_t>(index);
        event.Note = note;
        event.Level = level;
        event.EchoIndex = echoIndex;
        event.RecordId = record.RecordId;
        event.Source = record.Source;
    }

    TRecord m_Records[RecordCount];
    uint32_t m_NextRecordId;
};

#endif // _tx81zdelayrecordbank_h

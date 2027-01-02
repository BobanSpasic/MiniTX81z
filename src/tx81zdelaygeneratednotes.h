//
// tx81zdelaygeneratednotes.h
//
// Host-side ownership model for firmware-generated Delay voices.
// Record identity, performance instrument, and M0058 note-class selector
// are deliberately independent.
//
// SPDX-License-Identifier: GPL-3.0-or-later
//
#ifndef _tx81zdelaygeneratednotes_h
#define _tx81zdelaygeneratednotes_h

#include <stdint.h>
#include <string.h>

class CTX81ZDelayGeneratedNotes
{
public:
    enum { VoiceCapacity = 32, RecordCount = 4 };

    struct TIdentity
    {
        uint8_t RecordIndex;
        uint32_t RecordGeneration;
        uint8_t PerformanceInstrument;
        uint8_t M0058Selector;
        uint8_t EchoIndex;
        uint8_t Note;
        uint32_t VoiceGeneration;
    };

    struct TEntry
    {
        TIdentity Identity;
        bool Active;
    };

    CTX81ZDelayGeneratedNotes() { Reset(); }

    void Reset()
    {
        memset(m_Entries, 0, sizeof(m_Entries));
    }

    static bool IsValidSelector(uint8_t selector)
    {
        return selector == 0x0Cu || selector == 0x14u
            || selector == 0x24u || selector == 0x44u;
    }

    static uint8_t SelectorForEchoIndex(uint8_t echoIndex)
    {
        if (echoIndex == 1u) return 0x0Cu;
        if (echoIndex == 2u) return 0x14u;
        if (echoIndex == 3u) return 0x24u;
        return echoIndex >= 4u ? 0x44u : 0u;
    }

    // Register a generated voice only after the allocator has assigned its
    // concrete voice generation. A duplicate identity is rejected.
    bool Start(const TIdentity &identity)
    {
        if (identity.RecordIndex >= RecordCount
            || identity.PerformanceInstrument >= 8
            || !IsValidSelector(identity.M0058Selector)
            || identity.M0058Selector != SelectorForEchoIndex(identity.EchoIndex)
            || identity.Note > 127
            || identity.EchoIndex == 0
            || identity.RecordGeneration == 0
            || identity.VoiceGeneration == 0
            || Find(identity) >= 0)
            return false;

        for (unsigned i = 0; i < VoiceCapacity; ++i)
        {
            if (!m_Entries[i].Active)
            {
                m_Entries[i].Identity = identity;
                m_Entries[i].Active = true;
                return true;
            }
        }
        return false;
    }

    // Exact token match prevents a delayed stop from releasing a voice
    // that has since been stolen and reallocated.
    bool Stop(const TIdentity &identity)
    {
        const int index = Find(identity);
        if (index < 0) return false;
        m_Entries[index].Active = false;
        return true;
    }

    // Resolve a firmware EchoStop without changing ownership. The caller
    // keys off the returned allocator token, then commits only after the OPZ
    // driver acknowledges the write.
    bool FindEchoToStop(uint8_t recordIndex, uint32_t recordGeneration,
                        uint8_t performanceInstrument, uint8_t selector,
                        uint8_t echoIndex, uint8_t note,
                        TIdentity *stoppedIdentity) const
    {
        if (recordIndex >= RecordCount || recordGeneration == 0
            || performanceInstrument >= 8 || !IsValidSelector(selector)
            || selector != SelectorForEchoIndex(echoIndex)
            || echoIndex == 0 || note > 127 || stoppedIdentity == 0)
            return false;
        for (unsigned i = 0; i < VoiceCapacity; ++i)
        {
            const TEntry &entry = m_Entries[i];
            const TIdentity &id = entry.Identity;
            if (entry.Active && id.RecordIndex == recordIndex
                && id.RecordGeneration == recordGeneration
                && id.PerformanceInstrument == performanceInstrument
                && id.M0058Selector == selector && id.EchoIndex == echoIndex
                && id.Note == note)
            {
                *stoppedIdentity = id;
                return true;
            }
        }
        return false;
    }

    bool CompleteStop(const TIdentity &identity)
    {
        const int index = Find(identity);
        if (index < 0) return false;
        m_Entries[index].Active = false;
        return true;
    }

    // Firmware record eviction invalidates only voices owned by that exact
    // incarnation of the record, not a newer record reusing the same index.
    unsigned StopRecord(uint8_t recordIndex, uint32_t recordGeneration)
    {
        TIdentity stopped[VoiceCapacity];
        return StopRecordOwned(recordIndex, recordGeneration,
                               stopped, VoiceCapacity);
    }

    // Snapshot the exact allocator tokens for a record eviction. This is
    // non-mutating: the engine must key off every returned voice and call
    // CompleteRecordStop only after all corresponding writes are acknowledged.
    unsigned FindRecordVoices(uint8_t recordIndex, uint32_t recordGeneration,
                              TIdentity *identities, unsigned capacity) const
    {
        if (recordIndex >= RecordCount || recordGeneration == 0
            || identities == 0) return 0;
        unsigned matches = 0;
        for (unsigned i = 0; i < VoiceCapacity; ++i)
        {
            const TEntry &entry = m_Entries[i];
            if (entry.Active && entry.Identity.RecordIndex == recordIndex
                && entry.Identity.RecordGeneration == recordGeneration)
                ++matches;
        }
        if (matches == 0 || capacity < matches) return 0;
        unsigned copied = 0;
        for (unsigned i = 0; i < VoiceCapacity; ++i)
        {
            const TEntry &entry = m_Entries[i];
            if (entry.Active && entry.Identity.RecordIndex == recordIndex
                && entry.Identity.RecordGeneration == recordGeneration)
                identities[copied++] = entry.Identity;
        }
        return copied;
    }

    // Commit the record eviction only if every token still refers to an
    // active voice. A partial or stale token list leaves the whole set intact.
    bool CompleteRecordStop(const TIdentity *identities, unsigned count)
    {
        if (identities == 0 || count == 0 || count > VoiceCapacity)
            return false;
        int indices[VoiceCapacity];
        for (unsigned i = 0; i < count; ++i)
        {
            indices[i] = Find(identities[i]);
            if (indices[i] < 0) return false;
            for (unsigned j = 0; j < i; ++j)
                if (indices[j] == indices[i]) return false;
        }
        for (unsigned i = 0; i < count; ++i)
            m_Entries[indices[i]].Active = false;
        return true;
    }

    // Compatibility convenience for pure state tests. Live engine code must
    // use FindRecordVoices/CompleteRecordStop around acknowledged OPZ writes.
    unsigned StopRecordOwned(uint8_t recordIndex, uint32_t recordGeneration,
                             TIdentity *stoppedIdentities, unsigned capacity)
    {
        const unsigned count = FindRecordVoices(recordIndex, recordGeneration,
                                                stoppedIdentities, capacity);
        if (count == 0 || !CompleteRecordStop(stoppedIdentities, count))
            return 0;
        return count;
    }

    bool IsActive(const TIdentity &identity) const
    {
        return Find(identity) >= 0;
    }

    unsigned ActiveCount() const
    {
        unsigned count = 0;
        for (unsigned i = 0; i < VoiceCapacity; ++i)
            if (m_Entries[i].Active) ++count;
        return count;
    }

private:
    int Find(const TIdentity &identity) const
    {
        for (unsigned i = 0; i < VoiceCapacity; ++i)
        {
            const TEntry &entry = m_Entries[i];
            if (entry.Active
                && entry.Identity.RecordIndex == identity.RecordIndex
                && entry.Identity.RecordGeneration == identity.RecordGeneration
                && entry.Identity.PerformanceInstrument == identity.PerformanceInstrument
                && entry.Identity.M0058Selector == identity.M0058Selector
                && entry.Identity.EchoIndex == identity.EchoIndex
                && entry.Identity.Note == identity.Note
                && entry.Identity.VoiceGeneration == identity.VoiceGeneration)
                return static_cast<int>(i);
        }
        return -1;
    }

    TEntry m_Entries[VoiceCapacity];
};

#endif

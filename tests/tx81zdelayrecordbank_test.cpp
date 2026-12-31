#include "../src/tx81zdelayrecordbank.h"
#include <assert.h>
#include <string.h>

static CTX81ZDelayRecordBank::TSourceIdentity Owner(
    uint8_t part, uint8_t instrument, uint8_t voice, uint32_t token)
{
    CTX81ZDelayRecordBank::TSourceIdentity owner =
        {part, instrument, voice, token};
    return owner;
}

int main()
{
    CTX81ZDelayRecordBank bank;
    const CTX81ZDelayRecordBank::TSourceIdentity a = Owner(0,0,12,1001);
    const CTX81ZDelayRecordBank::TSourceIdentity b = Owner(1,1,44,2001);
    assert(bank.GetActiveCount() == 0);

    // Invalid allocations are atomic and leave every record untouched.
    assert(!bank.AllocateOwned(60, 0, 2, 24, 3, a));
    assert(!bank.AllocateOwned(60, 20, 0, 24, 3, a));
    assert(bank.GetActiveCount() == 0);

    assert(bank.AllocateOwned(60, 20, 2, 30, 3, a));
    assert(bank.AllocateOwned(60, 20, 3, 24, 3, b));
    assert(bank.AllocateOwned(61, 20, 2, 24, 3, a));
    assert(bank.AllocateOwned(62, 20, 2, 24, 3, a));
    assert(bank.GetActiveCount() == 4);

    // Fifth allocation replaces firmware record zero, not the oldest by
    // arbitrary event-age sorting, and reports the displaced identity.
    CTX81ZDelayRecordBank::TEvent replaced;
    assert(bank.AllocateOwned(63, 20, 2, 24, 3, b, &replaced));
    assert(replaced.Type == CTX81ZDelayRecordBank::EventRecordZeroReplaced);
    assert(replaced.RecordIndex == 0 && replaced.Note == 60);
    assert(replaced.Source.AllocatorToken == 1001);
    assert(bank.GetActiveCount() == 4);

    // Owner matching includes generation: stale Note Off cannot stop a
    // replacement source that reused the same part/voice/note tuple.
    const CTX81ZDelayRecordBank::TSourceIdentity stale = Owner(0,0,12,999);
    assert(!bank.NoteOffOwned(63, stale));
    assert(bank.NoteOffOwned(63, b));
    assert(!bank.NoteOffOwned(63, b)); // only one stop lifecycle per record
    assert(!bank.NoteOffOwned(60, a)); // record zero was replaced

    // Echo and stop counters run independently. First echo is at delayTicks;
    // with equal deadlines firmware starts the echo before its delayed stop.
    CTX81ZDelayRecordBank::TEvent events[CTX81ZDelayRecordBank::MaxEventsPerTick];
    assert(bank.Tick(events, CTX81ZDelayRecordBank::MaxEventsPerTick) == 0);
    unsigned n = bank.Tick(events, CTX81ZDelayRecordBank::MaxEventsPerTick);
    assert(n >= 1);
    bool foundStart = false;
    bool foundStop = false;
    for (unsigned i = 0; i < n; ++i)
    {
        if (events[i].RecordId == replaced.RecordId
            && events[i].Type == CTX81ZDelayRecordBank::EventEchoStart)
            foundStart = true;
        if (events[i].RecordId == replaced.RecordId
            && events[i].Type == CTX81ZDelayRecordBank::EventEchoStop)
            foundStop = true;
    }
    assert(foundStart && foundStop);

    // Independent same-pitch owners retain separate record state.
    CTX81ZDelayRecordBank::TRecord record;
    assert(bank.GetRecord(1, &record) && record.Active);
    assert(record.Source.AllocatorToken == 2001);
    assert(bank.NoteOffOwned(60, b) == false); // no B record for source note 60
    assert(bank.NoteOffOwned(60, a)); // exact owner A still matches record one
    assert(!bank.NoteOffOwned(60, b));

    // Tick until the two released records finish all outstanding stop work.
    for (unsigned tick = 0; tick < 100; ++tick)
        bank.Tick(events, CTX81ZDelayRecordBank::MaxEventsPerTick);
    assert(bank.GetActiveCount() <= 2);

    // Reset clears all four firmware records and restarts record IDs.
    bank.Reset();
    assert(bank.GetActiveCount() == 0);
    assert(bank.AllocateOwned(64, 20, 1, 24, 7, a));
    assert(bank.GetRecord(0, &record) && record.RecordId == 1);
    return 0;
}

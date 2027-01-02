#include "../src/tx81zdelayrefreshstate.h"
#include <assert.h>
#include <string.h>

int main()
{
    CTX81ZDelayRefreshState::TState state;
    memset(&state, 0xA5, sizeof(state));
    uint8_t initial[32];
    for (unsigned i=0;i<32;++i) initial[i]=static_cast<uint8_t>(i);
    CTX81ZDelayRefreshState::Initialize(&state, 1, initial);
    assert(state.Initialized && state.NextHalf==1);
    assert(memcmp(state.DynamicTable,initial,32)==0);

    CTX81ZDelayControllerRefresh::EntryInput controller[8] = {};
    uint8_t voiceScale[32], branchFlags[8], outputBase[32];
    for(unsigned i=0;i<32;++i){voiceScale[i]=0xFF;outputBase[i]=static_cast<uint8_t>(i*3);}
    for(unsigned i=0;i<8;++i) branchFlags[i]=static_cast<uint8_t>(i&7u);

    CTX81ZDelayFirmwareRefresh::TResult result;
    memset(&result,0xCC,sizeof(result));
    assert(CTX81ZDelayRefreshState::ApplyHalf(&state,controller,voiceScale,
        branchFlags,outputBase,0,0,&result));
    assert(state.NextHalf==0);
    assert(result.WriteCount>=16 && result.OperatorWriteCount==16);
    // Half 1 updates the odd four-operator groups in each eight-entry
    // physical-slot block: indices 4..7, 12..15, 20..23, 28..31.
    // The table is interleaved by operator and physical slot, not split
    // into contiguous 16-byte halves.
    bool changed=false;
    for(unsigned i=0;i<32;++i)
    {
        const bool selected = (i % 8u) >= 4u;
        if (selected && result.DynamicTable[i] != initial[i]) changed=true;
        if (!selected) assert(result.DynamicTable[i] == initial[i]);
    }
    assert(changed);
    assert(memcmp(state.DynamicTable,result.DynamicTable,32)==0);

    // A failed half leaves both the table and half selector unchanged.
    uint8_t before[32]; memcpy(before,state.DynamicTable,32);
    CTX81ZDelayFirmwareRefresh::TResult untouched;
    memset(&untouched,0x5A,sizeof(untouched));
    CTX81ZDelayFirmwareRefresh::TResult untouchedBefore=untouched;
    assert(!CTX81ZDelayRefreshState::ApplyHalf(&state,0,voiceScale,
        branchFlags,outputBase,0,0,&untouched));
    assert(state.NextHalf==0);
    assert(memcmp(before,state.DynamicTable,32)==0);
    assert(memcmp(&untouched,&untouchedBefore,sizeof(untouched))==0);

    // The second successful half completes a full-table cycle.
    assert(CTX81ZDelayRefreshState::ApplyHalf(&state,controller,voiceScale,
        branchFlags,outputBase,0,0,&result));
    assert(state.NextHalf==1);
    assert(result.OperatorWriteCount==16);
    assert(!CTX81ZDelayRefreshState::ApplyHalf(0,controller,voiceScale,
        branchFlags,outputBase,0,0,&result));
    return 0;
}

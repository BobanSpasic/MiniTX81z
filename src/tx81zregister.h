#ifndef _tx81zregister_h
#define _tx81zregister_h
#include <stdint.h>

// Abstract write-only YM2414 register interface shared by chip backends.
class CTX81ZRegisterSink
{
public:
    virtual ~CTX81ZRegisterSink() {}
    virtual bool WriteRegister(uint8_t address, uint8_t data) = 0;
    // Optional live YM2414 LFO sample for native performance Pan. Backends
    // without an exposed LFO state may keep the default unsupported result.
    virtual bool GetLFOValue(uint8_t *value) { (void) value; return false; }
    // Atomically consume rising YM2414 timer-IRQ edges observed by this sink.
    // Backends without a hardware timer/IRQ model return false.
    virtual bool ConsumeTimerInterrupts(uint32_t *count)
    { (void) count; return false; }
};

#endif // _tx81zregister_h

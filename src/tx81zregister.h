#ifndef _tx81zregister_h
#define _tx81zregister_h
#include <stdint.h>

// Abstract write-only YM2414 register interface shared by chip backends.
class CTX81ZRegisterSink
{
public:
    virtual ~CTX81ZRegisterSink() {}
    virtual bool WriteRegister(uint8_t address, uint8_t data) = 0;
};

#endif // _tx81zregister_h

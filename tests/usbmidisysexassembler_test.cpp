#include "usbmidisysexassembler.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>

struct TCapture
{
	unsigned messages;
	unsigned realtime;
	uint8_t message[32];
	size_t length;
};

static void Capture (void *pContext, const uint8_t *pData, size_t nLength)
{
	TCapture *p = static_cast<TCapture *> (pContext);
	if (nLength == 1 && (pData[0] == 0xF8 || pData[0] == 0xFA ||
	                     pData[0] == 0xFB || pData[0] == 0xFC ||
	                     pData[0] == 0xFE || pData[0] == 0xFF))
	{
		++p->realtime;
		return;
	}
	++p->messages;
	p->length = nLength;
	assert (nLength <= sizeof p->message);
	memcpy (p->message, pData, nLength);
}

static void TestSinglePacketCompletion ()
{
	uint8_t buffer[8]; TCapture capture = {};
	CUSBMIDISysExAssembler a (buffer, sizeof buffer);
	const uint8_t packet[] = {0xF0, 0x43, 0x01, 0xF7};
	assert (a.ProcessPacket (packet, sizeof packet, Capture, &capture));
	assert (capture.messages == 1 && capture.length == sizeof packet);
	assert (memcmp (capture.message, packet, sizeof packet) == 0);
	assert (!a.IsActive() && !a.IsDiscarding());
}

static void TestMultiPacketAndRealtime ()
{
	uint8_t buffer[8]; TCapture capture = {};
	CUSBMIDISysExAssembler a (buffer, sizeof buffer);
	const uint8_t first[] = {0xF0, 0x43, 0x10};
	const uint8_t second[] = {0xF8, 0x20, 0x30, 0xF7};
	assert (a.ProcessPacket (first, sizeof first, Capture, &capture));
	assert (capture.messages == 0 && a.IsActive());
	assert (a.ProcessPacket (second, sizeof second, Capture, &capture));
	const uint8_t expected[] = {0xF0, 0x43, 0x10, 0x20, 0x30, 0xF7};
	assert (capture.messages == 1 && capture.realtime == 1);
	assert (capture.length == sizeof expected);
	assert (memcmp (capture.message, expected, sizeof expected) == 0);
}

static void TestOrdinaryPacketPassThrough ()
{
	uint8_t buffer[8]; TCapture capture = {};
	CUSBMIDISysExAssembler a (buffer, sizeof buffer);
	const uint8_t packet[] = {0x90, 60, 100};
	assert (!a.ProcessPacket (packet, sizeof packet, Capture, &capture));
	assert (capture.messages == 0);
}

static void TestExactCapacityAndOverflowRecovery ()
{
	uint8_t buffer[4]; TCapture capture = {};
	CUSBMIDISysExAssembler a (buffer, sizeof buffer);
	const uint8_t exact[] = {0xF0, 1, 2, 0xF7};
	assert (a.ProcessPacket (exact, sizeof exact, Capture, &capture));
	assert (capture.messages == 1 && capture.length == 4);

	const uint8_t tooLongA[] = {0xF0, 1, 2, 3};
	const uint8_t tooLongB[] = {4, 5};
	const uint8_t terminator[] = {0xF7};
	assert (a.ProcessPacket (tooLongA, sizeof tooLongA, Capture, &capture));
	assert (!a.IsDiscarding() && a.IsActive()); // Capacity reached, not exceeded.
	assert (a.ProcessPacket (tooLongB, sizeof tooLongB, Capture, &capture));
	assert (a.IsDiscarding() && !a.IsActive());
	assert (a.ProcessPacket (terminator, sizeof terminator, Capture, &capture));
	assert (!a.IsDiscarding() && capture.messages == 1);

	const uint8_t restart[] = {0xF0, 9, 0xF7};
	assert (a.ProcessPacket (restart, sizeof restart, Capture, &capture));
	assert (capture.messages == 2 && capture.message[0] == 0xF0 &&
	       capture.message[1] == 9 && capture.message[2] == 0xF7);
}

static void TestAbortAndRestart ()
{
	uint8_t buffer[8]; TCapture capture = {};
	CUSBMIDISysExAssembler a (buffer, sizeof buffer);
	const uint8_t partial[] = {0xF0, 1, 2};
	const uint8_t abort[] = {0x90, 60, 100};
	const uint8_t restart[] = {0xF0, 7, 0xF7};
	assert (a.ProcessPacket (partial, sizeof partial, Capture, &capture));
	assert (a.ProcessPacket (abort, sizeof abort, Capture, &capture));
	assert (!a.IsActive());
	assert (a.ProcessPacket (restart, sizeof restart, Capture, &capture));
	assert (capture.messages == 1 && capture.message[1] == 7);
}

int main ()
{
	TestSinglePacketCompletion();
	TestMultiPacketAndRealtime();
	TestOrdinaryPacketPassThrough();
	TestExactCapacityAndOverflowRecovery();
	TestAbortAndRestart();
	return 0;
}

#include "applemidisysexreassembler.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>

struct TCapture
{
	unsigned messages;
	size_t length;
	uint8_t data[32];
};

static void Capture (void *pContext, const uint8_t *pData, size_t nLength)
{
	TCapture *p = static_cast<TCapture *> (pContext);
	++p->messages;
	p->length = nLength;
	assert (nLength <= sizeof p->data);
	memcpy (p->data, pData, nLength);
}

static void TestFirstMiddleLast ()
{
	uint8_t buffer[16]; TCapture capture = {};
	CAppleMIDISysExReassembler r (buffer, sizeof buffer);
	const uint8_t first[] = {0xF0, 0x43, 0x10};
	const uint8_t middle[] = {0x20, 0x30};
	const uint8_t last[] = {0x40, 0x50};
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           first, sizeof first, Capture, &capture));
	assert (r.IsActive() && capture.messages == 0);
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Middle,
	                           middle, sizeof middle, Capture, &capture));
	assert (r.IsActive() && capture.messages == 0);
	assert (r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                          last, sizeof last, Capture, &capture));
	const uint8_t expected[] = {0xF0, 0x43, 0x10, 0x20, 0x30, 0x40, 0x50, 0xF7};
	assert (capture.messages == 1 && capture.length == sizeof expected);
	assert (memcmp (capture.data, expected, sizeof expected) == 0);
	assert (!r.IsActive() && !r.IsDiscarding());
}

static void TestCancelAndInvalidOrder ()
{
	uint8_t buffer[8]; TCapture capture = {};
	CAppleMIDISysExReassembler r (buffer, sizeof buffer);
	const uint8_t middle[] = {1, 2};
	const uint8_t first[] = {0xF0, 3};
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Middle,
	                           middle, sizeof middle, Capture, &capture));
	assert (!r.IsActive());
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           first, sizeof first, Capture, &capture));
	assert (r.IsActive());
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Cancelled,
	                           0, 0, Capture, &capture));
	assert (!r.IsActive() && !r.IsDiscarding());
	assert (capture.messages == 0);
}

static void TestFinalFragmentOverflowResets ()
{
	uint8_t buffer[4]; TCapture capture = {};
	CAppleMIDISysExReassembler r (buffer, sizeof buffer);
	const uint8_t first[] = {0xF0, 1, 2};
	const uint8_t last[] = {3, 4};
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           first, sizeof first, Capture, &capture));
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                           last, sizeof last, Capture, &capture));
	assert (!r.IsActive() && !r.IsDiscarding() && capture.messages == 0);
}

static void TestOverflowDiscardAndRestart ()
{
	uint8_t buffer[4]; TCapture capture = {};
	CAppleMIDISysExReassembler r (buffer, sizeof buffer);
	const uint8_t first[] = {0xF0, 1, 2};
	const uint8_t middle[] = {3, 4};
	const uint8_t last[] = {5};
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           first, sizeof first, Capture, &capture));
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Middle,
	                           middle, sizeof middle, Capture, &capture));
	assert (r.IsDiscarding() && !r.IsActive());
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                           last, sizeof last, Capture, &capture));
	assert (!r.IsDiscarding() && capture.messages == 0);

	const uint8_t fresh[] = {0xF0, 9};
	const uint8_t final[] = {10};
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           fresh, sizeof fresh, Capture, &capture));
	assert (r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                          final, sizeof final, Capture, &capture));
	const uint8_t expected[] = {0xF0, 9, 10, 0xF7};
	assert (capture.messages == 1 && capture.length == sizeof expected);
	assert (memcmp (capture.data, expected, sizeof expected) == 0);
}

int main ()
{
	TestFirstMiddleLast();
	TestCancelAndInvalidOrder();
	TestOverflowDiscardAndRestart();
	TestFinalFragmentOverflowResets();
	return 0;
}

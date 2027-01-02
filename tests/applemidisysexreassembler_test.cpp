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


struct TSequenceCapture
{
	unsigned messages;
	size_t lengths[2];
	uint8_t firstBytes[2];
	uint8_t lastBytes[2];
};

static void CaptureSequence (void *pContext, const uint8_t *pData, size_t nLength)
{
	TSequenceCapture *p = static_cast<TSequenceCapture *> (pContext);
	assert (p->messages < 2);
	p->lengths[p->messages] = nLength;
	p->firstBytes[p->messages] = pData[0];
	p->lastBytes[p->messages] = pData[nLength - 1];
	++p->messages;
}

static void TestBulkPackageIsMultipleIndependentSysExMessages ()
{
	// The total package exceeds the historical 4104-byte DX7 voice-dump
	// size, while each individual SysEx remains within the per-message limit.
	uint8_t buffer[4104];
	static uint8_t firstMessage[3001];
	static uint8_t secondMessage[2501];
	TSequenceCapture capture = {};
	CAppleMIDISysExReassembler r (buffer, sizeof buffer);

	firstMessage[0] = 0xF0;
	secondMessage[0] = 0xF0;
	for (size_t i = 1; i < sizeof firstMessage; ++i)
		firstMessage[i] = static_cast<uint8_t> (i & 0x7F);
	for (size_t i = 1; i < sizeof secondMessage; ++i)
		secondMessage[i] = static_cast<uint8_t> ((i + 17) & 0x7F);

	// First bulk component: e.g. a voice-bank dump.
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           firstMessage, sizeof firstMessage, CaptureSequence, &capture));
	assert (r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                          0, 0, CaptureSequence, &capture));

	// Second component: e.g. microtuning or performance data. It must be
	// delivered as a new message, not appended to the previous one.
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           secondMessage, sizeof secondMessage, CaptureSequence, &capture));
	assert (r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                          0, 0, CaptureSequence, &capture));

	assert (capture.messages == 2);
	assert (capture.lengths[0] == sizeof firstMessage + 1);
	assert (capture.lengths[1] == sizeof secondMessage + 1);
	assert (capture.lengths[0] + capture.lengths[1] > sizeof buffer);
	assert (capture.firstBytes[0] == 0xF0 && capture.lastBytes[0] == 0xF7);
	assert (capture.firstBytes[1] == 0xF0 && capture.lastBytes[1] == 0xF7);
	assert (!r.IsActive() && !r.IsDiscarding());
}

static void TestFragmentBoundaryDecoding ()
{
	CAppleMIDISysExReassembler::TSegment segment;
	const uint8_t *payload = 0;
	size_t length = 0;
	const uint8_t first[] = {0xF0, 1, 2, 0xF0, 0x90, 60};
	size_t consumed = CAppleMIDISysExReassembler::DecodeSegment (
		first, sizeof first, segment, payload, length);
	assert (consumed == 4 && segment == CAppleMIDISysExReassembler::TSegment::First);
	assert (payload == first && length == 3);

	const uint8_t middle[] = {0xF7, 3, 4, 0xF0, 0x90, 61};
	consumed = CAppleMIDISysExReassembler::DecodeSegment (
		middle, sizeof middle, segment, payload, length);
	assert (consumed == 4 && segment == CAppleMIDISysExReassembler::TSegment::Middle);
	assert (payload == middle + 1 && length == 2); // No two-byte over-read.

	const uint8_t last[] = {0xF7, 5, 6, 0xF7, 0x90, 62};
	consumed = CAppleMIDISysExReassembler::DecodeSegment (
		last, sizeof last, segment, payload, length);
	assert (consumed == 4 && segment == CAppleMIDISysExReassembler::TSegment::Last);
	assert (payload == last + 1 && length == 2);

	const uint8_t complete[] = {0xF0, 7, 0xF7};
	consumed = CAppleMIDISysExReassembler::DecodeSegment (
		complete, sizeof complete, segment, payload, length);
	assert (consumed == 3 && segment == CAppleMIDISysExReassembler::TSegment::Complete);
	assert (payload == complete && length == sizeof complete);

	const uint8_t cancel[] = {0xF7, 0xF4};
	consumed = CAppleMIDISysExReassembler::DecodeSegment (
		cancel, sizeof cancel, segment, payload, length);
	assert (consumed == 2 && segment == CAppleMIDISysExReassembler::TSegment::Cancelled);
	assert (length == 0);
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

static void TestExactCapacity ()
{
	uint8_t buffer[4]; TCapture capture = {};
	CAppleMIDISysExReassembler r (buffer, sizeof buffer);
	const uint8_t first[] = {0xF0, 1};
	const uint8_t last[] = {2};
	assert (!r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::First,
	                           first, sizeof first, Capture, &capture));
	assert (r.ProcessSegment (CAppleMIDISysExReassembler::TSegment::Last,
	                          last, sizeof last, Capture, &capture));
	const uint8_t expected[] = {0xF0, 1, 2, 0xF7};
	assert (capture.messages == 1 && capture.length == sizeof expected);
	assert (memcmp (capture.data, expected, sizeof expected) == 0);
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
	TestFragmentBoundaryDecoding();
	TestBulkPackageIsMultipleIndependentSysExMessages();
	TestFirstMiddleLast();
	TestCancelAndInvalidOrder();
	TestOverflowDiscardAndRestart();
	TestFinalFragmentOverflowResets();
	TestExactCapacity();
	return 0;
}

#include "applemidirtpmidicommandlist.h"
#include <assert.h>
#include <string.h>

struct Capture : CAppleMIDIRTPMIDICommandList::THandler
{
 unsigned count; unsigned sysexCount; unsigned fragments;
 uint8_t messages[8][8]; size_t lengths[8];
 Capture() : count(0), sysexCount(0), fragments(0) {}
 void OnMIDIData(const uint8_t *p, size_t n) override
 {
  assert(count < 8 && n <= sizeof messages[0]);
  memcpy(messages[count], p, n); lengths[count++] = n;
  if (n >= 2 && p[0] == 0xF0 && p[n-1] == 0xF7) ++sysexCount;
 }
 void OnSysExFragment(CAppleMIDISysExReassembler::TSegment,
                      const uint8_t *, size_t) override { ++fragments; }
};

static void TestTwoSysExMessagesInOneCommandList()
{
 // RTP-MIDI command-list header: 10 command bytes, no delta-time flag.
 const uint8_t packet[] = {0x0C, 0xF0, 0x43, 0xF7, 0x00, 0xF0, 0x7E, 0x01, 0xF7,
                           0x00, 0x90, 60, 100};
 Capture c;
 assert(CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
 assert(c.count == 3 && c.sysexCount == 2 && c.fragments == 0);
 const uint8_t first[] = {0xF0, 0x43, 0xF7};
 const uint8_t second[] = {0xF0, 0x7E, 0x01, 0xF7};
 assert(c.lengths[0] == sizeof first && memcmp(c.messages[0], first, sizeof first) == 0);
 assert(c.lengths[1] == sizeof second && memcmp(c.messages[1], second, sizeof second) == 0);
 assert(c.messages[2][0] == 0x90 && c.lengths[2] == 3);
}

static void TestRunningStatusRestoresStatusByte()
{
 const uint8_t packet[] = {0x06, 0x90, 60, 100, 0x00, 61, 110};
 Capture c;
 assert(CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
 assert(c.count == 2);
 assert(c.lengths[1] == 3 && c.messages[1][0] == 0x90);
 assert(c.messages[1][1] == 61 && c.messages[1][2] == 110);
}

static void TestRejectTruncatedCommand()
{
 const uint8_t packet[] = {0x02, 0x90, 60};
 Capture c;
 assert(!CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
}


static void TestRunningStatusTransitionsAndRealtime()
{
  const uint8_t packet[] = {
      0x80, 0x12,
      0x90, 60, 100, 0x00, 61, 110,
      0x00, 0x91, 62, 120, 0x00, 63, 121,
      0x00, 0xF8, 0x00, 64, 122
  };
  Capture c;
  assert(CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
  assert(c.count == 6);
  assert(c.messages[0][0] == 0x90);
  assert(c.messages[1][0] == 0x90 && c.messages[1][1] == 61);
  assert(c.messages[2][0] == 0x91 && c.messages[2][1] == 62);
  assert(c.messages[3][0] == 0x91 && c.messages[3][1] == 63);
  assert(c.messages[4][0] == 0xF8 && c.lengths[4] == 1);
  assert(c.messages[5][0] == 0x91 && c.messages[5][1] == 64);
}

static void TestSystemCommonClearsRunningStatus()
{
  const uint8_t packet[] = {0x09, 0x90, 60, 100, 0x00, 0xF1, 1, 0x00, 61, 110};
  Capture c;
  assert(!CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
}

static void TestRejectStatusBytesInsideChannelData()
{
  const uint8_t packet[] = {0x03, 0x90, 60, 0xF8};
  Capture c;
  assert(!CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
}

static void TestRejectStatusBytesInsideSystemCommonData()
{
  const uint8_t packet[] = {0x02, 0xF1, 0x90};
  Capture c;
  assert(!CAppleMIDIRTPMIDICommandList::Parse(packet, sizeof packet, &c));
}

int main()
{
 TestTwoSysExMessagesInOneCommandList();
 TestRunningStatusRestoresStatusByte();
 TestRejectTruncatedCommand();
 TestRunningStatusTransitionsAndRealtime();
 TestSystemCommonClearsRunningStatus();
 TestRejectStatusBytesInsideChannelData();
 TestRejectStatusBytesInsideSystemCommonData();
 return 0;
}

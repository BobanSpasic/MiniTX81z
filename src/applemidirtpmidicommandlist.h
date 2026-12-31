//
// applemidirtpmidicommandlist.h
//
// Standalone, bounds-checked RFC 6295 MIDI command-list decoder.
//
#ifndef _applemidirtpmidicommandlist_h
#define _applemidirtpmidicommandlist_h

#include <stddef.h>
#include <stdint.h>
#include "applemidisysexreassembler.h"

class CAppleMIDIRTPMIDICommandList
{
public:
 class THandler
 {
 public:
  virtual ~THandler() {}
  virtual void OnMIDIData(const uint8_t *pData, size_t nSize) = 0;
  virtual void OnSysExFragment(CAppleMIDISysExReassembler::TSegment Segment,
                               const uint8_t *pData, size_t nSize) = 0;
 };

 static bool Parse(const uint8_t *pBuffer, size_t nSize, THandler *pHandler)
 {
  if (pBuffer == 0 || pHandler == 0 || nSize < 2) return false;
  size_t nRemaining = nSize - 1;
  const uint8_t *pCommands = pBuffer + 1;
  const uint8_t nHeader = pBuffer[0];
  size_t nLength = nHeader & 0x0F;
  if (nHeader & 0x80)
  {
   if (nRemaining == 0) return false;
   nLength = (nLength << 8) | pCommands[0];
   ++pCommands; --nRemaining;
  }
  if (nLength > nRemaining) return false;
  uint8_t nRunningStatus = 0;
  size_t nProcessed = 0;
  while (nLength)
  {
   if (nProcessed || (nHeader & 0x20))
   {
    const size_t nDelta = ParseDelta(pCommands, nLength);
    if (nDelta == 0) return false;
    pCommands += nDelta; nLength -= nDelta;
   }
   if (nLength)
   {
    const size_t nParsed = ParseCommand(pCommands, nLength, nRunningStatus, pHandler);
    if (nParsed == 0 || nParsed > nLength) return false;
    pCommands += nParsed; nLength -= nParsed; ++nProcessed;
   }
  }
  return true;
 }

private:
 static size_t ParseDelta(const uint8_t *p, size_t n)
 {
  size_t used = 0;
  while (used < 4 && used < n)
   if ((p[used++] & 0x80) == 0) return used;
  return 0;
 }

 static size_t ParseCommand(const uint8_t *p, size_t n, uint8_t &running,
                            THandler *handler)
 {
  if (!n) return 0;
  uint8_t status = p[0];
  if (status >= 0xF8)
  {
   if (status != 0xF9 && status != 0xFD) handler->OnMIDIData(p, 1);
   return 1;
  }
  size_t prefix = 0;
  bool usedRunning = false;
  if (status & 0x80)
  {
   if (status < 0xF0) running = status; else running = 0;
   prefix = 1;
  }
  else
  {
   if (!running) return 0;
   status = running;
   usedRunning = true;
  }

  if (status < 0xF0)
  {
   size_t dataBytes = 0;
   switch (status & 0xF0)
   {
    case 0x80: case 0x90: case 0xA0: case 0xB0: case 0xE0: dataBytes = 2; break;
    case 0xC0: case 0xD0: dataBytes = 1; break;
    default: return 0;
   }
   const size_t total = prefix + dataBytes;
   if (total > n) return 0;
   const size_t dataOffset = usedRunning ? 0 : 1;
   for (size_t i = 0; i < dataBytes; ++i)
    if (p[dataOffset + i] & 0x80) return 0;
   if (usedRunning)
   {
    uint8_t message[3];
    message[0] = status;
    for (size_t i = 0; i < dataBytes; ++i) message[i + 1] = p[i];
    handler->OnMIDIData(message, dataBytes + 1);
   }
   else handler->OnMIDIData(p, total);
   return total;
  }

  if (status == 0xF0 || status == 0xF7)
  {
   CAppleMIDISysExReassembler::TSegment segment;
   const uint8_t *payload = 0; size_t payloadLength = 0;
   const size_t consumed = CAppleMIDISysExReassembler::DecodeSegment(
       p, n, segment, payload, payloadLength);
   if (!consumed) return 0;
   switch (segment)
   {
    case CAppleMIDISysExReassembler::TSegment::Complete:
     handler->OnMIDIData(payload, payloadLength); break;
    case CAppleMIDISysExReassembler::TSegment::First:
    case CAppleMIDISysExReassembler::TSegment::Middle:
    case CAppleMIDISysExReassembler::TSegment::Last:
    case CAppleMIDISysExReassembler::TSegment::Cancelled:
    case CAppleMIDISysExReassembler::TSegment::Invalid:
     handler->OnSysExFragment(segment, payload, payloadLength); break;
   }
   return consumed;
  }

  size_t dataBytes = 0;
  switch (status)
  {
   case 0xF1: case 0xF3: dataBytes = 1; break;
   case 0xF2: dataBytes = 2; break;
   case 0xF6: dataBytes = 0; break;
   default: return 0;
  }
  const size_t total = prefix + dataBytes;
  if (total > n) return 0;
  for (size_t i = 0; i < dataBytes; ++i)
   if (p[prefix + i] & 0x80) return 0;
  handler->OnMIDIData(p, total);
  return total;
 }
};

#endif

//
// applemidisysexreassembler.h
//
// Bounded reassembly of RFC 6295 segmented RTP-MIDI SysEx messages.
//
#ifndef _applemidisysexreassembler_h
#define _applemidisysexreassembler_h

#include <stddef.h>
#include <stdint.h>

class CAppleMIDISysExReassembler
{
public:
	enum class TSegment
	{
		First,
		Middle,
		Last,
		Cancelled,
		Complete,
		Invalid
	};

	typedef void (*TMessageHandler) (void *pContext, const uint8_t *pMessage, size_t nLength);

	// Decode one RTP-MIDI SysEx segment. Delimiter bytes are excluded from
	// fragment payloads; Complete retains the full F0...F7 MIDI message.
	static size_t DecodeSegment (const uint8_t *pData, size_t nSize,
	                             TSegment &segment, const uint8_t *&pPayload,
	                             size_t &nPayloadLength)
	{
		pPayload = pData;
		nPayloadLength = 0;
		if (pData == 0 || nSize == 0)
		{
			segment = TSegment::Invalid;
			return 0;
		}

		size_t nParsed = 1;
		uint8_t tail = 0;
		while (nParsed < nSize && tail != 0xF0 && tail != 0xF7 && tail != 0xF4)
			tail = pData[nParsed++];

		if (pData[0] == 0xF0 && tail == 0xF0)
		{
			segment = TSegment::First;
			nPayloadLength = nParsed - 1;
		}
		else if (pData[0] == 0xF7 && tail == 0xF0 && nParsed >= 2)
		{
			segment = TSegment::Middle;
			pPayload = pData + 1;
			nPayloadLength = nParsed - 2;
		}
		else if (pData[0] == 0xF7 && tail == 0xF7 && nParsed >= 2)
		{
			segment = TSegment::Last;
			pPayload = pData + 1;
			nPayloadLength = nParsed - 2;
		}
		else if (pData[0] == 0xF7 && tail == 0xF4)
		{
			segment = TSegment::Cancelled;
		}
		else if (pData[0] == 0xF0 && tail == 0xF7)
		{
			segment = TSegment::Complete;
			nPayloadLength = nParsed;
		}
		else
		{
			segment = TSegment::Invalid;
		}

		return nParsed;
	}

	CAppleMIDISysExReassembler (uint8_t *pBuffer, size_t nCapacity)
	: m_pBuffer (pBuffer), m_nCapacity (nCapacity), m_nLength (0), m_bDiscard (false)
	{
	}

	void Reset (void)
	{
		m_nLength = 0;
		m_bDiscard = false;
	}

	bool IsActive (void) const { return m_nLength != 0; }
	bool IsDiscarding (void) const { return m_bDiscard; }

	// Fragment payloads exclude RTP-MIDI's segment delimiters. The reassembler
	// supplies the initial F0 and final F7 framing bytes itself.
	bool ProcessSegment (TSegment segment, const uint8_t *pData, size_t nLength,
	                     TMessageHandler pHandler, void *pContext)
	{
		if (segment == TSegment::Cancelled)
		{
			Reset();
			return false;
		}

		if (segment == TSegment::First)
		{
			Reset();
			if (pData == 0 || nLength == 0 || pData[0] != 0xF0)
				return false;
			if (!Append (pData, nLength))
			{
				m_nLength = 0;
				m_bDiscard = true;
				return false;
			}
			return false;
		}

		if (m_bDiscard)
		{
			if (segment == TSegment::Last)
				Reset();
			return false;
		}

		if (m_nLength == 0 || (nLength != 0 && pData == 0))
			return false;

		if (!Append (pData, nLength))
		{
			m_nLength = 0;
			m_bDiscard = segment != TSegment::Last;
			return false;
		}

		if (segment != TSegment::Last)
			return false;

		const uint8_t end = 0xF7;
		if (!Append (&end, 1))
		{
			m_nLength = 0;
			return false;
		}

		if (pHandler != 0)
			pHandler (pContext, m_pBuffer, m_nLength);
		m_nLength = 0;
		return true;
	}

private:
	bool Append (const uint8_t *pData, size_t nLength)
	{
		if (nLength > m_nCapacity - m_nLength)
			return false;
		for (size_t i = 0; i < nLength; ++i)
			m_pBuffer[m_nLength + i] = pData[i];
		m_nLength += nLength;
		return true;
	}

private:
	uint8_t *m_pBuffer;
	size_t m_nCapacity;
	size_t m_nLength;
	bool m_bDiscard;
};

#endif

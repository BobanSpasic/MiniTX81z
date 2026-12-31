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
		Cancelled
	};

	typedef void (*TMessageHandler) (void *pContext, const uint8_t *pMessage, size_t nLength);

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

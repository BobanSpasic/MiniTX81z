//
// usbmidisysexassembler.h
//
// Bounded, Circle-independent USB MIDI SysEx byte assembler.
//
#ifndef _usbmidisysexassembler_h
#define _usbmidisysexassembler_h

#include <stddef.h>
#include <stdint.h>

class CUSBMIDISysExAssembler
{
public:
	typedef void (*TMessageHandler) (void *pContext, const uint8_t *pMessage, size_t nLength);

	CUSBMIDISysExAssembler (uint8_t *pBuffer, size_t nCapacity)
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

	// Returns true when this packet belongs to a SysEx stream and was consumed.
	// Realtime bytes are delivered independently, including during SysEx.
	bool ProcessPacket (const uint8_t *pPacket, size_t nLength,
	                    TMessageHandler pHandler, void *pContext)
	{
		if (pPacket == 0 || nLength == 0)
			return false;

		if (m_nLength == 0 && !m_bDiscard && pPacket[0] != 0xF0)
			return false;

		for (size_t i = 0; i < nLength; ++i)
		{
			const uint8_t byte = pPacket[i];

			if (IsRealtime (byte))
			{
				if (pHandler != 0)
					pHandler (pContext, &pPacket[i], 1);
				continue;
			}

			if (m_bDiscard)
			{
				if (byte == 0xF0)
				{
					m_bDiscard = false;
					m_nLength = 0;
				}
				else
				{
					if (byte == 0xF7)
						m_bDiscard = false;
					continue;
				}
			}

			if (byte == 0xF0)
			{
				m_nLength = 0;
				if (!Append (byte))
				{
					m_bDiscard = true;
					continue;
				}
				continue;
			}

			if (m_nLength == 0)
				continue;

			if (byte == 0xF7)
			{
				if (!Append (byte))
				{
					m_nLength = 0;
					m_bDiscard = false;
					continue;
				}
				if (pHandler != 0)
					pHandler (pContext, m_pBuffer, m_nLength);
				m_nLength = 0;
				continue;
			}

			if (byte & 0x80)
			{
				m_nLength = 0;
				continue;
			}

			if (!Append (byte))
			{
				m_nLength = 0;
				m_bDiscard = true;
			}
		}

		return true;
	}

private:
	static bool IsRealtime (uint8_t byte)
	{
		return byte == 0xF8 || byte == 0xFA || byte == 0xFB ||
		       byte == 0xFC || byte == 0xFE || byte == 0xFF;
	}

	bool Append (uint8_t byte)
	{
		if (m_pBuffer == 0 || m_nLength >= m_nCapacity)
			return false;
		m_pBuffer[m_nLength++] = byte;
		return true;
	}

private:
	uint8_t *m_pBuffer;
	size_t m_nCapacity;
	size_t m_nLength;
	bool m_bDiscard;
};

#endif

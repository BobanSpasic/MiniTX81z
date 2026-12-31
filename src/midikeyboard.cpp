//
// midikeyboard.cpp
//
// MiniDexed - Dexed FM synthesizer for bare metal Raspberry Pi
// Copyright (C) 2022  The MiniDexed Team
//
// Original author of this class:
//	R. Stange <rsta2@o2online.de>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.
//
#include "midikeyboard.h"
#include <circle/devicenameservice.h>
#include <cstring>
#include <assert.h>

CMIDIKeyboard::CMIDIKeyboard (CMiniDexed *pSynthesizer, CConfig *pConfig, CUserInterface *pUI, unsigned nInstance)
:	CMIDIDevice (pSynthesizer, pConfig, pUI),
	m_nSysExIdx (0),
	m_bDiscardSysEx (false),
	m_nInstance (nInstance),
	m_pMIDIDevice (0)
{
	m_DeviceName.Format ("umidi%u", nInstance+1);

	AddDevice (m_DeviceName);
}

CMIDIKeyboard::~CMIDIKeyboard (void)
{
}

void CMIDIKeyboard::Process (boolean bPlugAndPlayUpdated)
{
	while (!m_SendQueue.empty ())
	{
		TSendQueueEntry Entry = m_SendQueue.front ();
		m_SendQueue.pop ();

		if (m_pMIDIDevice)
		{
			m_pMIDIDevice->SendPlainMIDI (Entry.nCable, Entry.pMessage, Entry.nLength);
		}

		delete [] Entry.pMessage;
	}

	if (!bPlugAndPlayUpdated)
	{
		return;
	}

	if (m_pMIDIDevice == 0)
	{
		m_pMIDIDevice =
			(CUSBMIDIDevice *) CDeviceNameService::Get ()->GetDevice (m_DeviceName, FALSE);
		if (m_pMIDIDevice != 0)
		{
			m_pMIDIDevice->RegisterPacketHandler (MIDIPacketHandler, this);

			m_pMIDIDevice->RegisterRemovedHandler (DeviceRemovedHandler, this);
		}
	}
}

void CMIDIKeyboard::Send (const u8 *pMessage, size_t nLength, unsigned nCable)
{
	TSendQueueEntry Entry;
	Entry.pMessage = new u8[nLength];
	Entry.nLength = nLength;
	Entry.nCable = nCable;

	memcpy (Entry.pMessage, pMessage, nLength);

	m_SendQueue.push (Entry);
}

// Most packets will be passed straight onto the main MIDI message handler
// but SysEx messages are multiple USB packets and so will need building up
// before parsing.
void CMIDIKeyboard::USBMIDIMessageHandler (u8 *pPacket, unsigned nLength, unsigned nCable, unsigned nDevice)
{
	assert (nDevice == m_nInstance + 1);

	if (nLength == 0)
		return;

	// Ordinary USB-MIDI event packets can be forwarded intact. SysEx packets
	// are assembled byte-by-byte because one SysEx may span many USB events.
	if (m_nSysExIdx == 0 && !m_bDiscardSysEx && pPacket[0] != 0xF0)
	{
		MIDIMessageHandler (pPacket, nLength, nCable);
		return;
	}

	for (unsigned i = 0; i < nLength; ++i)
	{
		const u8 byte = pPacket[i];

		// System Real-Time bytes are independent of the current SysEx stream.
		if (byte == 0xF8 || byte == 0xFA || byte == 0xFB ||
		    byte == 0xFC || byte == 0xFE || byte == 0xFF)
		{
			MIDIMessageHandler (&pPacket[i], 1, nCable);
			continue;
		}

		if (m_bDiscardSysEx)
		{
			if (byte == 0xF0)
			{
				// A fresh start resynchronizes after an oversized or abandoned dump.
				m_bDiscardSysEx = false;
				m_nSysExIdx = 0;
			}
			else
			{
				if (byte == 0xF7)
					m_bDiscardSysEx = false;
				continue;
			}
		}

		if (byte == 0xF0)
		{
			// Restart if a new SysEx start arrives before the previous one ends.
			m_nSysExIdx = 0;
			m_SysEx[m_nSysExIdx++] = byte;
			continue;
		}

		if (m_nSysExIdx == 0)
			continue;

		if (byte == 0xF7)
		{
			if (m_nSysExIdx >= USB_SYSEX_BUFFER_SIZE)
			{
				m_nSysExIdx = 0;
				m_bDiscardSysEx = false;
				continue;
			}

			m_SysEx[m_nSysExIdx++] = byte;
			MIDIMessageHandler (m_SysEx, m_nSysExIdx, nCable);
			m_nSysExIdx = 0;
			continue;
		}

		if (byte & 0x80)
		{
			// A non-realtime status other than F7 aborts the partial SysEx.
			m_nSysExIdx = 0;
			continue;
		}

		if (m_nSysExIdx >= USB_SYSEX_BUFFER_SIZE)
		{
			m_nSysExIdx = 0;
			m_bDiscardSysEx = true;
			continue;
		}

		m_SysEx[m_nSysExIdx++] = byte;
	}
}

void CMIDIKeyboard::MIDIPacketHandler (unsigned nCable, u8 *pPacket, unsigned nLength, unsigned nDevice, void *pParam)
{
	CMIDIKeyboard *pThis = static_cast<CMIDIKeyboard *> (pParam);
	assert (pThis != 0);

	pThis->USBMIDIMessageHandler (pPacket, nLength, nCable, nDevice);
}

void CMIDIKeyboard::DeviceRemovedHandler (CDevice *pDevice, void *pContext)
{
	CMIDIKeyboard *pThis = static_cast<CMIDIKeyboard *> (pContext);
	assert (pThis != 0);

	pThis->m_pMIDIDevice = 0;
}

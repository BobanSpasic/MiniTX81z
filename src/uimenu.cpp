//
// uimenu.cpp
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
#include "uimenu.h"
#include "minidexed.h"
#include "mididevice.h"
#include "userinterface.h"
#include "config.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <circle/sysconfig.h>
#include <assert.h>
#include <cstddef>

using namespace std;
LOGMODULE ("uimenu");

const CUIMenu::TMenuItem CUIMenu::s_MenuRoot[] =
{
	{"MiniTX81z", MenuHandler, s_MainMenu},
	{0}
};

// Part menu ordering is used by the part shortcut handler.
const CUIMenu::TMenuItem CUIMenu::s_MainMenu[] =
{
	{"TX81Z 1",	MenuHandler,	s_TGMenu, 0},
#ifdef ARM_ALLOW_MULTI_CORE
	{"TX81Z 2",		MenuHandler,	s_TGMenu, 1},
	{"TX81Z 3",		MenuHandler,	s_TGMenu, 2},
	{"TX81Z 4",		MenuHandler,	s_TGMenu, 3},
	{"TX81Z 5",		MenuHandler,	s_TGMenu, 4},
	{"TX81Z 6",		MenuHandler,	s_TGMenu, 5},
	{"TX81Z 7",		MenuHandler,	s_TGMenu, 6},
	{"TX81Z 8",		MenuHandler,	s_TGMenu, 7},
#if (RASPPI==4 || RASPPI==5)
	{"TX81Z 9",		MenuHandler,	s_TGMenu, 8},
	{"TX81Z 10",	MenuHandler,	s_TGMenu, 9},
	{"TX81Z 11",	MenuHandler,	s_TGMenu, 10},
	{"TX81Z 12",	MenuHandler,	s_TGMenu, 11},
	{"TX81Z 13",	MenuHandler,	s_TGMenu, 12},
	{"TX81Z 14",	MenuHandler,	s_TGMenu, 13},
	{"TX81Z 15",	MenuHandler,	s_TGMenu, 14},
	{"TX81Z 16",	MenuHandler,	s_TGMenu, 15},
#endif
#endif
	{"Audio Effects",	MenuHandler,	s_EffectsMenu},
	{"Master Volume", EditMasterVolume, 0, 0},
	{"Performance Setup",	MenuHandler, s_PerformanceMenu}, 
	{0}
};

const CUIMenu::TMenuItem CUIMenu::s_TGMenu[] =
{
	{"Volume",	EditTGParameter,	0,	CMiniDexed::TGParameterVolume},
#ifdef ARM_ALLOW_MULTI_CORE
	{"Pan",		EditTGParameter,	0,	CMiniDexed::TGParameterPan},
	{"Reverb Send",	EditTGParameter,	0,	CMiniDexed::TGParameterReverbSend},
#endif
	{"Detune",	EditTGParameter,	0,	CMiniDexed::TGParameterMasterTune},
	{"Pitch Bend",	MenuHandler,		s_EditPitchBendMenu},
	{"Portamento",	MenuHandler,		s_EditPortamentoMenu},
	{"Mono Mode",	EditTGParameter,	0,	CMiniDexed::TGParameterMonoMode},
	{"MIDI Controllers",	MenuHandler,		s_ModulationMenu},
	{"MIDI Channel",	EditTGParameter,	0,	CMiniDexed::TGParameterMIDIChannel},
	{"MIDI System", MenuHandler, s_TXSystemMenu},
	{"Performance Parts", MenuHandler, s_TXPartSelectMenu},
	{"Performance Globals", MenuHandler, s_TXGlobalMenu},
	{0}
};

const CUIMenu::TMenuItem CUIMenu::s_TXSystemMenu[] =
{
    {"Cont. Change", EditTXSystemParameter, 0, 0},
    {"Pitch Bend", EditTXSystemParameter, 0, 1},
    {"A.Touch -> BC", EditTXSystemParameter, 0, 2},
    {"Note Switch", EditTXSystemParameter, 0, 3},
    {"Exclusive", EditTXSystemParameter, 0, 4},
    {"Basic Rcv Ch", EditTXSystemParameter, 0, 5},
    {"Transmit Ch", EditTXSystemParameter, 0, 6},
    {"Prog Change", EditTXSystemParameter, 0, 7},
    {0}
};

const CUIMenu::TMenuItem CUIMenu::s_EffectsMenu[] =
{
#ifdef ARM_ALLOW_MULTI_CORE
	{"Reverb",	MenuHandler,		s_ReverbMenu},
#endif
	{0}
};

const CUIMenu::TMenuItem CUIMenu::s_EditPitchBendMenu[] =
{
	{"Bend Range",	EditTGParameter2,	0,	CMiniDexed::TGParameterPitchBendRange},
	{"Bend Step",		EditTGParameter2,	0,	CMiniDexed::TGParameterPitchBendStep},
	{0}
};

const CUIMenu::TMenuItem CUIMenu::s_EditPortamentoMenu[] =
{
	{"Mode",		EditTGParameter2,	0,	CMiniDexed::TGParameterPortamentoMode},
	{"Glissando",		EditTGParameter2,	0,	CMiniDexed::TGParameterPortamentoGlissando},
	{"Time",		EditTGParameter2,	0,	CMiniDexed::TGParameterPortamentoTime},
	{0}
};

const CUIMenu::TMenuItem CUIMenu::s_ModulationMenu[] =
{
	{"Mod Wheel",		MenuHandler,	s_ModulationMenuParameters,	CMiniDexed::TGParameterMWRange},
	{"Foot Control",	MenuHandler,	s_ModulationMenuParameters,	CMiniDexed::TGParameterFCRange},
	{"Breath Control",	MenuHandler,	s_ModulationMenuParameters,	CMiniDexed::TGParameterBCRange},
	{"Aftertouch",	MenuHandler,	s_ModulationMenuParameters,	CMiniDexed::TGParameterATRange},
	{0}
};

const CUIMenu::TMenuItem CUIMenu::s_ModulationMenuParameters[] =
{
	{"Range",		EditTGParameterModulation,	0, 0},
	{"Pitch",		EditTGParameterModulation,	0, 1},
	{"Amplitude",	EditTGParameterModulation,	0, 2},
	{"EG Bias",		EditTGParameterModulation,	0, 3},
	{0}
};

#ifdef ARM_ALLOW_MULTI_CORE

const CUIMenu::TMenuItem CUIMenu::s_ReverbMenu[] =
{
	{"Enable",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbEnable},
	{"Size",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbSize},
	{"High damp",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbHighDamp},
	{"Low damp",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbLowDamp},
	{"Low pass",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbLowPass},
	{"Diffusion",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbDiffusion},
	{"Level",	EditGlobalParameter,	0,	CMiniDexed::ParameterReverbLevel},
	{0}
};

#endif

const CUIMenu::TMenuItem CUIMenu::s_TXPartSelectMenu[] =
{
    {"Part 1", MenuHandler, s_TXPartMenu, 0},
    {"Part 2", MenuHandler, s_TXPartMenu, 1},
    {"Part 3", MenuHandler, s_TXPartMenu, 2},
    {"Part 4", MenuHandler, s_TXPartMenu, 3},
    {"Part 5", MenuHandler, s_TXPartMenu, 4},
    {"Part 6", MenuHandler, s_TXPartMenu, 5},
    {"Part 7", MenuHandler, s_TXPartMenu, 6},
    {"Part 8", MenuHandler, s_TXPartMenu, 7},
    {0}
};

const CUIMenu::TMenuItem CUIMenu::s_TXPartMenu[] =
{
    {"Max Notes", EditTXPartParameter, 0, 0},
    {"Voice Bank", EditTXPartParameter, 0, 1},
    {"Voice Number", EditTXPartParameter, 0, 2},
    {"Receive Channel", EditTXPartParameter, 0, 3},
    {"Low Note", EditTXPartParameter, 0, 4},
    {"High Note", EditTXPartParameter, 0, 5},
    {"Detune", EditTXPartParameter, 0, 6},
    {"Note Shift", EditTXPartParameter, 0, 7},
    {"Volume", EditTXPartParameter, 0, 8},
    {"Output Assign", EditTXPartParameter, 0, 9},
    {"LFO Select", EditTXPartParameter, 0, 10},
    {"Micro Tune", EditTXPartParameter, 0, 11},
    {"Voice Edit", MenuHandler, s_TXVoiceMenu},
    {0}
};

const CUIMenu::TMenuItem CUIMenu::s_TXVoiceMenu[]={{"Operator 1",MenuHandler,s_TXOperatorMenu,0},{"Operator 2",MenuHandler,s_TXOperatorMenu,1},{"Operator 3",MenuHandler,s_TXOperatorMenu,2},{"Operator 4",MenuHandler,s_TXOperatorMenu,3},{"Global Parameters",MenuHandler,s_TXVoiceGlobalMenu},{"Name 1",EditTXVoiceName,0,0},{"Name 2",EditTXVoiceName,0,1},{"Name 3",EditTXVoiceName,0,2},{"Name 4",EditTXVoiceName,0,3},{"Name 5",EditTXVoiceName,0,4},{"Name 6",EditTXVoiceName,0,5},{"Name 7",EditTXVoiceName,0,6},{"Name 8",EditTXVoiceName,0,7},{"Name 9",EditTXVoiceName,0,8},{"Name 10",EditTXVoiceName,0,9},{0}};
const CUIMenu::TMenuItem CUIMenu::s_TXOperatorMenu[]={{"Operator On/Off",EditTXVoiceOperatorEnable,0,0},{"Attack Rate",EditTXVoiceOperatorParameter,0,0},{"Decay 1 Rate",EditTXVoiceOperatorParameter,0,1},{"Decay 2 Rate",EditTXVoiceOperatorParameter,0,2},{"Release Rate",EditTXVoiceOperatorParameter,0,3},{"Decay 1 Level",EditTXVoiceOperatorParameter,0,4},{"Level Scaling",EditTXVoiceOperatorParameter,0,5},{"AM Enable",EditTXVoiceOperatorParameter,0,6},{"EG Bias Sens",EditTXVoiceOperatorParameter,0,7},{"Velocity Sens",EditTXVoiceOperatorParameter,0,8},{"Output Level",EditTXVoiceOperatorParameter,0,9},{"Multiple",EditTXVoiceOperatorParameter,0,10},{"Detune 2",EditTXVoiceOperatorParameter,0,11},{"Rate Scaling",EditTXVoiceOperatorParameter,0,12},{"Detune",EditTXVoiceOperatorParameter,0,13},{"EG Shift",EditTXVoiceOperatorParameter,0,14},{"Fixed Freq",EditTXVoiceOperatorParameter,0,15},{"Freq Range",EditTXVoiceOperatorParameter,0,16},{"Waveform",EditTXVoiceOperatorParameter,0,17},{"Fine Freq",EditTXVoiceOperatorParameter,0,18},{0}};
const CUIMenu::TMenuItem CUIMenu::s_TXVoiceGlobalMenu[]={{"Sync",EditTXVoiceGlobalParameter,0,0},{"Feedback",EditTXVoiceGlobalParameter,0,1},{"Algorithm",EditTXVoiceGlobalParameter,0,2},{"LFO Speed",EditTXVoiceGlobalParameter,0,3},{"LFO Delay",EditTXVoiceGlobalParameter,0,4},{"Pitch Mod Depth",EditTXVoiceGlobalParameter,0,5},{"Amp Mod Depth",EditTXVoiceGlobalParameter,0,6},{"Pitch Mod Sens",EditTXVoiceGlobalParameter,0,7},{"Amp Mod Sens",EditTXVoiceGlobalParameter,0,8},{"LFO Waveform",EditTXVoiceGlobalParameter,0,9},{"Transpose",EditTXVoiceGlobalParameter,0,10},{"Pitch Bend Range",EditTXVoiceGlobalParameter,0,11},{"Chorus",EditTXVoiceGlobalParameter,0,12},{"Mono Mode",EditTXVoiceGlobalParameter,0,13},{"Sustain",EditTXVoiceGlobalParameter,0,14},{"Porta Enable",EditTXVoiceGlobalParameter,0,15},{"Porta Mode",EditTXVoiceGlobalParameter,0,16},{"Porta Time",EditTXVoiceGlobalParameter,0,17},{"Foot Volume",EditTXVoiceGlobalParameter,0,18},{"MW Pitch",EditTXVoiceGlobalParameter,0,19},{"MW Amplitude",EditTXVoiceGlobalParameter,0,20},{"Breath Pitch",EditTXVoiceGlobalParameter,0,21},{"Breath Amp",EditTXVoiceGlobalParameter,0,22},{"Breath Pitch Bias",EditTXVoiceGlobalParameter,0,23},{"Breath EG Bias",EditTXVoiceGlobalParameter,0,24},{"PEG Rate 1 (PR1)",EditTXVoiceGlobalParameter,0,25},{"PEG Rate 2 (PR2)",EditTXVoiceGlobalParameter,0,26},{"PEG Rate 3 (PR3)",EditTXVoiceGlobalParameter,0,27},{"PEG Level 1 (PL1)",EditTXVoiceGlobalParameter,0,28},{"PEG Level 2 (PL2)",EditTXVoiceGlobalParameter,0,29},{"PEG Level 3 (PL3)",EditTXVoiceGlobalParameter,0,30},{"Reverb Rate",EditTXVoiceGlobalParameter,0,31},{"Foot Pitch",EditTXVoiceGlobalParameter,0,32},{"Foot Amplitude",EditTXVoiceGlobalParameter,0,33},{0}};
const CUIMenu::TMenuItem CUIMenu::s_TXGlobalMenu[] =
{
    {"Micro Tune Table", EditTXGlobalParameter, 0, 0},
    {"Assign Mode", EditTXGlobalParameter, 0, 1},
    {"Effect Select", EditTXGlobalParameter, 0, 2},
    {"Key", EditTXGlobalParameter, 0, 3},
    {"Name 1", EditTXPerformanceName, 0, 0},
    {"Name 2", EditTXPerformanceName, 0, 1},
    {"Name 3", EditTXPerformanceName, 0, 2},
    {"Name 4", EditTXPerformanceName, 0, 3},
    {"Name 5", EditTXPerformanceName, 0, 4},
    {"Name 6", EditTXPerformanceName, 0, 5},
    {"Name 7", EditTXPerformanceName, 0, 6},
    {"Name 8", EditTXPerformanceName, 0, 7},
    {"Name 9", EditTXPerformanceName, 0, 8},
    {"Name 10", EditTXPerformanceName, 0, 9},
    {0}
};

const CUIMenu::TMenuItem CUIMenu::s_SaveMenu[] =
{
	{"Overwrite",	SavePerformance, 0, 0}, 
	{"New",	InputTxt,0 , 1}, 
	{"Save as default",	SavePerformance, 0, 1}, 
	{0}
};

// must match CMiniDexed::TParameter
const CUIMenu::TParameter CUIMenu::s_GlobalParameter[CMiniDexed::ParameterUnknown] =
{
	{0,	1,	1,	ToOnOff},		// ParameterCompessorEnable
	{0,	1,	1,	ToOnOff},		// ParameterReverbEnable
	{0,	99,	1},				// ParameterReverbSize
	{0,	99,	1},				// ParameterReverbHighDamp
	{0,	99,	1},				// ParameterReverbLowDamp
	{0,	99,	1},				// ParameterReverbLowPass
	{0,	99,	1},				// ParameterReverbDiffusion
	{0,	99,	1},				// ParameterReverbLevel
	{0,	CMIDIDevice::ChannelUnknown-1,		1, ToMIDIChannel}, 	// ParameterPerformanceSelectChannel
	{0, NUM_PERFORMANCE_BANKS, 1}	// ParameterPerformanceBank
};

// must match CMiniDexed::TTGParameter
const CUIMenu::TParameter CUIMenu::s_TGParameter[CMiniDexed::TGParameterUnknown] =
{
	{0,	(CTX81ZEngine::VoiceBankCount-1),	1},			// TGParameterVoiceBank
	{0, 0, 0},											// TGParameterVoiceBankMSB (not used in menus)
	{0, 0, 0},											// TGParameterVoiceBankLSB (not used in menus)
	{0,	CTX81ZEngine::VoicesPerBank-1,	1},			// TGParameterProgram
	{0,	127,					8, ToVolume},		// TGParameterVolume
	{0,	127,					8, ToPan},		// TGParameterPan
	{-99,	99,					1},			// TGParameterMasterTune
	{0,	99,					1},			// TGParameterCutoff
	{0,	99,					1},			// TGParameterResonance
	{0,	CMIDIDevice::ChannelUnknown-1,		1, ToMIDIChannel}, 	// TGParameterMIDIChannel
	{0, 99, 1},								// TGParameterReverbSend
	{0,	12,					1},			// TGParameterPitchBendRange
	{0,	12,					1},			// TGParameterPitchBendStep
	{0,	1,					1, ToPortaMode},	// TGParameterPortamentoMode
	{0,	1,					1, ToPortaGlissando},	// TGParameterPortamentoGlissando
	{0,	99,					1},			// TGParameterPortamentoTime
	{0,	1,					1, ToPolyMono}, 		// TGParameterMonoMode 
	{0, 99, 1}, //MW Range
	{0, 1, 1, ToOnOff}, //MW Pitch
	{0, 1, 1, ToOnOff}, //MW Amp
	{0, 1, 1, ToOnOff}, //MW EGBias
	{0, 99, 1}, //FC Range
	{0, 1, 1, ToOnOff}, //FC Pitch
	{0, 1, 1, ToOnOff}, //FC Amp
	{0, 1, 1, ToOnOff}, //FC EGBias
	{0, 99, 1}, //BC Range
	{0, 1, 1, ToOnOff}, //BC Pitch
	{0, 1, 1, ToOnOff}, //BC Amp
	{0, 1, 1, ToOnOff}, //BC EGBias
	{0, 99, 1}, //AT Range
	{0, 1, 1, ToOnOff}, //AT Pitch
	{0, 1, 1, ToOnOff}, //AT Amp
	{0, 1, 1, ToOnOff} //AT EGBias	
};

const char CUIMenu::s_NoteName[100][5] =
{
"A-1", "A#-1", "B-1", "C0", "C#0", "D0", "D#0", "E0", "F0", "F#0", "G0", "G#0",
"A0", "A#0", "B0", "C1", "C#1", "D1", "D#1", "E1", "F1", "F#1", "G1", "G#1",
"A1", "A#1", "B1", "C2", "C#2", "D2", "D#2", "E2", "F2", "F#2", "G2", "G#2",
"A2", "A#2", "B2", "C3", "C#3", "D3", "D#3", "E3", "F3", "F#3", "G3", "G#3",
"A3", "A#3", "B3", "C4", "C#4", "D4", "D#4", "E4", "F4", "F#4", "G4", "G#4",
"A4", "A#4", "B4", "C5", "C#5", "D5", "D#5", "E5", "F5", "F#5", "G5", "G#5",
"A5", "A#5", "B5", "C6", "C#6", "D6", "D#6", "E6", "F6", "F#6", "G6", "G#6",
"A6", "A#6", "B6", "C7", "C#7", "D7", "D#7", "E7", "F7", "F#7", "G7", "G#7",
"A7", "A#7", "B7", "C8"
};

static const unsigned NoteC3 = 39;

const CUIMenu::TMenuItem CUIMenu::s_PerformanceMenu[] =
{
	{"Load",	PerformanceMenu, 0, 0}, 
	{"Save",	MenuHandler,	s_SaveMenu},
	{"Delete",	PerformanceMenu, 0, 1},
	{"Bank",	EditPerformanceBankNumber, 0, 0},
	{"PCCH",	EditGlobalParameter,	0,	CMiniDexed::ParameterPerformanceSelectChannel},
	{0}
};


CUIMenu::CUIMenu (CUserInterface *pUI, CMiniDexed *pMiniDexed, CConfig *pConfig)
:	m_pUI (pUI),
	m_pMiniDexed (pMiniDexed),
	m_pConfig (pConfig),
	m_pParentMenu (s_MenuRoot),
	m_pCurrentMenu (s_MainMenu),
	m_nCurrentMenuItem (0),
	m_nCurrentSelection (0),
	m_nCurrentParameter (0),
	m_nCurrentMenuDepth (0)
{
	assert (m_pConfig);
	m_nToneGenerators = m_pConfig->GetToneGenerators();

	if (m_nToneGenerators == 1)
	{
		// If there is just one core, then there is only a single
		// tone generator so start on the TG1 menu...
		m_pParentMenu = s_MainMenu;
		m_pCurrentMenu = s_TGMenu;
		m_nCurrentMenuItem = 0;
		m_nCurrentSelection = 0;
		m_nCurrentParameter = 0;
		m_nCurrentMenuDepth = 1;

		// Place the "root" menu at the top of the stack
		m_MenuStackParent[0] = s_MenuRoot;
		m_MenuStackMenu[0] = s_MainMenu;
		m_nMenuStackItem[0]	= 0;
		m_nMenuStackSelection[0] = 0;
		m_nMenuStackParameter[0] = 0;
	}
}

void CUIMenu::EventHandler (TMenuEvent Event)
{
	switch (Event)
	{
	case MenuEventBack:				// pop menu
		if (m_nCurrentMenuDepth)
		{
			m_nCurrentMenuDepth--;

			m_pParentMenu = m_MenuStackParent[m_nCurrentMenuDepth];
			m_pCurrentMenu = m_MenuStackMenu[m_nCurrentMenuDepth];
			m_nCurrentMenuItem = m_nMenuStackItem[m_nCurrentMenuDepth];
			m_nCurrentSelection = m_nMenuStackSelection[m_nCurrentMenuDepth];
			m_nCurrentParameter = m_nMenuStackParameter[m_nCurrentMenuDepth];

			EventHandler (MenuEventUpdate);
		}
		break;

	case MenuEventHome:
		if (m_nToneGenerators == 1)
		{
			// "Home" is the TG0 menu if only one TG active
			m_pParentMenu = s_MainMenu;
			m_pCurrentMenu = s_TGMenu;
			m_nCurrentMenuItem = 0;
			m_nCurrentSelection = 0;
			m_nCurrentParameter = 0;
			m_nCurrentMenuDepth = 1;
			// Place the "root" menu at the top of the stack
			m_MenuStackParent[0] = s_MenuRoot;
			m_MenuStackMenu[0] = s_MainMenu;
			m_nMenuStackItem[0] = 0;
			m_nMenuStackSelection[0] = 0;
			m_nMenuStackParameter[0] = 0;
		}
		else
		{
			m_pParentMenu = s_MenuRoot;
			m_pCurrentMenu = s_MainMenu;
			m_nCurrentMenuItem = 0;
			m_nCurrentSelection = 0;
			m_nCurrentParameter = 0;
			m_nCurrentMenuDepth = 0;
		}
		EventHandler (MenuEventUpdate);
		break;

	case MenuEventPgmUp:
	case MenuEventPgmDown:
		PgmUpDownHandler(Event);
		break;

	case MenuEventBankUp:
	case MenuEventBankDown:
		BankUpDownHandler(Event);
		break;

	case MenuEventTGUp:
	case MenuEventTGDown:
		TGUpDownHandler(Event);
		break;

	default:
		(*m_pParentMenu[m_nCurrentMenuItem].Handler) (this, Event);
		break;
	}
}

void CUIMenu::MenuHandler (CUIMenu *pUIMenu, TMenuEvent Event)
{
	switch (Event)
	{
	case MenuEventUpdate:
		break;

	case MenuEventSelect:				// push menu
		assert (pUIMenu->m_nCurrentMenuDepth < MaxMenuDepth);
		pUIMenu->m_MenuStackParent[pUIMenu->m_nCurrentMenuDepth] = pUIMenu->m_pParentMenu;
		pUIMenu->m_MenuStackMenu[pUIMenu->m_nCurrentMenuDepth] = pUIMenu->m_pCurrentMenu;
		pUIMenu->m_nMenuStackItem[pUIMenu->m_nCurrentMenuDepth]
			= pUIMenu->m_nCurrentMenuItem;
		pUIMenu->m_nMenuStackSelection[pUIMenu->m_nCurrentMenuDepth]
			= pUIMenu->m_nCurrentSelection;
		pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth]
			= pUIMenu->m_nCurrentParameter;
		pUIMenu->m_nCurrentMenuDepth++;

		pUIMenu->m_pParentMenu = pUIMenu->m_pCurrentMenu;
		pUIMenu->m_nCurrentParameter =
			pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Parameter;
		pUIMenu->m_pCurrentMenu =
			pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].MenuItem;
		pUIMenu->m_nCurrentMenuItem = pUIMenu->m_nCurrentSelection;
		pUIMenu->m_nCurrentSelection = 0;
		break;

	case MenuEventStepDown:
		if (pUIMenu->m_nCurrentSelection == 0)
		{
			// If in main mennu, wrap around
			if (pUIMenu->m_pCurrentMenu == s_MainMenu)
			{
				// Find last entry with a name
				while (pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection+1].Name)
				{
					pUIMenu->m_nCurrentSelection++;
				}
			}
		}
		else if (pUIMenu->m_nCurrentSelection > 0)
		{
			pUIMenu->m_nCurrentSelection--;
		}
		// Might need to trim menu if number of TGs is configured to be less than the maximum supported
		while ((pUIMenu->m_pCurrentMenu == s_MainMenu) && (pUIMenu->m_nCurrentSelection > 0) &&
			  	(	// Skip any unused menus
			   		(pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].MenuItem == s_TGMenu) &&
			   		(pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Parameter >= pUIMenu->m_nToneGenerators) &&
			   		(pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Parameter < CConfig::AllToneGenerators)
				)
			  )
		{
			pUIMenu->m_nCurrentSelection--;
		}
		break;

	case MenuEventStepUp:
		++pUIMenu->m_nCurrentSelection;
		if (!pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Name)  // more entries?
		{
			if (pUIMenu->m_pCurrentMenu == s_MainMenu)
			{
				// If in main mennu, wrap around
				pUIMenu->m_nCurrentSelection = 0;
			}
			else
			{
				// Return to last known good item
				pUIMenu->m_nCurrentSelection--;
			}
		}
		// Might need to trim menu if number of TGs is configured to be less than the maximum supported
		while ((pUIMenu->m_pCurrentMenu == s_MainMenu) && (pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection+1].Name) &&
			   	(	// Skip any unused TG menus
					(pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].MenuItem == s_TGMenu) &&
					(pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Parameter >= pUIMenu->m_nToneGenerators) &&
					(pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Parameter < CConfig::AllToneGenerators)
				)
			  )
		{
			pUIMenu->m_nCurrentSelection++;
		}
		break;

	default:
		return;
	}

	if (pUIMenu->m_pCurrentMenu)				// if this is another menu?
	{
		bool bIsMainMenu = pUIMenu->m_pCurrentMenu == s_MainMenu;
		pUIMenu->m_pUI->DisplayWrite (
			pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name,
			"",
			pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection].Name,
			pUIMenu->m_nCurrentSelection > 0 || bIsMainMenu,
			!!pUIMenu->m_pCurrentMenu[pUIMenu->m_nCurrentSelection+1].Name || bIsMainMenu);
	}
	else
	{
		pUIMenu->EventHandler (MenuEventUpdate);	// no, update parameter display
	}
}

void CUIMenu::EditGlobalParameter (CUIMenu *pUIMenu, TMenuEvent Event)
{
	CMiniDexed::TParameter Param = (CMiniDexed::TParameter) pUIMenu->m_nCurrentParameter;
	const TParameter &rParam = s_GlobalParameter[Param];

	int nValue = pUIMenu->m_pMiniDexed->GetParameter (Param);

	switch (Event)
	{
	case MenuEventUpdate:
	case MenuEventUpdateParameter:
		break;

	case MenuEventStepDown:
		nValue -= rParam.Increment;
		if (nValue < rParam.Minimum)
		{
			nValue = rParam.Minimum;
		}
		pUIMenu->m_pMiniDexed->SetParameter (Param, nValue);
		break;

	case MenuEventStepUp:
		nValue += rParam.Increment;
		if (nValue > rParam.Maximum)
		{
			nValue = rParam.Maximum;
		}
		pUIMenu->m_pMiniDexed->SetParameter (Param, nValue);
		break;

	default:
		return;
	}

	const char *pMenuName =
		pUIMenu->m_MenuStackParent[pUIMenu->m_nCurrentMenuDepth-1]
			[pUIMenu->m_nMenuStackItem[pUIMenu->m_nCurrentMenuDepth-1]].Name;

	string Value = GetGlobalValueString (Param, pUIMenu->m_pMiniDexed->GetParameter (Param));

	pUIMenu->m_pUI->DisplayWrite (pMenuName,
				      pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name,
				      Value.c_str (),
				      nValue > rParam.Minimum, nValue < rParam.Maximum);
}





void CUIMenu::EditTGParameter (CUIMenu *pUIMenu, TMenuEvent Event)
{
	unsigned nTG = pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth-1];

	CMiniDexed::TTGParameter Param = (CMiniDexed::TTGParameter) pUIMenu->m_nCurrentParameter;
	const TParameter &rParam = s_TGParameter[Param];

	int nValue = pUIMenu->m_pMiniDexed->GetTGParameter (Param, nTG);

	switch (Event)
	{
	case MenuEventUpdate:
	case MenuEventUpdateParameter:
		break;

	case MenuEventStepDown:
		nValue -= rParam.Increment;
		if (nValue < rParam.Minimum)
		{
			nValue = rParam.Minimum;
		}
		pUIMenu->m_pMiniDexed->SetTGParameter (Param, nValue, nTG);
		break;

	case MenuEventStepUp:
		nValue += rParam.Increment;
		if (nValue > rParam.Maximum)
		{
			nValue = rParam.Maximum;
		}
		pUIMenu->m_pMiniDexed->SetTGParameter (Param, nValue, nTG);
		break;

	case MenuEventPressAndStepDown:
	case MenuEventPressAndStepUp:
		pUIMenu->TGShortcutHandler (Event);
		return;

	default:
		return;
	}

	string TG ("TG");
	TG += to_string (nTG+1);

	string Value = GetTGValueString (Param, pUIMenu->m_pMiniDexed->GetTGParameter (Param, nTG));

	pUIMenu->m_pUI->DisplayWrite (TG.c_str (),
				      pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name,
				      Value.c_str (),
				      nValue > rParam.Minimum, nValue < rParam.Maximum);
}

void CUIMenu::EditTGParameter2 (CUIMenu *pUIMenu, TMenuEvent Event) // second menu level. Redundant code but in order to not modified original code
{

	unsigned nTG = pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth-2]; 

	CMiniDexed::TTGParameter Param = (CMiniDexed::TTGParameter) pUIMenu->m_nCurrentParameter;
	const TParameter &rParam = s_TGParameter[Param];

	int nValue = pUIMenu->m_pMiniDexed->GetTGParameter (Param, nTG);

	switch (Event)
	{
	case MenuEventUpdate:
	case MenuEventUpdateParameter:
		break;

	case MenuEventStepDown:
		nValue -= rParam.Increment;
		if (nValue < rParam.Minimum)
		{
			nValue = rParam.Minimum;
		}
		pUIMenu->m_pMiniDexed->SetTGParameter (Param, nValue, nTG);
		break;

	case MenuEventStepUp:
		nValue += rParam.Increment;
		if (nValue > rParam.Maximum)
		{
			nValue = rParam.Maximum;
		}
		pUIMenu->m_pMiniDexed->SetTGParameter (Param, nValue, nTG);
		break;

	case MenuEventPressAndStepDown:
	case MenuEventPressAndStepUp:
		pUIMenu->TGShortcutHandler (Event);
		return;

	default:
		return;
	}

	string TG ("TG");
	TG += to_string (nTG+1);

	string Value = GetTGValueString (Param, pUIMenu->m_pMiniDexed->GetTGParameter (Param, nTG));

	pUIMenu->m_pUI->DisplayWrite (TG.c_str (),
				      pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name,
				      Value.c_str (),
				      nValue > rParam.Minimum, nValue < rParam.Maximum);
				   
}

void CUIMenu::EditTXPartParameter(CUIMenu *u,TMenuEvent e)
{
    if(e!=MenuEventUpdate&&e!=MenuEventUpdateParameter&&e!=MenuEventStepDown&&e!=MenuEventStepUp)return;
    unsigned tg=u->m_nMenuStackParameter[u->m_nCurrentMenuDepth-3],partNo=u->m_nMenuStackParameter[u->m_nCurrentMenuDepth-1],p=u->m_nCurrentParameter;
    if (p >= 12) return;
    CTX81ZPerformance::TPart part;
    if(!u->m_pMiniDexed->GetTX81ZPart(tg,partNo,&part)){u->m_pUI->DisplayWrite("TX81Z","Part unavailable","",false,false);return;}
    unsigned voice=part.VoiceNumberMSB*128u+part.VoiceNumber;
    uint8_t bank=voice/32,program=voice%32;
    static const int mx[12]={15,4,31,16,127,127,14,48,99,3,3,1};
    uint8_t cur[12]={part.MaxNotes,bank,program,part.ReceiveChannel,part.LowNote,part.HighNote,part.Detune,part.NoteShift,part.Volume,part.OutputAssign,part.LFOSelect,part.MicroTuneEnable};
    int v=cur[p];if(e==MenuEventStepDown&&v>0)--v;else if(e==MenuEventStepUp&&v<mx[p])++v;
    if(e==MenuEventStepDown||e==MenuEventStepUp){
        switch(p){case 0:part.MaxNotes=v;break;case 1:voice=v*32u+program;part.VoiceNumberMSB=voice/128;part.VoiceNumber=voice%128;break;case 2:voice=bank*32u+v;part.VoiceNumberMSB=voice/128;part.VoiceNumber=voice%128;break;case 3:part.ReceiveChannel=v;break;case 4:part.LowNote=v;break;case 5:part.HighNote=v;break;case 6:part.Detune=v;break;case 7:part.NoteShift=v;break;case 8:part.Volume=v;break;case 9:part.OutputAssign=v;break;case 10:part.LFOSelect=v;break;case 11:part.MicroTuneEnable=v;break;}
        if(!u->m_pMiniDexed->SetTX81ZPart(tg,partNo,&part))v=cur[p];
    }
    char label[12],value[12];snprintf(label,sizeof(label),"Part %u",partNo+1);if(p==3&&v==16)strcpy(value,"Omni");else snprintf(value,sizeof(value),"%d",v);
    u->m_pUI->DisplayWrite(label,u->m_pParentMenu[u->m_nCurrentMenuItem].Name,value,v>0,v<mx[p]);
}

void CUIMenu::EditTXSystemParameter(CUIMenu *u, TMenuEvent e)
{
    if (e != MenuEventUpdate && e != MenuEventUpdateParameter
        && e != MenuEventStepDown && e != MenuEventStepUp) return;
    const unsigned tg = u->m_nMenuStackParameter[u->m_nCurrentMenuDepth - 2];
    const unsigned parameter = u->m_nCurrentParameter;
    if (parameter >= 8) return;
    static const unsigned maximum[8] = {17, 17, 1, 2, 1, 16, 15, 2};
    unsigned value = u->m_pMiniDexed->GetTX81ZSystemParameter(tg, parameter);
    if (e == MenuEventStepDown && value > 0) --value;
    if (e == MenuEventStepUp && value < maximum[parameter]) ++value;
    if (e == MenuEventStepDown || e == MenuEventStepUp)
    {
        if (!u->m_pMiniDexed->SetTX81ZSystemParameter(tg, parameter, value))
            value = u->m_pMiniDexed->GetTX81ZSystemParameter(tg, parameter);
    }

    char label[16], display[12];
    snprintf(label, sizeof(label), "TX81Z %u", tg + 1);
    if (parameter == 2 || parameter == 4)
        snprintf(display, sizeof(display), "%s", value ? "On" : "Off");
    else if (parameter == 3)
        snprintf(display, sizeof(display), "%s", value == 0 ? "All" : (value == 1 ? "Odd" : "Even"));
    else if (parameter == 5)
    {
        if (value == 16) snprintf(display, sizeof(display), "Omni");
        else snprintf(display, sizeof(display), "%u", value + 1);
    }
    else if (parameter == 6)
        snprintf(display, sizeof(display), "%u", value + 1);
    else if (parameter == 7)
        snprintf(display, sizeof(display), "%s", value == 0 ? "Off" : (value == 1 ? "Com" : "Ind"));
    else if (value == 0)
        snprintf(display, sizeof(display), "Off");
    else if (value == 1)
        snprintf(display, sizeof(display), "Norm");
    else
        snprintf(display, sizeof(display), "G%u", value - 1);
    u->m_pUI->DisplayWrite(label, u->m_pParentMenu[u->m_nCurrentMenuItem].Name,
                           display, value > 0, value < maximum[parameter]);
}

void CUIMenu::EditTXGlobalParameter (CUIMenu *pUIMenu, TMenuEvent Event)
{
    if (Event != MenuEventUpdate && Event != MenuEventUpdateParameter
        && Event != MenuEventStepDown && Event != MenuEventStepUp) return;
    const unsigned nTG = pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth-2];
    const unsigned nParameter = pUIMenu->m_nCurrentParameter;
    if (nParameter >= 4) return;
    CTX81ZPerformance::TGlobals globals;
    if (!pUIMenu->m_pMiniDexed->GetTX81ZGlobals(nTG, &globals))
    {
        pUIMenu->m_pUI->DisplayWrite("TX81Z", "Performance unavailable", "", false, false);
        return;
    }
    static const int maximum[4] = {12, 1, 12, 11};
    int value = nParameter == 0 ? globals.MicroTuneTable
        : nParameter == 1 ? globals.AssignMode
        : nParameter == 2 ? globals.EffectSelect : globals.Key;
    if (Event == MenuEventStepDown && value > 0) --value;
    if (Event == MenuEventStepUp && value < maximum[nParameter]) ++value;
    if (Event == MenuEventStepDown || Event == MenuEventStepUp)
    {
        switch (nParameter)
        {
        case 0: globals.MicroTuneTable = value; break;
        case 1: globals.AssignMode = value; break;
        case 2: globals.EffectSelect = value; break;
        case 3: globals.Key = value; break;
        }
        if (!pUIMenu->m_pMiniDexed->SetTX81ZGlobals(nTG, &globals))
        {
            value = nParameter == 0 ? globals.MicroTuneTable
                : nParameter == 1 ? globals.AssignMode
                : nParameter == 2 ? globals.EffectSelect : globals.Key;
        }
    }
    char label[12], display[12];
    snprintf(label, sizeof(label), "TX81Z %u", nTG + 1);
    if (nParameter == 2)
    {
        // DX11 selector values are interleaved by effect memory:
        // Delay 1, Pan 1, Chord 1, then the same three types for memories 2-4.
        static const char *effectNames[13] = {
            "Off", "Delay 1", "Pan 1", "Chord 1",
            "Delay 2", "Pan 2", "Chord 2",
            "Delay 3", "Pan 3", "Chord 3",
            "Delay 4", "Pan 4", "Chord 4"
        };
        snprintf(display, sizeof(display), "%s", effectNames[value]);
    }
    else
    {
        snprintf(display, sizeof(display), "%d", value);
    }
    const char *name = pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name;
    pUIMenu->m_pUI->DisplayWrite(label, name, display, value > 0, value < maximum[nParameter]);
}

void CUIMenu::EditTXVoiceOperatorParameter(CUIMenu*u,TMenuEvent e){unsigned tg=u->m_nMenuStackParameter[1],part=u->m_nMenuStackParameter[3],op=u->m_nMenuStackItem[5],p=u->m_nCurrentParameter;static const uint8_t mx[19]={31,31,31,15,15,99,1,7,7,99,15,3,3,6,3,1,7,7,15};if(p>=19||op>=4)return;uint8_t v=0;if(!u->m_pMiniDexed->GetTX81ZVoiceOperatorParameter(tg,part,op,p,&v))return;if(e==MenuEventStepDown&&v)--v;else if(e==MenuEventStepUp&&v<mx[p])++v;else if(e!=MenuEventUpdate&&e!=MenuEventUpdateParameter)return;if(e==MenuEventStepDown||e==MenuEventStepUp)if(!u->m_pMiniDexed->SetTX81ZVoiceOperatorParameter(tg,part,op,p,v))u->m_pMiniDexed->GetTX81ZVoiceOperatorParameter(tg,part,op,p,&v);char a[16],b[8];snprintf(a,sizeof(a),"Part %u OP%u",part+1,op+1);snprintf(b,sizeof(b),"%u",v);u->m_pUI->DisplayWrite(a,u->m_pParentMenu[u->m_nCurrentMenuItem].Name,b,v>0,v<mx[p]);}

void CUIMenu::EditTXVoiceOperatorEnable(CUIMenu *u, TMenuEvent e)
{
    if (e != MenuEventUpdate && e != MenuEventUpdateParameter
        && e != MenuEventStepDown && e != MenuEventStepUp) return;
    const unsigned tg = u->m_nMenuStackParameter[1];
    const unsigned op = u->m_nMenuStackItem[5];
    if (op >= 4) return;
    uint8_t mask = 0;
    if (!u->m_pMiniDexed->GetTX81ZOperatorEnableMask(tg, &mask)) return;
    bool enabled = (mask & (1u << op)) != 0;
    if (e == MenuEventStepDown) enabled = false;
    else if (e == MenuEventStepUp) enabled = true;
    if (e == MenuEventStepDown || e == MenuEventStepUp)
    {
        if (!u->m_pMiniDexed->SetTX81ZOperatorEnabled(tg, op, enabled))
            return;
        if (!u->m_pMiniDexed->GetTX81ZOperatorEnableMask(tg, &mask))
            return;
        enabled = (mask & (1u << op)) != 0;
    }
    char label[12];
    snprintf(label, sizeof(label), "OP%u Enable", op + 1);
    u->m_pUI->DisplayWrite(label, "Operator On/Off",
        enabled ? "On" : "Off", enabled, !enabled);
}

void CUIMenu::EditTXVoiceName(CUIMenu *u, TMenuEvent e)
{
    if (e != MenuEventUpdate && e != MenuEventUpdateParameter
        && e != MenuEventStepDown && e != MenuEventStepUp) return;
    const unsigned tg = u->m_nMenuStackParameter[1];
    const unsigned part = u->m_nMenuStackParameter[3];
    const unsigned index = u->m_nCurrentParameter;
    if (index >= 10) return;
    char name[11] = {};
    if (!u->m_pMiniDexed->GetTX81ZVoiceName(tg, part, name))
    {
        u->m_pUI->DisplayWrite("TX81Z Voice", "Voice unavailable", "", false, false);
        return;
    }
    unsigned ch = static_cast<unsigned char>(name[index]);
    if (ch < 32 || ch > 126) ch = 32;
    if (e == MenuEventStepDown) ch = ch == 32 ? 126 : ch - 1;
    if (e == MenuEventStepUp) ch = ch == 126 ? 32 : ch + 1;
    if (e == MenuEventStepDown || e == MenuEventStepUp)
    {
        name[index] = static_cast<char>(ch);
        if (!u->m_pMiniDexed->SetTX81ZVoiceName(tg, part, name))
            u->m_pMiniDexed->GetTX81ZVoiceName(tg, part, name);
    }
    char label[16], display[8];
    snprintf(label, sizeof(label), "Part %u Voice", part + 1);
    if (ch == 32) strcpy(display, "_"); else snprintf(display, sizeof(display), "%c", static_cast<char>(ch));
    u->m_pUI->DisplayWrite(label, u->m_pParentMenu[u->m_nCurrentMenuItem].Name,
                           display, ch > 32, ch < 126);
}

void CUIMenu::EditTXPerformanceName(CUIMenu *u, TMenuEvent e)
{
    if (e != MenuEventUpdate && e != MenuEventUpdateParameter
        && e != MenuEventStepDown && e != MenuEventStepUp) return;
    const unsigned tg = u->m_nMenuStackParameter[1];
    const unsigned index = u->m_nCurrentParameter;
    if (index >= 10) return;
    CTX81ZPerformance::TGlobals globals;
    if (!u->m_pMiniDexed->GetTX81ZGlobals(tg, &globals))
    {
        u->m_pUI->DisplayWrite("TX81Z", "Performance unavailable", "", false, false);
        return;
    }
    unsigned ch = static_cast<unsigned char>(globals.Name[index]);
    if (ch < 32 || ch > 126) ch = 32;
    if (e == MenuEventStepDown) ch = ch == 32 ? 126 : ch - 1;
    if (e == MenuEventStepUp) ch = ch == 126 ? 32 : ch + 1;
    if (e == MenuEventStepDown || e == MenuEventStepUp)
    {
        globals.Name[index] = static_cast<char>(ch);
        globals.Name[10] = '\0';
        if (!u->m_pMiniDexed->SetTX81ZGlobals(tg, &globals))
            u->m_pMiniDexed->GetTX81ZGlobals(tg, &globals);
    }
    char label[16], display[8];
    snprintf(label, sizeof(label), "TX81Z %u", tg + 1);
    if (ch == 32) strcpy(display, "_"); else snprintf(display, sizeof(display), "%c", static_cast<char>(ch));
    u->m_pUI->DisplayWrite(label, u->m_pParentMenu[u->m_nCurrentMenuItem].Name,
                           display, ch > 32, ch < 126);
}

void CUIMenu::EditTXVoiceGlobalParameter(CUIMenu*u,TMenuEvent e){unsigned tg=u->m_nMenuStackParameter[1],part=u->m_nMenuStackParameter[3],p=u->m_nCurrentParameter;static const uint8_t mx[34]={1,7,7,99,99,99,99,7,3,3,48,12,1,1,1,1,1,99,99,99,99,99,99,99,99,99,99,99,99,99,99,7,99,99};if(p>=34)return;uint8_t v=0;if(!u->m_pMiniDexed->GetTX81ZVoiceGlobalParameter(tg,part,p,&v))return;if(e==MenuEventStepDown&&v)--v;else if(e==MenuEventStepUp&&v<mx[p])++v;else if(e!=MenuEventUpdate&&e!=MenuEventUpdateParameter)return;if(e==MenuEventStepDown||e==MenuEventStepUp)if(!u->m_pMiniDexed->SetTX81ZVoiceGlobalParameter(tg,part,p,v))u->m_pMiniDexed->GetTX81ZVoiceGlobalParameter(tg,part,p,&v);char a[16],b[8];snprintf(a,sizeof(a),"Part %u Voice",part+1);snprintf(b,sizeof(b),"%u",v);u->m_pUI->DisplayWrite(a,u->m_pParentMenu[u->m_nCurrentMenuItem].Name,b,v>0,v<mx[p]);}
void CUIMenu::SavePerformance (CUIMenu *pUIMenu, TMenuEvent Event)
{
	if (Event != MenuEventUpdate)
	{
		return;
	}

	bool bOK = pUIMenu->m_pMiniDexed->SavePerformance (pUIMenu->m_nCurrentParameter == 1);

	const char *pMenuName =
		pUIMenu->m_MenuStackParent[pUIMenu->m_nCurrentMenuDepth-1]
			[pUIMenu->m_nMenuStackItem[pUIMenu->m_nCurrentMenuDepth-1]].Name;

	pUIMenu->m_pUI->DisplayWrite (pMenuName,
				      pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name,
				      bOK ? "Completed" : "Error",
				      false, false);

	CTimer::Get ()->StartKernelTimer (MSEC2HZ (1500), TimerHandler, 0, pUIMenu);
}

string CUIMenu::GetGlobalValueString (unsigned nParameter, int nValue)
{
	string Result;

	assert (nParameter < sizeof CUIMenu::s_GlobalParameter / sizeof CUIMenu::s_GlobalParameter[0]);

	CUIMenu::TToString *pToString = CUIMenu::s_GlobalParameter[nParameter].ToString;
	if (pToString)
	{
		Result = (*pToString) (nValue);
	}
	else
	{
		Result = to_string (nValue);
	}

	return Result;
}

string CUIMenu::GetTGValueString (unsigned nTGParameter, int nValue)
{
	string Result;

	assert (nTGParameter < sizeof CUIMenu::s_TGParameter / sizeof CUIMenu::s_TGParameter[0]);

	CUIMenu::TToString *pToString = CUIMenu::s_TGParameter[nTGParameter].ToString;
	if (pToString)
	{
		Result = (*pToString) (nValue);
	}
	else
	{
		Result = to_string (nValue);
	}

	return Result;
}

string CUIMenu::ToVolume (int nValue)
{
    constexpr size_t NumSquares = 14;
    char VolumeBar[NumSquares + 1];
    size_t filled = (nValue * NumSquares + 63) / 127;
    for (size_t i = 0; i < NumSquares; ++i) {
        VolumeBar[i] = (i < filled) ? (char)0xFF : '.';
    }
    VolumeBar[NumSquares] = '\0';
    return VolumeBar;
}

string CUIMenu::ToPan (int nValue)
{
	assert (CConfig::LCDColumns == 16);
	static const size_t MaxChars = CConfig::LCDColumns-3;
	char PanMarker[MaxChars+1] = "......:......";
	unsigned nIndex = nValue * MaxChars / 127;
	if (nIndex == MaxChars)
	{
		nIndex--;
	}
	PanMarker[nIndex] = '\xFF';			// 0xFF is the block character

	return PanMarker;
}

string CUIMenu::ToMIDIChannel (int nValue)
{
	switch (nValue)
	{
	case CMIDIDevice::OmniMode:	return "Omni";
	case CMIDIDevice::Disabled:	return "Off";
	default:			return to_string (nValue+1);
	}
}

string CUIMenu::ToOnOff (int nValue)
{
	static const char *OnOff[] = {"Off", "On"};

	assert ((unsigned) nValue < sizeof OnOff / sizeof OnOff[0]);

	return OnOff[nValue];
}

string CUIMenu::ToPortaMode (int nValue)
{
	switch (nValue)
	{
	case 0:		return "Fingered";
	case 1:		return "Full time";
	default:	return to_string (nValue);
	}
};

string CUIMenu::ToPortaGlissando (int nValue)
{
	switch (nValue)
	{
	case 0:		return "Off";
	case 1:		return "On";
	default:	return to_string (nValue);
	}
};

string CUIMenu::ToPolyMono (int nValue)
{
	switch (nValue)
	{
	case 0:		return "Poly";
	case 1:		return "Mono";
	default:	return to_string (nValue);
	}
}

void CUIMenu::TGShortcutHandler (TMenuEvent Event)
{
	assert (m_nCurrentMenuDepth >= 2);
	assert (m_MenuStackMenu[0] = s_MainMenu);
	unsigned nTG = m_nMenuStackSelection[0];
	assert (nTG < CConfig::AllToneGenerators);
	assert (m_nMenuStackItem[1] == nTG);
	assert (m_nMenuStackParameter[1] == nTG);

	assert (   Event == MenuEventPressAndStepDown
		|| Event == MenuEventPressAndStepUp);
	if (Event == MenuEventPressAndStepDown)
	{
		nTG--;
	}
	else
	{
		nTG++;
	}

	if (nTG < m_nToneGenerators)
	{
		m_nMenuStackSelection[0] = nTG;
		m_nMenuStackItem[1] = nTG;
		m_nMenuStackParameter[1] = nTG;

		EventHandler (MenuEventUpdate);
	}
}

void CUIMenu::PgmUpDownHandler(TMenuEvent e){if(m_pMiniDexed->GetParameter(CMiniDexed::ParameterPerformanceSelectChannel)!=CMIDIDevice::Disabled){unsigned last=m_pMiniDexed->GetLastPerformance(),cur=m_pMiniDexed->GetActualPerformanceID(),start=cur;if(e==MenuEventPgmDown){do{cur=cur?cur-1:last;}while(!m_pMiniDexed->IsValidPerformance(cur)&&cur!=start);}else if(e==MenuEventPgmUp){do{cur=cur==last?0:cur+1;}while(!m_pMiniDexed->IsValidPerformance(cur)&&cur!=start);}else return;m_nSelectedPerformanceID=cur;m_pMiniDexed->SetNewPerformance(cur);return;}unsigned t=0;if(m_MenuStackMenu[0]==s_MainMenu&&m_nCurrentMenuDepth>0)t=m_nMenuStackSelection[0];if(t>=m_nToneGenerators)return;CTX81ZPerformance::TPart p;if(!m_pMiniDexed->GetTX81ZPart(t,0,&p))return;unsigned n=p.VoiceNumberMSB*128u+p.VoiceNumber,c=CTX81ZEngine::VoiceBankCount*CTX81ZEngine::VoicesPerBank;if(e==MenuEventPgmDown)n=(n+c-1)%c;else if(e==MenuEventPgmUp)n=(n+1)%c;else return;p.VoiceNumberMSB=n/128;p.VoiceNumber=n%128;m_pMiniDexed->SetTX81ZPart(t,0,&p);m_pUI->DisplayChanged();}

void CUIMenu::BankUpDownHandler(TMenuEvent e){if(m_pMiniDexed->GetParameter(CMiniDexed::ParameterPerformanceSelectChannel)!=CMIDIDevice::Disabled){unsigned last=m_pMiniDexed->GetLastPerformanceBank(),cur=m_pMiniDexed->GetPerformanceBank(),start=cur;if(e==MenuEventBankDown){do{cur=cur?cur-1:last;}while(!m_pMiniDexed->IsValidPerformanceBank(cur)&&cur!=start);}else if(e==MenuEventBankUp){do{cur=cur==last?0:cur+1;}while(!m_pMiniDexed->IsValidPerformanceBank(cur)&&cur!=start);}else return;m_nSelectedPerformanceBankID=cur;m_pMiniDexed->SetParameter(CMiniDexed::ParameterPerformanceBank,cur);m_pMiniDexed->SetFirstPerformance();return;}unsigned t=0;if(m_MenuStackMenu[0]==s_MainMenu&&m_nCurrentMenuDepth>0)t=m_nMenuStackSelection[0];if(t>=m_nToneGenerators)return;CTX81ZPerformance::TPart p;if(!m_pMiniDexed->GetTX81ZPart(t,0,&p))return;unsigned n=p.VoiceNumberMSB*128u+p.VoiceNumber,b=n/CTX81ZEngine::VoicesPerBank,i=n%CTX81ZEngine::VoicesPerBank;if(e==MenuEventBankDown)b=(b+CTX81ZEngine::VoiceBankCount-1)%CTX81ZEngine::VoiceBankCount;else if(e==MenuEventBankUp)b=(b+1)%CTX81ZEngine::VoiceBankCount;else return;n=b*CTX81ZEngine::VoicesPerBank+i;p.VoiceNumberMSB=n/128;p.VoiceNumber=n%128;m_pMiniDexed->SetTX81ZPart(t,0,&p);m_pUI->DisplayChanged();}
	
void CUIMenu::TGUpDownHandler (TMenuEvent Event)
{
	// This will update the menus to position it for the next TG up or down
	unsigned nTG = 0;
	
	if (m_nToneGenerators <= 1) {
		// Nothing to do if only a single TG
		return;
	}

	// If we're not in the root menu, then see if we are already in a TG menu,
	// then find the current TG number. Otherwise assume TG1 (nTG=0).
	if (m_MenuStackMenu[0] == s_MainMenu && (m_pCurrentMenu == s_TGMenu) || (m_MenuStackMenu[1] == s_TGMenu)) {
		nTG = m_nMenuStackSelection[0];
	}

	assert (nTG < CConfig::AllToneGenerators);
	assert (Event == MenuEventTGDown || Event == MenuEventTGUp);
	if (Event == MenuEventTGDown)
	{
		//LOGNOTE("TGDown");
		if (nTG > 0) {
			nTG--;
		}
	}
	else
	{
		//LOGNOTE("TGUp");
		if (nTG < m_nToneGenerators - 1) {
			nTG++;
		}
	}

	// Set menu to the appropriate TG menu as follows:
	//  Top = Root
	//  Menu [0] = Main
	//  Menu [1] = TG Menu
	m_pParentMenu = s_MainMenu;
	m_pCurrentMenu = s_TGMenu;
	m_nCurrentMenuItem = nTG;
	m_nCurrentSelection = 0;
	m_nCurrentParameter = nTG;
	m_nCurrentMenuDepth = 1;

	// Place the main menu on the stack with Root as the parent
	m_MenuStackParent[0] = s_MenuRoot;
	m_MenuStackMenu[0] = s_MainMenu;
	m_nMenuStackItem[0] = 0;
	m_nMenuStackSelection[0] = nTG;
	m_nMenuStackParameter[0] = 0;

	EventHandler (MenuEventUpdate);
}

void CUIMenu::TimerHandler (TKernelTimerHandle hTimer, void *pParam, void *pContext)
{
	CUIMenu *pThis = static_cast<CUIMenu *> (pContext);
	assert (pThis);

	pThis->EventHandler (MenuEventBack);
}

void CUIMenu::TimerHandlerNoBack (TKernelTimerHandle hTimer, void *pParam, void *pContext)
{
	CUIMenu *pThis = static_cast<CUIMenu *> (pContext);
	assert (pThis);
	
	pThis->m_bSplashShow = false;
	
	pThis->EventHandler (MenuEventUpdate);
}

void CUIMenu::PerformanceMenu (CUIMenu *pUIMenu, TMenuEvent Event)
{
	bool bPerformanceSelectToLoad = pUIMenu->m_pMiniDexed->GetPerformanceSelectToLoad();
	unsigned nLastPerformance = pUIMenu->m_pMiniDexed->GetLastPerformance();
	unsigned nValue = pUIMenu->m_nSelectedPerformanceID;
	unsigned nStart = nValue;

	unsigned nLastPerformanceBank = pUIMenu->m_pMiniDexed->GetLastPerformanceBank();
	unsigned nBankValue = pUIMenu->m_nSelectedPerformanceBankID;
	unsigned nBankStart = nValue;

	if (pUIMenu->m_pMiniDexed->IsValidPerformance(nValue) != true)
	{
		// A bank change has left the selected performance out of sync
		nValue = pUIMenu->m_pMiniDexed->GetActualPerformanceID();
		pUIMenu->m_nSelectedPerformanceID = nValue;
	}
	std::string Value;
		
	if (Event == MenuEventUpdate || Event == MenuEventUpdateParameter)
	{
		pUIMenu->m_bPerformanceDeleteMode=false;
		// Ensure selected performance matches the actual loaded one
		pUIMenu->m_nSelectedPerformanceID = pUIMenu->m_pMiniDexed->GetActualPerformanceID();
	}
	
	if (pUIMenu->m_bSplashShow)
	{
		return;
	}		
	
	if(!pUIMenu->m_bPerformanceDeleteMode)
	{
		switch (Event)
		{
		case MenuEventUpdate:
			break;

		case MenuEventStepDown:
			do
			{
				if (nValue == 0)
				{
					// Wrap around
					nValue = nLastPerformance;
				}
				else if (nValue > 0)
				{
					--nValue;
				}
			} while ((pUIMenu->m_pMiniDexed->IsValidPerformance(nValue) != true) && (nValue != nStart));
			pUIMenu->m_nSelectedPerformanceID = nValue;
			if (!bPerformanceSelectToLoad && pUIMenu->m_nCurrentParameter==0)
			{
				pUIMenu->m_pMiniDexed->SetNewPerformance(nValue);
			}
			break;

		case MenuEventStepUp:
			do
			{
				if (nValue == nLastPerformance)
				{
					// Wrap around
					nValue = 0;
				}
				else if (nValue < nLastPerformance)
				{
					++nValue;
				}
			} while ((pUIMenu->m_pMiniDexed->IsValidPerformance(nValue) != true) && (nValue != nStart));
			pUIMenu->m_nSelectedPerformanceID = nValue;
			if (!bPerformanceSelectToLoad && pUIMenu->m_nCurrentParameter==0)
			{
				pUIMenu->m_pMiniDexed->SetNewPerformance(nValue);
			}
			break;

		case MenuEventPressAndStepDown:
			do
			{
				if (nBankValue == 0)
				{
					// Wrap around
					nBankValue = nLastPerformanceBank;
				}
				else if (nBankValue > 0)
				{
					--nBankValue;
				}
			} while ((pUIMenu->m_pMiniDexed->IsValidPerformanceBank(nBankValue) != true) && (nBankValue != nBankStart));
			pUIMenu->m_nSelectedPerformanceBankID = nBankValue;
			pUIMenu->m_pMiniDexed->SetParameter (CMiniDexed::ParameterPerformanceBank, nBankValue);
			pUIMenu->m_pMiniDexed->SetFirstPerformance();
			break;
		
		case MenuEventPressAndStepUp:
			do
			{
				if (nBankValue == nLastPerformanceBank)
				{
					// Wrap around
					nBankValue = 0;
				}
				else if (nBankValue < nLastPerformanceBank)
				{
					++nBankValue;
				}
			} while ((pUIMenu->m_pMiniDexed->IsValidPerformanceBank(nBankValue) != true) && (nBankValue != nBankStart));
			pUIMenu->m_nSelectedPerformanceBankID = nBankValue;
			pUIMenu->m_pMiniDexed->SetParameter (CMiniDexed::ParameterPerformanceBank, nBankValue);
			pUIMenu->m_pMiniDexed->SetFirstPerformance();
			break;

		case MenuEventSelect:	
			switch (pUIMenu->m_nCurrentParameter)
			{
			case 0:
				if (bPerformanceSelectToLoad)
				{
				pUIMenu->m_pMiniDexed->SetNewPerformance(nValue);
				}

				break;
			case 1:
				if (pUIMenu->m_pMiniDexed->IsValidPerformance(pUIMenu->m_nSelectedPerformanceID))
				{
					pUIMenu->m_bPerformanceDeleteMode=true;
					pUIMenu->m_bConfirmDeletePerformance=false;
				}
				break;
			default:
				break;
			}
			break;
		default:
			return;
		}
	}
	else
	{
		switch (Event)
		{
		case MenuEventUpdate:
			break;

		case MenuEventStepDown:
			pUIMenu->m_bConfirmDeletePerformance=false;
			break;

		case MenuEventStepUp:
			pUIMenu->m_bConfirmDeletePerformance=true;
			break;

		case MenuEventSelect:	
			pUIMenu->m_bPerformanceDeleteMode=false;
			if (pUIMenu->m_bConfirmDeletePerformance)
			{
				pUIMenu->m_nSelectedPerformanceID = 0;
				pUIMenu->m_bConfirmDeletePerformance=false;
				pUIMenu->m_pUI->DisplayWrite ("", "Delete", pUIMenu->m_pMiniDexed->DeletePerformance(nValue) ? "Completed" : "Error", false, false);
				pUIMenu->m_bSplashShow=true;
				CTimer::Get ()->StartKernelTimer (MSEC2HZ (1500), TimerHandlerNoBack, 0, pUIMenu);
				return;
			}
			else
			{
				break;
			}
			
		default:
			return;
		}		
	}
		
	if(!pUIMenu->m_bPerformanceDeleteMode)
	{
		Value = pUIMenu->m_pMiniDexed->GetPerformanceName(nValue);
		unsigned nBankNum = pUIMenu->m_pMiniDexed->GetPerformanceBank();
		
		std::string nPSelected = "000";
		nPSelected += std::to_string(nBankNum+1);  // Convert to user-facing bank number rather than index
		nPSelected = nPSelected.substr(nPSelected.length()-3,3);
		std::string nPPerf = "000";
		nPPerf += std::to_string(nValue+1);  // Convert to user-facing performance number rather than index
		nPPerf = nPPerf.substr(nPPerf.length()-3,3);

		nPSelected += ":"+nPPerf;
		if(bPerformanceSelectToLoad && nValue == pUIMenu->m_pMiniDexed->GetActualPerformanceID())
		{
			nPSelected += " [L]";
		}
					
		pUIMenu->m_pUI->DisplayWrite (pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name, nPSelected.c_str(),
						  Value.c_str (), true, true);
//						 (int) nValue > 0, (int) nValue < (int) pUIMenu->m_pMiniDexed->GetLastPerformance());
	}
	else
	{
		pUIMenu->m_pUI->DisplayWrite ("", "Delete?", pUIMenu->m_bConfirmDeletePerformance ? "Yes" : "No", false, false);
	}
}

void CUIMenu::EditPerformanceBankNumber (CUIMenu *pUIMenu, TMenuEvent Event)
{
	bool bPerformanceSelectToLoad = pUIMenu->m_pMiniDexed->GetPerformanceSelectToLoad();
	unsigned nLastPerformanceBank = pUIMenu->m_pMiniDexed->GetLastPerformanceBank();
	unsigned nValue = pUIMenu->m_nSelectedPerformanceBankID;
	unsigned nStart = nValue;
	std::string Value;

	switch (Event)
	{
	case MenuEventUpdate:
		break;

	case MenuEventStepDown:
		do
		{
			if (nValue == 0)
			{
				// Wrap around
				nValue = nLastPerformanceBank;
			}
			else if (nValue > 0)
			{
				--nValue;
			}
		} while ((pUIMenu->m_pMiniDexed->IsValidPerformanceBank(nValue) != true) && (nValue != nStart));
		pUIMenu->m_nSelectedPerformanceBankID = nValue;
		if (!bPerformanceSelectToLoad)
		{
			// Switch to the new bank and select the first performance voice
			pUIMenu->m_pMiniDexed->SetParameter (CMiniDexed::ParameterPerformanceBank, nValue);
			pUIMenu->m_pMiniDexed->SetFirstPerformance();
		}
		break;

	case MenuEventStepUp:
		do
		{
			if (nValue == nLastPerformanceBank)
			{
				// Wrap around
				nValue = 0;
			}
			else if (nValue < nLastPerformanceBank)
			{
				++nValue;
			}
		} while ((pUIMenu->m_pMiniDexed->IsValidPerformanceBank(nValue) != true) && (nValue != nStart));
		pUIMenu->m_nSelectedPerformanceBankID = nValue;
		if (!bPerformanceSelectToLoad)
		{
			pUIMenu->m_pMiniDexed->SetParameter (CMiniDexed::ParameterPerformanceBank, nValue);
			pUIMenu->m_pMiniDexed->SetFirstPerformance();
		}
		break;

	case MenuEventSelect:	
		if (bPerformanceSelectToLoad)
		{
			pUIMenu->m_pMiniDexed->SetParameter (CMiniDexed::ParameterPerformanceBank, nValue);
			pUIMenu->m_pMiniDexed->SetFirstPerformance();
		}
		break;

	default:
		return;
	}

	Value = pUIMenu->m_pMiniDexed->GetPerformanceConfig ()->GetPerformanceBankName(nValue);
	std::string nPSelected = "000";
	nPSelected += std::to_string(nValue+1);  // Convert to user-facing number rather than index
	nPSelected = nPSelected.substr(nPSelected.length()-3,3);

	if(bPerformanceSelectToLoad && nValue == (unsigned)pUIMenu->m_pMiniDexed->GetParameter (CMiniDexed::ParameterPerformanceBank))
	{
		nPSelected += " [L]";
	}

	pUIMenu->m_pUI->DisplayWrite (pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name, nPSelected.c_str(),
							Value.c_str (), true, true);
}

void CUIMenu::InputTxt (CUIMenu *pUIMenu, TMenuEvent Event)
{
	unsigned nTG=0;
	string TG ("TG");
	
	std::string MsgOk;
	std::string NoValidChars;
	unsigned MaxChars;
	std::string MenuTitleR;
	std::string MenuTitleL;
	std::string OkTitleL;
	std::string OkTitleR;
	
	switch(pUIMenu->m_nCurrentParameter)
	{
		case 1: // save new performance
			NoValidChars = {92, 47, 58, 42, 63, 34, 60,62, 124};
			MaxChars=14;
			MenuTitleL="Performance Name";
			MenuTitleR="";
			OkTitleL="New Performance"; // \E[?25l
			OkTitleR="";
		 break;
		 
		case 2: // Rename performance - NOT Implemented yet
			NoValidChars = {92, 47, 58, 42, 63, 34, 60,62, 124};
			MaxChars=14;
			MenuTitleL="Performance Name";
			MenuTitleR="";
			OkTitleL="Rename Perf."; // \E[?25l
			OkTitleR="";
		break;
		
		case 3: // Voice name
			nTG = pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth-2];
			NoValidChars = {127};
			MaxChars=10;
			MenuTitleL="Name";
			TG += to_string (nTG+1);
			MenuTitleR=TG;
			OkTitleL="";
			OkTitleR="";
		break;
			
		default:
		return;
	}
	
	bool bOK;
	unsigned nPosition = pUIMenu->m_InputTextPosition;
	unsigned nChar = pUIMenu->m_InputText[nPosition];

	
	switch (Event)
	{
	case MenuEventUpdate:
		if(pUIMenu->m_nCurrentParameter == 1 || pUIMenu->m_nCurrentParameter == 2)
		{
			pUIMenu->m_InputText = pUIMenu->m_pMiniDexed->GetNewPerformanceDefaultName();
			pUIMenu->m_InputText += "              ";
			pUIMenu->m_InputText =  pUIMenu->m_InputText.substr(0,14);
			pUIMenu->m_InputTextPosition=0;
			nPosition=pUIMenu->m_InputTextPosition;
			nChar = pUIMenu->m_InputText[nPosition];
		}
		else
		{
			
			pUIMenu->m_InputText = pUIMenu->m_pMiniDexed->GetVoiceName(nTG);
			pUIMenu->m_InputText += "          ";
			pUIMenu->m_InputText =  pUIMenu->m_InputText.substr(0,10);
			pUIMenu->m_InputTextPosition=0;
			nPosition=pUIMenu->m_InputTextPosition;
			nChar = pUIMenu->m_InputText[nPosition];
		}
		break;

	case MenuEventStepDown:
		if (nChar > 32)
		{
		do	{
			--nChar;
			}
		while (NoValidChars.find(nChar) != std::string::npos);
		}
		pUIMenu->m_InputTextChar = nChar;
		break;

	case MenuEventStepUp:
		if (nChar < 126)
		{
		do	{
				++nChar;
			}
		while (NoValidChars.find(nChar) != std::string::npos);			
		}
		pUIMenu->m_InputTextChar = nChar;
		break;	
		
		
		
	case MenuEventSelect:	
		if(pUIMenu->m_nCurrentParameter == 1)
		{	
			pUIMenu->m_pMiniDexed->SetNewPerformanceName(pUIMenu->m_InputText);
			bOK = pUIMenu->m_pMiniDexed->SavePerformanceNewFile ();
			MsgOk=bOK ? "Completed" : "Error";
			pUIMenu->m_pUI->DisplayWrite (OkTitleR.c_str(), OkTitleL.c_str(), MsgOk.c_str(), false, false);
			CTimer::Get ()->StartKernelTimer (MSEC2HZ (1500), TimerHandler, 0, pUIMenu);
			return;
		}
		else
		{
			break; // Voice Name Edit
		}
	
	case MenuEventPressAndStepDown:
		if (nPosition > 0)
			{
				--nPosition;
			}
		pUIMenu->m_InputTextPosition = nPosition;
		nChar = pUIMenu->m_InputText[nPosition];
		break;
	
	case MenuEventPressAndStepUp:
		if (nPosition < MaxChars-1)
		{
			++nPosition;
		}
		pUIMenu->m_InputTextPosition = nPosition;
		nChar = pUIMenu->m_InputText[nPosition];
		break;

	default:
		return;
	}
	
	
	// \E[2;%dH	Cursor move to row %1 and column %2 (starting at 1)
	// \E[?25h	Normal cursor visible
	// \E[?25l	Cursor invisible
	
	std::string escCursor="\E[?25h\E[2;"; // this is to locate cursor
	escCursor += to_string(nPosition + 2);
	escCursor += "H";
	

	std::string Value = pUIMenu->m_InputText;
	Value[nPosition]=nChar;
	pUIMenu->m_InputText = Value;
	
	if(pUIMenu->m_nCurrentParameter == 3)
		{
			pUIMenu->m_pMiniDexed->SetVoiceName(pUIMenu->m_InputText, nTG);
		}	
		
	Value = Value + " " + escCursor ;
	pUIMenu->m_pUI->DisplayWrite (MenuTitleR.c_str(),MenuTitleL.c_str(), Value.c_str(), false, false);
	
	
}

void CUIMenu::EditTGParameterModulation (CUIMenu *pUIMenu, TMenuEvent Event) 
{

	unsigned nTG = pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth-3]; 
	unsigned nController = pUIMenu->m_nMenuStackParameter[pUIMenu->m_nCurrentMenuDepth-1]; 
	unsigned nParameter = pUIMenu->m_nCurrentParameter + nController;
	
	CMiniDexed::TTGParameter Param = (CMiniDexed::TTGParameter) nParameter;
	const TParameter &rParam = s_TGParameter[Param];

	int nValue = pUIMenu->m_pMiniDexed->GetTGParameter (Param, nTG);

	switch (Event)
	{
	case MenuEventUpdate:
		break;

	case MenuEventStepDown:
		nValue -= rParam.Increment;
		if (nValue < rParam.Minimum)
		{
			nValue = rParam.Minimum;
		}
		pUIMenu->m_pMiniDexed->SetTGParameter (Param, nValue, nTG);
		break;

	case MenuEventStepUp:
		nValue += rParam.Increment;
		if (nValue > rParam.Maximum)
		{
			nValue = rParam.Maximum;
		}
		pUIMenu->m_pMiniDexed->SetTGParameter (Param, nValue, nTG);
		break;

	case MenuEventPressAndStepDown:
	case MenuEventPressAndStepUp:
		pUIMenu->TGShortcutHandler (Event);
		return;

	default:
		return;
	}

	string TG ("TG");
	TG += to_string (nTG+1);

	string Value = GetTGValueString (Param, pUIMenu->m_pMiniDexed->GetTGParameter (Param, nTG));

	pUIMenu->m_pUI->DisplayWrite (TG.c_str (),
				      pUIMenu->m_pParentMenu[pUIMenu->m_nCurrentMenuItem].Name,
				      Value.c_str (),
				      nValue > rParam.Minimum, nValue < rParam.Maximum);
				   
}

void CUIMenu::EditMasterVolume(CUIMenu *pUIMenu, TMenuEvent Event)
{
    TParameter rParam = {0, 127, 8, ToVolume};
    int nValue = pUIMenu->m_pMiniDexed->GetMasterVolume127();
    switch (Event)
    {
    case MenuEventUpdate:
    case MenuEventUpdateParameter:
        break;
    case MenuEventStepDown:
        pUIMenu->m_pMiniDexed->ChangeMasterVolume (-rParam.Increment);
        nValue = pUIMenu->m_pMiniDexed->GetMasterVolume127();
        break;
    case MenuEventStepUp:
        pUIMenu->m_pMiniDexed->ChangeMasterVolume (rParam.Increment);
        nValue = pUIMenu->m_pMiniDexed->GetMasterVolume127();
        break;
    default:
        return;
    }
    unsigned lcdCols = pUIMenu->m_pConfig->GetLCDColumns();
    unsigned barLen = (lcdCols > 2) ? lcdCols - 2 : 0;
    std::string valueStr(barLen, '.');
    if (barLen > 0) {
        size_t filled = (nValue * barLen + 63) / 127;
        for (unsigned i = 0; i < barLen; ++i) {
            if (i < filled) valueStr[i] = (char)0xFF;
        }
    }
    // Do NOT add < or > here; let DisplayWrite handle it
    pUIMenu->m_pUI->DisplayWrite("Master Volume", "", valueStr.c_str(), true, true);
}
